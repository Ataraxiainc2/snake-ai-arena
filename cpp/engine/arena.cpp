#include "arena.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <type_traits>

#include "api_access.h"
#include "brain.h"

namespace sbr {

using sapi::detail::Access;

namespace {
std::vector<int> valid(int d) {
    std::vector<int> v;
    for (int m = 0; m < 4; m++)
        if (d == 4 || m != Rules::OPPOSITE[d]) v.push_back(m);
    return v;
}
constexpr int MILESTONES[] = {10, 100, 200, 300};
}  // namespace

const std::vector<int> Arena::VALID[5] = {valid(0), valid(1), valid(2), valid(3), valid(4)};

const char* faultName(int fault) {
    switch (fault) {
        case sapi::detail::OK: return "ok";
        case sapi::detail::FUEL: return "out of fuel";
        case sapi::detail::BOUNDS: return "index out of bounds";
        case sapi::detail::ARITH: return "integer division by zero";
        case sapi::detail::DEPTH: return "call depth above the limit";
        case sapi::detail::MEMORY: return "memory above the limit";
        default: return "crashed";
    }
}

Arena::Arena(const ArenaConfig& c, const std::vector<TacticEntry*>& tactics, Brain* brain)
    : cfg(c),
      width(c.width),
      height(c.height),
      cells(c.width * c.height),
      rng(c.seed),
      budget(c.budgetNanos > 0 ? c.budgetNanos : Rules::budgetNanos(c.snakes)),
      fuel(c.fuel == 0 ? Rules::budgetFuel(c.snakes) : (c.fuel < 0 ? INT64_MAX / 4 : c.fuel)),
      cutoff(c.fuel < 0 ? INT64_MAX / 4 : Rules::CUTOFF_FACTOR * fuel),
      distinct(size_t(cells)),
      bodies(size_t(cells)),
      foodIndex(c.width, c.height, c.foods),
      headIndex(c.width, c.height, c.snakes),
      brain_(brain),
      foodOnCell_(size_t(cells)),
      mark_(size_t(cells)),
      heads_(size_t(c.snakes)),
      headIds_(size_t(c.snakes)),
      enemyAll_(size_t(c.snakes)),
      fallen_(size_t(c.snakes)),
      died_(size_t(c.snakes)) {
    for (auto& d : humanDirs_) d.store(-1);
    raceVisits_ = std::make_unique<PointGrid::Visits>(headIndex);
    int n = cfg.snakes;
    std::vector<int> positions(static_cast<size_t>(n));
    for (int i = 0; i < n; i++) {
        double xPx = (double(i + 1) * (width * PX)) / (n + 1);
        int x = int(xPx) / PX;
        positions[size_t(i)] = (height / 2) * width + x;
    }
    int start = std::clamp(cfg.humans, 0, std::min(n, Rules::MAX_HUMANS));
    std::set<std::string> used;
    for (int h = 0; h < start; h++) {
        snakes.push_back(std::make_unique<Snake>(h, Rules::humanName(h, start), Kind::HUMAN, nullptr));
        used.insert(snakes.back()->name);
    }
    for (int i = 0; i < n - start; i++) {
        TacticEntry* t = i < int(tactics.size()) ? tactics[size_t(i)] : nullptr;
        std::string name;
        if (t) {
            name = t->name;
        } else {
            for (size_t k = 0; k < cfg.dqnNames.size() && name.empty(); k++)
                if (!used.count(cfg.dqnNames[k])) name = cfg.dqnNames[k];
            for (int k = 0; k < Rules::PHILOSOPHER_COUNT && name.empty(); k++)
                if (!used.count(Rules::PHILOSOPHERS[k])) name = Rules::PHILOSOPHERS[k];
            if (name.empty()) name = "Philosopher_" + std::to_string(i);
        }
        used.insert(name);
        snakes.push_back(std::make_unique<Snake>(start + i, name, t ? Kind::TACTIC : Kind::DQN, t));
    }
    for (auto& sp : snakes) {
        Snake& s = *sp;
        int p = positions[size_t(s.id)];
        s.body.reset(p);
        s.hx = p % width;
        s.hy = p / width;
        s.lastTail = p;
        s.dir = rng.choiceIndex(4);
        s.prevAction = s.dir;
        s.prevHead = p;
        if (s.entry) createTactic(s);
    }
    for (int i = 0; i < cfg.foods; i++) addFood(randomCell());
    for (auto& s : snakes) (s->kind == Kind::TACTIC ? tacticIdx_ : otherIdx_).push_back(s->id);
    dqnMoves_.resize(snakes.size());
    int threads = std::clamp(cfg.threads, 1, std::max(1, int(snakes.size())));
    if (threads > 1) pool_ = std::make_unique<Workers>(threads);
    for (int t = 0; t < threads; t++) features_.push_back(std::make_unique<Features>(*this));
    if (brain_) {
        netScratch_.assign(size_t(threads), std::vector<float>(size_t(2 * brain_->hidden)));
        brain_->setPool(pool_.get());
    }
    updateCodeFactors();
}

Arena::~Arena() {
    if (brain_) brain_->setPool(nullptr);
    pool_.reset();
    for (auto& s : snakes) destroyTactic(*s);
}

int64_t Arena::now() const {
    if (cfg.callClock) return cfg.callClock();
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

void Arena::createTactic(Snake& s) {
    destroyTactic(s);
    s.tacticImpl = s.entry ? s.entry->impl : nullptr;
    if (!s.tacticImpl) return;
    SbrCall call{cutoff, cfg.memoryPerTactic, Rules::MAX_DEPTH, 0};
    s.tactic = s.tacticImpl->create(&call);
    if (!s.tactic && s.firstError.empty()) s.firstError = std::string("constructor: ") + faultName(call.fault);
}

void Arena::destroyTactic(Snake& s) {
    if (s.tactic && s.tacticImpl) s.tacticImpl->destroy(s.tactic);
    s.tactic = nullptr;
}

void Arena::updateCodeFactors() {
    std::vector<TacticEntry*> entries;
    for (auto& s : snakes)
        if (s->entry && !s->entry->reference && std::find(entries.begin(), entries.end(), s->entry) == entries.end())
            entries.push_back(s->entry);
    if (entries.empty()) return;
    int shortest = INT32_MAX;
    for (auto* e : entries) shortest = std::min(shortest, e->chars);
    shortest = std::max(1, shortest);
    for (auto* e : entries) {
        double ratio = std::max(1.0, double(e->chars) / shortest);
        e->codeFactor = std::max(0.0, 1.0 - Rules::CODE_SIZE_PENALTY * std::log(ratio) / std::log(2.0));
    }
}

void Arena::refreshTactics() {
    for (auto& sp : snakes) {
        Snake& s = *sp;
        if (!s.entry) continue;
        if (s.tacticImpl != s.entry->impl) createTactic(s);
    }
    updateCodeFactors();
}

int Arena::randomCell() {
    int x = rng.randint(0, width - 1);
    int y = rng.randint(0, height - 1);
    return y * width + x;
}

void Arena::addFood(int cell) {
    foods.push_back(cell);
    foodOnCell_[size_t(cell)]++;
}

void Arena::removeFood(int index) {
    foodOnCell_[size_t(foods[size_t(index)])]--;
    foods.erase(foods.begin() + index);
}

void Arena::indexFoods() {
    if (!foodIndex.enabled()) return;
    int n = foodCount();
    scratch(n);
    for (int i = 0; i < n; i++) {
        gx_[size_t(i)] = foods[size_t(i)] % width;
        gy_[size_t(i)] = foods[size_t(i)] / width;
        gid_[size_t(i)] = i;
    }
    foodIndex.build(n, gx_.data(), gy_.data(), gid_.data());
}

void Arena::indexHeads() {
    if (!headIndex.enabled()) return;
    scratch(int(snakes.size()));
    int n = 0;
    for (auto& s : snakes) {
        if (!s->alive) continue;
        gx_[size_t(n)] = s->hx;
        gy_[size_t(n)] = s->hy;
        gid_[size_t(n)] = s->id;
        n++;
    }
    headIndex.build(n, gx_.data(), gy_.data(), gid_.data());
}

void Arena::scratch(int n) {
    if (int(gx_.size()) < n) {
        gx_.resize(size_t(n));
        gy_.resize(size_t(n));
        gid_.resize(size_t(n));
    }
}

void Arena::buildGrid(bool withBodies) {
    std::fill(distinct.begin(), distinct.end(), 0);
    std::fill(mark_.begin(), mark_.end(), -1);
    if (withBodies) std::fill(bodies.begin(), bodies.end(), int8_t(0));
    for (auto& sp : snakes) {
        Snake& s = *sp;
        if (!s.alive) continue;
        const Body& b = s.body;
        int id = s.id;
        for (int i = 0; i < b.size(); i++) {
            int c = b[i];
            if (c < 0) continue;
            if (mark_[size_t(c)] != id) {
                mark_[size_t(c)] = id;
                distinct[size_t(c)]++;
            }
            if (withBodies && bodies[size_t(c)] < 127) bodies[size_t(c)]++;
        }
    }
}

void Arena::emit(const Snake& s, const char* kind, const std::string& detail) {
    if (events) events->push_back(GameEvent{s.id, kind, detail, frame});
}

void Arena::tick() {
    int64_t tickStart = now();
    frame++;
    aliveAtStart_.resize(snakes.size());
    anyOut_ = false;
    for (auto& s : snakes) {
        aliveAtStart_[size_t(s->id)] = s->alive;
        if (!s->alive) anyOut_ = true;
    }
    buildGrid(true);
    for (auto& sp : snakes) {
        Snake& s = *sp;
        if (!s.alive) continue;
        if (s.warning && frame >= s.warningEnd) {
            s.warning = false;
            s.selfOn = true;
            emit(s, "rule100");
        }
        if (s.walls.warning && frame >= s.walls.end) {
            s.walls = {false, true, 0};
            emit(s, "walls");
        }
        if (s.rivals.warning && frame >= s.rivals.end) {
            s.rivals = {false, true, 0};
            emit(s, "rivals");
        }
    }
    // 1. observe and choose (everyone is alive here but the snakes out of the episode: the dead respawned at the
    // end of the last tick)
    indexFoods();
    indexHeads();
    bool needFull = brain_ != nullptr || cfg.fullState;
    if (!tacticIdx_.empty()) {
        foodsSnapshot_ = foods;
        bool anyTor = false, anyWall = false;
        for (auto& sp : snakes) {
            Snake& s = *sp;
            s.body.copyTo(s.bodyArr);
            sapi::Enemy& e = enemyAll_[size_t(s.id)];
            e.id = s.id;
            e.score = s.score;
            e.direction = s.dir;
            e.body = Access::view(s.bodyArr.data(), int(s.bodyArr.size()));
            heads_[size_t(s.id)] = s.body.head();
            headIds_[size_t(s.id)] = s.id;
            if (s.kind == Kind::TACTIC) {
                if (!s.walls.on) anyTor = true; else anyWall = true;
            }
        }
        int n = int(snakes.size());
        const int* hs = heads_.data();
        const int* ids = headIds_.data();
        if (anyOut_) {
            liveHeads_.clear();
            liveHeadIds_.clear();
            enemyLive_.clear();
            livePos_.assign(snakes.size(), 0);
            for (auto& sp : snakes) {
                if (!sp->alive) continue;
                livePos_[size_t(sp->id)] = int(enemyLive_.size());
                enemyLive_.push_back(enemyAll_[size_t(sp->id)]);
                liveHeads_.push_back(heads_[size_t(sp->id)]);
                liveHeadIds_.push_back(sp->id);
            }
            n = int(liveHeads_.size());
            hs = liveHeads_.data();
            ids = liveHeadIds_.data();
        }
        if (anyTor)
            raceTor_.compute(width, height, true, foodsSnapshot_, hs, ids, n, &headIndex, raceVisits_.get());
        if (anyWall)
            raceWall_.compute(width, height, false, foodsSnapshot_, hs, ids, n, &headIndex, raceVisits_.get());
        int64_t d0 = now();
        std::function<void(int, int)> body = [&](int w, int k) {
            Snake& s = *snakes[size_t(tacticIdx_[size_t(k)])];
            if (s.alive) decide(s, *features_[size_t(w)], needFull);
        };
        if (pool_) pool_->run(int(tacticIdx_.size()), body);
        else for (int k = 0; k < int(tacticIdx_.size()); k++) body(0, k);
        lastDecideNanos = now() - d0;
    }
    // The DQN snakes and the players see the board as it stands before anyone moves, each only its own fields
    // changing: observed on all threads.
    std::function<void(int, int)> look = [&](int w, int k) {
        Snake& s = *snakes[size_t(otherIdx_[size_t(k)])];
        if (s.alive) observe(s, *features_[size_t(w)], s.kind == Kind::DQN || needFull);
    };
    if (pool_) pool_->run(int(otherIdx_.size()), look);
    else for (int k = 0; k < int(otherIdx_.size()); k++) look(0, k);
    // In list order, as one random stream: the tactics' bookkeeping, the players' steering and each DQN snake's
    // shield and exploration draw.
    exploitIdx_.clear();
    for (auto& sp : snakes) {
        Snake& s = *sp;
        if (!s.alive) continue;
        switch (s.kind) {
            case Kind::TACTIC: applyTacticChoice(s); break;
            case Kind::DQN: {
                if (!brain_) {
                    s.dir = validMoves(s)[0];
                    break;
                }
                DqnMoves& m = dqnMoves_[size_t(s.id)];
                int move = brain_->explore(s, validMoves(s), m.allowed, m.n);
                if (move >= 0) s.dir = move;
                else exploitIdx_.push_back(s.id);
                break;
            }
            case Kind::HUMAN: {
                int d = humanDirs_[s.id].load();
                if (d >= 0 && !(s.body.size() >= 2 && d == Rules::OPPOSITE[s.dir])) s.dir = d;
                break;
            }
        }
    }
    // The network's picks read only its weights: on all threads.
    if (!exploitIdx_.empty()) {
        std::function<void(int, int)> pick = [&](int w, int k) {
            Snake& s = *snakes[size_t(exploitIdx_[size_t(k)])];
            const DqnMoves& m = dqnMoves_[size_t(s.id)];
            s.dir = brain_->exploit(s, m.allowed, m.n, netScratch_[size_t(w)].data());
        };
        if (pool_) pool_->run(int(exploitIdx_.size()), pick);
        else for (int k = 0; k < int(exploitIdx_.size()); k++) pick(0, k);
    }
    for (auto& s : snakes) s->prevAction = s->dir;
    // 2. move
    for (auto& s : snakes)
        if (s->alive) move(*s);
    buildGrid(false);
    // 3. eat, then die under the rules active with the score after eating
    for (auto& s : snakes) s->ateThisTick = false;
    bool anyDeath = false;
    for (auto& sp : snakes) {
        Snake& s = *sp;
        if (!s.alive) continue;
        int head = s.body.head();
        if (head >= 0 && foodOnCell_[size_t(head)] > 0) eat(s, head);
        if (!s.ateThisTick) s.turnsWithoutFood++;
        if (s.selfOn && head >= 0 && s.body.contains(head, 1)) {
            die(s, "self");
        } else if (s.walls.on && head < 0) {
            die(s, "wall");
        } else if (s.rivals.on && distinct[size_t(head)] >= 2) {
            s.killer = killerAt(s, head);
            die(s, "enemy");
        }
        if (s.alive && s.turnsWithoutFood >= cfg.starvationTurns) die(s, "starvation");
        if (!s.alive) anyDeath = true;
    }
    // 4. rewards and learning (before respawn)
    for (auto& sp : snakes) {
        Snake& s = *sp;
        if (!aliveAtStart_[size_t(s.id)]) continue;
        bool dead = !s.alive;
        double reward;
        if (dead) {
            reward = Rules::REWARD_DIE;
        } else if (s.ateThisTick) {
            reward = Rules::REWARD_EAT;
        } else {
            bool tor = !s.walls.on;
            int64_t oldD = dist2(s.prevHx, s.prevHy, s.targetX, s.targetY, tor);
            int64_t newD = dist2(s.hx, s.hy, s.targetX, s.targetY, tor);
            reward = newD < oldD ? 1.0 : -1.2;
            if ((s.warning || nearSelfRule(s.score, 60)) && s.body.contains(s.body.head(), 1)) reward -= 3.0;
        }
        s.lastReward = reward;
        s.diedLastStep = dead;
    }
    if (brain_) {
        // the foods after eating and the heads after moving, as the next states' targets see them
        indexFoods();
        indexHeads();
        // next states are independent per snake: computed on all threads, then remembered in list order
        std::function<void(int, int)> body = [&](int w, int i) {
            Snake& s = *snakes[size_t(i)];
            if (s.kind != Kind::HUMAN && aliveAtStart_[size_t(s.id)] && learns(s)) {
                Features& f = *features_[size_t(w)];
                f.bind(s, s.ateThisTick);
                f.target();
                f.state(s.nextState, true);
            }
        };
        if (pool_) pool_->run(int(snakes.size()), body);
        else for (int i = 0; i < int(snakes.size()); i++) body(0, i);
        // a death costs the learners more the longer the snake was (lastReward, what tactics see, stays as it is)
        for (auto& s : snakes)
            if (s->kind != Kind::HUMAN && aliveAtStart_[size_t(s->id)] && learns(*s)) {
                double r = s->lastReward;
                if (s->diedLastStep)
                    r -= std::min(Rules::DEATH_COST_MAX, s->score * Rules::DEATH_COST_PER_POINT);
                brain_->remember(*s, r, s->diedLastStep);
            }
        brain_->trainStep();
    }
    // 5. deaths and respawn
    if (anyDeath) {
        // who died is fixed now: a snake that died this tick still drops food and respawns even if the episode
        // ended (and everyone respawned) earlier in this loop
        for (auto& s : snakes) died_[size_t(s->id)] = aliveAtStart_[size_t(s->id)] && !s->alive;
        bool renewed = false;  // a new episode began in this loop: everyone who died comes back
        for (auto& sp : snakes) {
            Snake& s = *sp;
            if (!died_[size_t(s.id)]) continue;
            deathsTotal++;
            for (int i = 0; i < s.body.size(); i += 2) {
                int c = s.body[i];
                if (foodCount() < cfg.foods + Rules::EXTRA_FOOD_ON_DEATH && c >= 0) addFood(c);
            }
            if (!fallen_[size_t(s.id)]) {
                fallen_[size_t(s.id)] = 1;
                fallenCount_++;
            }
            bool back = renewed || cfg.comeback == COMEBACK_ALWAYS ||
                        (cfg.comeback == COMEBACK_AUTO && fallenCount_ * 2 < int(snakes.size()));
            if (back) respawn(s);
            else retire(s);
            if (!renewed && episodeOver()) {
                if (onEpisodeEnd) onEpisodeEnd();
                if (beforeNewEpisode) beforeNewEpisode();
                newEpisode();
                renewed = true;
            }
        }
    }
    lastTickNanos = now() - tickStart;
}

std::vector<Snake*> Arena::episodeStandings() const {
    std::vector<Snake*> v;
    for (auto& s : snakes) v.push_back(s.get());
    std::stable_sort(v.begin(), v.end(), [](const Snake* a, const Snake* b) {
        if (a->episodeBest != b->episodeBest) return a->episodeBest > b->episodeBest;
        if (a->score != b->score) return a->score > b->score;
        return a->rankingScore() > b->rankingScore();
    });
    return v;
}

void Arena::newEpisode() {
    episode++;
    std::fill(fallen_.begin(), fallen_.end(), 0);
    fallenCount_ = 0;
    for (auto& s : snakes) {
        s->episodeBest = 0;
        if (s->alive) {
            respawn(*s);
        } else {
            s->lifeStartTurn = frame;  // back from out of the episode: its last life was recorded when it left
            place(*s);
        }
    }
}

// Every snake has fallen once; or, with snakes out of the episode, at most one is left on the board.
bool Arena::episodeOver() const {
    if (fallenCount_ >= int(snakes.size())) return true;
    if (cfg.comeback == COMEBACK_ALWAYS) return false;
    int left = 0;
    for (auto& s : snakes) left += s->alive;
    return left <= 1;
}

void Arena::eat(Snake& s, int head) {
    int i = 0;
    while (foods[size_t(i)] != head) i++;
    s.ateThisTick = true;
    s.score++;
    if (s.score > s.maxScore) s.maxScore = s.score;
    if (s.score > s.episodeBest) s.episodeBest = s.score;
    if (s.score > s.gameBest) s.gameBest = s.score;
    s.lifeFoods++;
    s.foodsEaten++;
    s.turnsWithoutFood = 0;
    for (int m : MILESTONES)
        if (s.score >= m && !s.hasMilestone(m)) s.milestones.emplace_back(m, frame - s.lifeStartTurn);
    if (s.score >= cfg.selfAt && !s.warning && !s.selfOn) {
        s.warning = true;
        s.warningEnd = frame + cfg.warningTurns;
        emit(s, "warn100");
    }
    if (s.score >= cfg.wallsAt && !s.walls.warning && !s.walls.on) {
        s.walls = {true, false, frame + cfg.warningTurns};
        s.flashUntil = frame + FLASH_TURNS;
        emit(s, "warn200");
    }
    if (rivalsKill(s.score) && !s.rivals.warning && !s.rivals.on) {
        s.rivals = {true, false, frame + cfg.warningTurns};
        s.flashUntil = frame + FLASH_TURNS;
        emit(s, "warnrivals");
    }
    if (s.score == 10) emit(s, "ten", std::to_string(frame - s.lifeStartTurn));
    s.body.pushBack(s.lastTail);
    removeFood(i);
    if (foodCount() < cfg.foods) addFood(randomCell());
}

void Arena::die(Snake& s, const char* code) {
    s.alive = false;
    s.deathCode = code;
    if (events) emit(s, "died", s.deathCode == "enemy" ? "collision with " + s.killer : s.deathCode);
}

// sorted(names of the other snakes in collision_grid[head])[0]; the grid had every body before anyone ate.
std::string Arena::killerAt(const Snake& s, int head) const {
    const std::string* best = nullptr;
    for (auto& op : snakes) {
        const Snake& o = *op;
        if (&o == &s) continue;
        int n = o.body.size() - (o.ateThisTick ? 1 : 0);
        bool found = false;
        for (int i = 0; i < n; i++)
            if (o.body[i] == head) { found = true; break; }
        if (found && (!best || o.name < *best)) best = &o.name;
    }
    return best ? *best : std::string();
}

void Arena::move(Snake& s) {
    int nx = s.hx + Rules::DX[s.dir];
    int ny = s.hy + Rules::DY[s.dir];
    if (!s.walls.on) {
        nx = floorMod(nx, width);
        ny = floorMod(ny, height);
    }
    s.hx = nx;
    s.hy = ny;
    int cell = (nx >= 0 && nx < width && ny >= 0 && ny < height) ? ny * width + nx : OUT;
    s.lastTail = s.body.tail();
    s.body.pushFront(cell);
    s.body.popBack();
}

void Arena::respawn(Snake& s) {
    endLife(s);
    place(s);
}

// Out until the next episode: its life is recorded and it leaves the board.
void Arena::retire(Snake& s) {
    endLife(s);
    s.body.clear();
    s.alive = false;
    s.score = 0;
    s.warning = false;
    s.selfOn = false;
    s.walls = {};
    s.rivals = {};
    s.turnsWithoutFood = 0;
}

void Arena::endLife(Snake& s) {
    bool dead = !s.deathCode.empty();
    s.lives.push_back(Life{s.lifeStartTurn, frame, s.score, s.body.size(), s.lifeFoods,
                           dead ? s.deathCode : std::string("episode_reset"), s.killer, dead ? s.hx : INT32_MIN,
                           dead ? s.hy : INT32_MIN, s.milestones});
    s.deathCode.clear();
    s.killer.clear();
    s.lifeStartTurn = frame;
    s.lifeFoods = 0;
    s.milestones.clear();
    if (s.score > s.maxScore) s.maxScore = s.score;
}

void Arena::place(Snake& s) {
    int cell = randomCell();
    s.body.reset(cell);
    s.hx = cell % width;
    s.hy = cell / width;
    s.dir = rng.choiceIndex(4);
    s.alive = true;
    s.score = 0;
    s.warning = false;
    s.selfOn = false;
    s.walls = {};
    s.rivals = {};
    s.turnsWithoutFood = 0;
}

// ---- save states ---------------------------------------------------------------------------------------------------

namespace {

void writeMilestones(StateWriter& w, const Milestones& m) {
    w.pod(uint32_t(m.size()));
    for (auto& [score, turns] : m) {
        w.pod(int32_t(score));
        w.pod(int64_t(turns));
    }
}

bool readMilestones(StateReader& r, Milestones& m) {
    auto n = r.pod<uint32_t>();
    if (!r.ok || n > 64) return false;
    m.clear();
    for (uint32_t i = 0; i < n && r.ok; i++) {
        int score = r.pod<int32_t>();
        int64_t turns = r.pod<int64_t>();
        m.emplace_back(score, turns);
    }
    return r.ok;
}

}  // namespace

void Arena::writeState(StateWriter& w) const {
    static_assert(std::is_trivially_copyable_v<PyRandom>);
    w.pod(int32_t(width));
    w.pod(int32_t(height));
    w.pod(int32_t(cfg.foods));
    w.pod(int32_t(cfg.humans));
    w.pod(frame);
    w.pod(deathsTotal);
    w.pod(int32_t(episode));
    w.raw(&rng, sizeof rng);
    w.vec(foods);
    w.vec(fallen_);
    w.pod(uint32_t(snakes.size()));
    std::vector<int> cells;
    for (auto& sp : snakes) {
        const Snake& s = *sp;
        w.str(s.name);
        w.pod(int32_t(s.kind));
        s.body.copyTo(cells);
        w.vec(cells);
        for (int v : {s.hx, s.hy, s.dir, s.score, s.maxScore, s.episodeBest, s.gameBest, s.lastTail, s.turnsWithoutFood,
                      s.lifeFoods})
            w.pod(int32_t(v));
        for (bool v : {s.alive, s.warning, s.selfOn, s.diedLastStep}) w.pod(uint8_t(v));
        w.str(s.deathCode);
        w.str(s.killer);
        w.str(s.firstError);
        for (int64_t v : {s.warningEnd, s.flashUntil, s.steps, s.lifeStartTurn, s.foodsEaten, s.decCount, s.decOver,
                          s.timeouts, s.exceptions, s.invalid, s.fuelSum, s.fuelMax})
            w.pod(v);
        for (double v : {s.lastReward, s.epsilon, s.decSumMs, s.decMaxMs}) w.pod(v);
        for (const Snake::RuleClock* c : {&s.walls, &s.rivals}) {
            w.pod(uint8_t(c->warning));
            w.pod(uint8_t(c->on));
            w.pod(c->end);
        }
        writeMilestones(w, s.milestones);
        w.pod(uint32_t(s.lives.size()));
        for (const Life& l : s.lives) {
            w.pod(l.startTurn);
            w.pod(l.endTurn);
            for (int v : {l.score, l.length, l.foods, l.deathX, l.deathY}) w.pod(int32_t(v));
            w.str(l.cause);
            w.str(l.killer);
            writeMilestones(w, l.turnsToScore);
        }
    }
}

bool Arena::readState(StateReader& r, SavedArena& out, int version) {
    out.width = r.pod<int32_t>();
    out.height = r.pod<int32_t>();
    out.foodsWanted = r.pod<int32_t>();
    out.humans = r.pod<int32_t>();
    out.frame = r.pod<int64_t>();
    out.deathsTotal = r.pod<int64_t>();
    out.episode = r.pod<int32_t>();
    if (!r.ok || out.width <= 0 || out.height <= 0 || out.width > 4096 || out.height > 4096) return false;
    const int cells = out.width * out.height;
    out.rng.resize(sizeof(PyRandom));
    r.raw(out.rng.data(), out.rng.size());
    out.foods = r.vec<int>(size_t(cells));
    out.fallen = r.vec<char>(4096);
    auto n = r.pod<uint32_t>();
    if (!r.ok || n == 0 || n > 4096 || out.fallen.size() != n) return false;
    for (int f : out.foods)
        if (f < 0 || f >= cells) return false;
    out.snakes.resize(n);
    for (SavedSnake& s : out.snakes) {
        s.name = r.str(256);
        s.kind = r.pod<int32_t>();
        s.body = r.vec<int>(size_t(cells) + 1);
        if (!r.ok || s.kind < 0 || s.kind > int(Kind::HUMAN)) return false;
        for (int c : s.body)
            if (c < OUT || c >= cells) return false;
        for (int* v : {&s.hx, &s.hy, &s.dir, &s.score, &s.maxScore, &s.episodeBest, &s.gameBest, &s.lastTail,
                       &s.turnsWithoutFood, &s.lifeFoods})
            *v = r.pod<int32_t>();
        for (bool* v : {&s.alive, &s.warning, &s.selfOn, &s.diedLastStep}) *v = r.pod<uint8_t>() != 0;
        if (s.alive == s.body.empty()) return false;  // only a snake out of the episode has no cells
        s.deathCode = r.str(256);
        s.killer = r.str(256);
        s.firstError = r.str(4096);
        for (int64_t* v : {&s.warningEnd, &s.flashUntil, &s.steps, &s.lifeStartTurn, &s.foodsEaten, &s.decCount,
                           &s.decOver, &s.timeouts, &s.exceptions, &s.invalid, &s.fuelSum, &s.fuelMax})
            *v = r.pod<int64_t>();
        for (double* v : {&s.lastReward, &s.epsilon, &s.decSumMs, &s.decMaxMs}) *v = r.pod<double>();
        s.rulesKnown = version >= 2;
        if (s.rulesKnown) {
            for (Snake::RuleClock* c : {&s.walls, &s.rivals}) {
                c->warning = r.pod<uint8_t>() != 0;
                c->on = r.pod<uint8_t>() != 0;
                c->end = r.pod<int64_t>();
            }
        }
        if (!r.ok || s.dir < 0 || s.dir > 3 || s.lastTail < OUT || s.lastTail >= cells) return false;
        if (!readMilestones(r, s.milestones)) return false;
        auto lives = r.pod<uint32_t>();
        if (!r.ok || lives > 1'000'000) return false;
        s.lives.resize(lives);
        for (Life& l : s.lives) {
            l.startTurn = r.pod<int64_t>();
            l.endTurn = r.pod<int64_t>();
            for (int* v : {&l.score, &l.length, &l.foods, &l.deathX, &l.deathY}) *v = r.pod<int32_t>();
            l.cause = r.str(256);
            l.killer = r.str(256);
            if (!readMilestones(r, l.turnsToScore)) return false;
        }
    }
    return r.ok;
}

bool Arena::applyState(const SavedArena& a) {
    if (a.width != width || a.height != height || a.snakes.size() != snakes.size() || a.humans != cfg.humans ||
        a.foodsWanted != cfg.foods || a.rng.size() != sizeof rng)
        return false;
    for (size_t i = 0; i < snakes.size(); i++)
        if ((a.snakes[i].kind == int(Kind::HUMAN)) != (snakes[i]->kind == Kind::HUMAN)) return false;
    std::memcpy(static_cast<void*>(&rng), a.rng.data(), sizeof rng);
    frame = a.frame;
    deathsTotal = a.deathsTotal;
    episode = a.episode;
    std::fill(foodOnCell_.begin(), foodOnCell_.end(), 0);
    foods.clear();
    for (int f : a.foods) addFood(f);
    fallen_ = a.fallen;
    fallenCount_ = int(std::count(fallen_.begin(), fallen_.end(), char(1)));
    for (size_t i = 0; i < snakes.size(); i++) {
        Snake& s = *snakes[i];
        const SavedSnake& v = a.snakes[i];
        // a model's tactic missing from the bundle now plays as a learner under its own name
        if (v.kind == int(s.kind)) s.name = v.name;
        if (v.body.empty()) {
            s.body.clear();
        } else {
            s.body.reset(v.body[0]);
            for (size_t k = 1; k < v.body.size(); k++) s.body.pushBack(v.body[k]);
        }
        s.hx = v.hx;
        s.hy = v.hy;
        s.dir = v.dir;
        s.prevAction = v.dir;
        s.score = v.score;
        s.maxScore = v.maxScore;
        s.episodeBest = v.episodeBest;
        s.gameBest = v.gameBest;
        s.lastTail = v.lastTail;
        s.turnsWithoutFood = v.turnsWithoutFood;
        s.lifeFoods = v.lifeFoods;
        s.alive = v.alive;
        s.warning = v.warning;
        s.selfOn = v.selfOn;
        // a state from before the warnings: the walls and rivals as they were then, by the score
        s.walls = v.rulesKnown ? v.walls : Snake::RuleClock{false, v.score >= cfg.wallsAt, 0};
        s.rivals = v.rulesKnown ? v.rivals : Snake::RuleClock{false, rivalsKill(v.score), 0};
        s.diedLastStep = v.diedLastStep;
        s.deathCode = v.deathCode;
        s.killer = v.killer;
        s.firstError = v.firstError;
        s.warningEnd = v.warningEnd;
        s.flashUntil = v.flashUntil;
        s.steps = v.steps;
        s.lifeStartTurn = v.lifeStartTurn;
        s.foodsEaten = v.foodsEaten;
        s.decCount = v.decCount;
        s.decOver = v.decOver;
        s.timeouts = v.timeouts;
        s.exceptions = v.exceptions;
        s.invalid = v.invalid;
        s.fuelSum = v.fuelSum;
        s.fuelMax = v.fuelMax;
        s.lastReward = v.lastReward;
        s.epsilon = v.epsilon;
        s.decSumMs = v.decSumMs;
        s.decMaxMs = v.decMaxMs;
        s.milestones = v.milestones;
        s.lives = v.lives;
        s.recentN = 0;
        // a fresh tactic: its memory of the turns before the state is not in it
        if (s.entry) createTactic(s);
    }
    for (auto& d : humanDirs_) d.store(-1);
    return true;
}

// ---- choosing ------------------------------------------------------------------------------------------------------

const std::vector<int>& Arena::validMoves(const Snake& s) const {
    return s.body.size() >= 2 ? VALID[s.dir] : VALID[4];
}

// prev_state, prev_head and the target, for every snake.
void Arena::observe(Snake& s, Features& f, bool full) {
    f.bind(s, false);
    f.target();
    s.targetX = f.targetX;
    s.targetY = f.targetY;
    f.state(s.prevState, full);
    s.prevHead = s.body.head();
    s.prevHx = s.hx;
    s.prevHy = s.hy;
}

// Whether this turn's step of s goes to the replay buffer: up to 50 snakes every snake's; with more,
// the DQN snakes' and 32 others' in rotation.
bool Arena::learns(const Snake& s) const {
    if (cfg.fullState || snakes.size() <= 50 || s.kind == Kind::DQN) return true;
    int64_t stride = (int64_t(snakes.size()) + 31) / 32;
    return (s.id + frame) % stride == 0;
}

void Arena::decide(Snake& s, Features& f, bool learning) {
    observe(s, f, learning && learns(s));
    fillPerception(s, f);
    s.fault = 0;
    int64_t t0 = now();
    if (s.tactic) {
        SbrCall call{cutoff, cfg.memoryPerTactic, Rules::MAX_DEPTH, 0};
        s.chosen = s.tacticImpl->decide(s.tactic, &s.perception, &call);
        s.fault = call.fault;
        s.fuelUsed = cutoff - call.fuel;
    } else {
        s.chosen = -1;
        s.fault = sapi::detail::CRASH;
        s.fuelUsed = 0;
    }
    s.decisionNanos = now() - t0;
}

void Arena::fillPerception(Snake& s, Features& f) {
    sapi::Perception& p = s.perception;
    p.marks = Access::scratch(f.marks.data(), int(f.marks.size()));
    p.queue = Access::scratch(f.queue.data(), int(f.queue.size()));
    Access::markCounter(p, &f.markCounter);
    // nanosLeft(): the fuel budget stands for the time budget; with unlimited fuel, the fuel the budget would get
    Access::clock(p, cutoff, cfg.fuel < 0 ? budget * Rules::FUEL_PER_MS / 1'000'000 : fuel, budget);
    p.width = width;
    p.height = height;
    p.turn = frame;
    p.myId = s.id;
    p.myScore = s.score;
    p.myDirection = s.dir;
    p.myBody = Access::view(s.bodyArr.data(), int(s.bodyArr.size()));
    p.foods = Access::view(foodsSnapshot_.data(), int(foodsSnapshot_.size()));
    (!s.walls.on ? raceTor_ : raceWall_).attach(p);
    p.enemies = anyOut_ ? Access::enemies(enemyLive_.data(), int(enemyLive_.size()), livePos_[size_t(s.id)])
                        : Access::enemies(enemyAll_.data(), int(snakes.size()), s.id);
    p.bodies = Access::view(reinterpret_cast<const sapi::i8*>(bodies.data()), int(bodies.size()));
    p.selfCollision = s.selfOn;
    p.selfCollisionWarning = s.warning;
    p.wallCollision = s.walls.on;
    p.enemyCollision = s.rivals.on;
    p.toroidal = !s.walls.on;
    const std::vector<int>& vm = validMoves(s);
    p.validMoves = Access::view(vm.data(), int(vm.size()));
    p.turnsWithoutFood = s.turnsWithoutFood;
    p.starvationTurns = cfg.starvationTurns;
    p.previousReward = float(s.lastReward);
    p.diedLastStep = s.diedLastStep;
    p.stateVector16 = Access::view(s.prevState, 16);
}

// The choices' bookkeeping, in list order (random fallbacks use the game's RNG).
void Arena::applyTacticChoice(Snake& s) {
    const std::vector<int>& valid = validMoves(s);
    auto isValid = [&](int m) { return std::find(valid.begin(), valid.end(), m) != valid.end(); };
    double ms = s.decisionNanos / 1e6;
    s.recordDecision(ms, s.decisionNanos > budget);
    s.fuelSum += s.fuelUsed;
    s.fuelMax = std::max(s.fuelMax, s.fuelUsed);
    int chosen = s.chosen;
    if (s.fault == sapi::detail::FUEL) {
        // cut off at twice the fuel budget: the turn is lost
        s.timeouts++;
        chosen = valid[size_t(rng.choiceIndex(int(valid.size())))];
    } else {
        if (s.fault != sapi::detail::OK) {
            s.exceptions++;
            if (s.firstError.empty()) s.firstError = faultName(s.fault);
            chosen = valid[size_t(rng.choiceIndex(int(valid.size())))];
        }
        if (!isValid(chosen)) {
            s.invalid++;
            chosen = valid[size_t(rng.choiceIndex(int(valid.size())))];
        }
    }
    s.dir = chosen;
}

}  // namespace sbr
