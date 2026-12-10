#include "match.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <random>

#include "names.h"
#include "telemetry.h"
#include "text.h"

namespace fs = std::filesystem;

namespace game {

namespace {

constexpr int MAX_SNAKES = 400;
constexpr int LEARNER_SEATS = 3;  // the DQN learners' seats when the models could fill the board
constexpr int MIN_FOODS = 8;
constexpr int MAX_THREADS = 8;
constexpr int64_t EPISODE_WAIT_MS = 60000;
constexpr int COUNTDOWN_S = 3;
constexpr int LOCATE_MS = 2000;
constexpr int64_t SAVE_MS = 60000;  // the phone's telemetry trails the match by a minute at most
constexpr int64_t REFRESH_MS = 30000;   // the budget follows the heat and the battery
constexpr int64_t BLINK_MS = 400;
constexpr double MAX_BACKLOG = 2;       // turns granted but not played yet
constexpr int64_t KEEP_TURNS = 30;      // how often the game thread keeps a copy of the match for save states
constexpr uint32_t FOOD = 0xFFFFFF, ALERT = 0xFF3232;
constexpr const char* COMEBACK_NAMES[] = {"always", "never", "auto"};  // Settings::Comeback in the telemetry
constexpr const char* QTABLES = "q_tables.bin";
constexpr const char* KOTLIN_QTABLES = "q_tables_kotlin.bin";  // what the Kotlin game saved: learning carries over

int64_t steadyNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

}  // namespace

Match::Match(const gd_host* host, const Settings& settings, const TacticsSource& tactics, const TacticsSource& fallback,
             const std::string& saveDir, std::shared_ptr<const Resume> resume)
    : host_(host), settings_(settings), resume_(std::move(resume)), source_(tactics), fallback_(fallback),
      saveDir_(saveDir) {
    humans_ = std::clamp(settings.humans, 0, sbr::Rules::MAX_HUMANS);
    episodes_.type = Json::ARRAY;
    seed_ = (steadyNs() ^ int64_t(std::random_device{}())) & 0x7fffffff;
    startedAt_ = localTime();
    if (resume_) {
        seed_ = resume_->seed;
        startedAt_ = resume_->startedAt;
        playMs_ = resume_->playMs;
        bool ok = false;
        Json e = Json::parse(resume_->episodes, &ok);
        if (ok && e.type == Json::ARRAY) episodes_ = e;
    }
    thread_ = std::thread([this] { run(); });
}

Match::~Match() { finish(); }

void Match::note(const std::string& s) {
    std::lock_guard<std::mutex> g(noteLock_);
    note_ = s;
    host_->log(("snake: " + s).c_str());
}

std::string Match::preparing() const {
    std::lock_guard<std::mutex> g(noteLock_);
    return note_;
}

std::string Match::nameOf(const sbr::Snake& s) const {
    switch (s.kind) {
        case sbr::Kind::HUMAN: return settings_.nameOf(s.id);
        case sbr::Kind::DQN: return settings_.dqnOnly ? writer(s.name) : "DQN " + writer(s.name);
        default: return s.name;
    }
}

bool Match::prepare() {
    std::vector<sbr::TacticEntry*> tactics;
    if (!settings_.dqnOnly) {
        note(tr("Cargando las tácticas…", "Loading the tactics…", "Carregando as táticas…"));
        std::string error;
        bundle_ = sbr::Bundle::open(source_.path, error);
        if (!bundle_ && !fallback_.path.empty() && fallback_.path != source_.path) {
            host_->log(("snake: downloaded tactics did not load, the ROM's instead: " + error).c_str());
            source_ = fallback_;
            bundle_ = sbr::Bundle::open(source_.path, error);
        }
        if (!bundle_) {
            host_->log(("snake: no tactics: " + error).c_str());
        } else {
            entries_ = bundle_->entries();
            for (auto& e : entries_) tactics.push_back(e.get());
        }
    }
    // Who takes the seats when fewer than all play: the best on this phone first, by each name's best score in the
    // learning file (a tactic's weighed by its code, as its ranking is). Ties, and every name on a phone with no
    // history, go in a different order each match, so a small match is not always the same alphabetical few.
    std::string q = saveDir_ + "/" + QTABLES;
    if (!fs::exists(q) && fs::exists(saveDir_ + "/" + KOTLIN_QTABLES)) q = saveDir_ + "/" + KOTLIN_QTABLES;
    const auto bests = sbr::Brain::bests(q);
    auto bestOf = [&bests](const std::string& name) {
        const char* old = sbr::Names::before(name);  // a renamed entry's record may still be under its old name
        for (auto& b : bests)
            if (b.first == name || (old && b.first == old)) return b.second;
        return 0;
    };
    std::mt19937_64 order{uint64_t(seed_)};
    std::shuffle(tactics.begin(), tactics.end(), order);
    std::stable_sort(tactics.begin(), tactics.end(), [&bestOf](const sbr::TacticEntry* a, const sbr::TacticEntry* b) {
        return bestOf(a->name) * a->codeFactor > bestOf(b->name) * b->codeFactor;
    });
    std::vector<std::string> learners(sbr::Rules::PHILOSOPHERS, sbr::Rules::PHILOSOPHERS + sbr::Rules::PHILOSOPHER_COUNT);
    std::shuffle(learners.begin(), learners.end(), order);
    std::stable_sort(learners.begin(), learners.end(),
                     [&bestOf](const std::string& a, const std::string& b) { return bestOf(a) > bestOf(b); });
    const int chosen = settings_.snakeCount();
    int wanted = chosen > 0 ? chosen : sbr::Rules::defaultSnakes(int(tactics.size()) + humans_);
    int width, height;
    Settings::boardSize(settings_.board, width, height);
    if (width == 0) sbr::Rules::board(wanted, width, height);
    // the snakes start side by side on the middle row: at most one per column
    int snakes = std::clamp(wanted, std::max(1, humans_), std::min(MAX_SNAKES, width - 2));
    // The learners keep LEARNER_SEATS seats (as the automatic count gives them), never more than half; the models take
    // the rest, and seats beyond the models go to more learners.
    const int seats = std::max(0, snakes - humans_);
    const int learnerSeats = std::min(seats / 2, std::max(LEARNER_SEATS, seats - int(tactics.size())));
    if (int(tactics.size()) > seats - learnerSeats) tactics.resize(size_t(seats - learnerSeats));
    if (resume_) {
        // the saved board: each model's tactic in its own slot (none, a learner, when the bundle lacks it now)
        width = resume_->arena.width;
        height = resume_->arena.height;
        snakes = int(resume_->arena.snakes.size());
        tactics.clear();
        for (int i = humans_; i < snakes; i++) {
            sbr::TacticEntry* found = nullptr;
            for (auto& e : entries_)
                if (!resume_->tactics[size_t(i)].empty() && e->name == resume_->tactics[size_t(i)]) found = e.get();
            tactics.push_back(found);
        }
    }
    std::vector<sbr::TacticEntry*> playing;
    for (auto* t : tactics)
        if (t) playing.push_back(t);

    plan_.tactics = playing;
    plan_.width = width;
    plan_.height = height;
    plan_.snakes = snakes;
    plan_.threads = std::clamp(host_->cpu_cores, 1, MAX_THREADS);
    plan_.turnsPerSecond = settings_.turnsPerSecond;
    plan_.locked = settings_.lockedBudget;
    plan_.lockedFuel = settings_.lockedFuel;
    plan_.bundleSha = source_.sha256;
    double rate = 0;
    if (!plan_.locked && !playing.empty()) {
        note(fmt(tr("Midiendo este equipo con %1 en %2…", "Measuring this device with %1 on %2…", "Medindo este aparelho com %1 em %2…"),
                 {counted((long long)playing.size(), TACTICS), counted(plan_.threads, THREADS)}));
        rate = measureFuelPerMs(plan_);
        if (stopping_) return false;
    }
    budget_ = budgetFor(plan_, rate, host_);

    note(tr("Preparando la arena…", "Setting up the arena…", "Preparando a arena…"));
    sbr::ArenaConfig cfg;
    cfg.width = width;
    cfg.height = height;
    cfg.snakes = snakes;
    cfg.foods = resume_ ? resume_->arena.foodsWanted
                        : std::max(MIN_FOODS, int(std::nearbyint(snakes * Settings::foodPerSnake(settings_.food))));
    cfg.seed = seed_;
    cfg.humans = humans_;
    cfg.fuel = budget_.perCall;
    cfg.budgetNanos = budget_.callNanos;
    cfg.threads = plan_.threads;
    cfg.rivalsKillAt = Settings::rivalsKillAt(settings_.touch, width, height, snakes);
    cfg.comeback = settings_.comeback;
    cfg.dqnNames = learners;
    brain_ = std::make_unique<sbr::Brain>(seed_);
    arena_ = std::make_unique<sbr::Arena>(cfg, tactics, brain_.get());
    if (!resume_) {
        sbr::Brain::load(q, brain_.get(), arena_->snakes);
    } else if (!arena_->applyState(resume_->arena) || !brain_->applyState(resume_->brain)) {
        host_->log("snake: the save state does not fit this match");
    }
    arena_->events = &events_;
    arena_->onEpisodeEnd = [this] { save(true); };
    arena_->beforeNewEpisode = [this] { beforeNewEpisode(); };
    looks_ = looksFor(arena_->snakes);
    colors_.clear();
    for (auto& l : looks_) colors_.push_back(l.body);
    players_ = std::make_unique<Players>(saveDir_ + "/players.json");
    std::vector<std::string> names;
    for (int i = 0; i < humans_; i++) names.push_back(settings_.nameOf(i));
    savedFoods_.assign(size_t(humans_), 0);
    if (!resume_) {
        players_->startGame(names);
    } else {
        // a restored match is the same game: the players' foods already counted stay counted
        for (int i = 0; i < humans_; i++) savedFoods_[size_t(i)] = arena_->snakes[size_t(i)]->foodsEaten;
        savedAt_ = refreshedAt_ = standingsAt_ = playMs_;
    }
    WatchContext ctx;
    ctx.arena = arena_.get();
    ctx.brain = brain_.get();
    ctx.players = players_.get();
    ctx.colors = &colors_;
    ctx.nameOf = [this](const sbr::Snake& s) { return nameOf(s); };
    ctx.playerName = [this](int i) { return settings_.nameOf(i); };
    ctx.humans = humans_;
    ctx.dqnOnly = settings_.dqnOnly || playing.empty();
    watch_ = std::make_unique<Watch>(ctx);
    if (!settings_.dqnOnly && playing.empty())
        watch_->announce(tr("No se pudieron cargar las tácticas: juegan solo serpientes DQN",
                            "The tactics could not be loaded: only DQN snakes play",
                            "Não foi possível carregar as táticas: jogam só cobras DQN"),
                         ALERT, 0, 10000);
    watch_->announce(budget_.describe(), 0xB0BEC5, 0, 10000, false);
    standings_ = sbr::Standings::of(*arena_, [this](const sbr::Snake& s) {
        return s.kind == sbr::Kind::TACTIC ? sbr::Standings::shortName(s.name) : nameOf(s);
    });
    publish(false);
    return true;
}

void Match::run() {
    if (!prepare()) {
        if (!stopping_) state_ = State::FAILED;
        return;
    }
    windowStart_ = steadyNs();
    state_ = State::PLAYING;
    while (true) {
        {
            std::unique_lock<std::mutex> l(lock_);
            cv_.wait(l, [this] { return stopping_ || credits_ >= 1; });
            if (stopping_) break;
            credits_ -= 1;
        }
        std::lock_guard<std::timed_mutex> g(playLock_);
        step();
        // a copy for a save asked during the wait between episodes, every KEEP_TURNS turns (a few seconds of play)
        if (arena_->frame - keptAt_ >= KEEP_TURNS || arena_->frame < keptAt_) {
            sbr::StateWriter w;
            writeMatch(w);
            std::lock_guard<std::mutex> k(keptLock_);
            kept_.swap(w.out);
            keptAt_ = arena_->frame;
        }
    }
}

void Match::frame(int fps, bool gap) {
    fps_ = std::max(1, fps);
    if (state_ != State::PLAYING) return;
    // whole milliseconds, the remainder carried, so the play clock keeps the real pace at any frame rate
    msCarry_ += 1000;
    const int64_t ms = msCarry_ / fps_;
    msCarry_ %= fps_;
    playMs_ += ms;
    std::lock_guard<std::mutex> g(lock_);
    if (gap && !countdown_ && hold_ <= 0) {
        hold_ = LOCATE_MS * fps_ / 1000;
        countdown_ = false;
    }
    if (episodeEnd_) {
        waitLeft_ -= ms;
        if (waitLeft_ <= 0) cv_.notify_all();
        return;
    }
    if (hold_ > 0) {
        hold_--;
        return;
    }
    credits_ = std::min(MAX_BACKLOG, credits_ + double(settings_.turnsPerSecond) / fps_);
    if (credits_ >= 1) cv_.notify_all();
}

void Match::steer(int player, int move) {
    if (state_ == State::PLAYING && player >= 0 && player < humans_ && arena_) arena_->steer(player, move);
}

void Match::goOn() {
    goOn_ = true;
    cv_.notify_all();
}

void Match::step() {
    sbr::Arena& a = *arena_;
    // a new episode (the first one too): everybody on new places, a 3-2-1 before they move
    if (a.episode != lastEpisode_) {
        lastEpisode_ = a.episode;
        if (a.episode > 0) {
            refresh(budget_, host_);
            a.setFuel(budget_.perCall, budget_.callNanos);
            refreshedAt_ = playMs_;
        }
        {
            std::lock_guard<std::mutex> g(lock_);
            hold_ = COUNTDOWN_S * fps_;
            countdown_ = true;
            credits_ = 0;
        }
        publish(false);
        return;
    }
    if (countdown_ && hold_ <= 0) countdown_ = false;
    a.tick();
    ticks_++;
    // the episode-end wait runs inside the turn (Arena::tick calls beforeNewEpisode): it is not the turn's time
    int64_t turnNanos = std::max<int64_t>(0, a.lastTickNanos - waitedNanos_);
    waitedNanos_ = 0;
    tickNanos_ += turnNanos;
    tickNanosMax_ = std::max<int64_t>(tickNanosMax_, turnNanos);
    int64_t now = playMs_;
    watch_->take(events_, now);
    windowTurns_++;
    int64_t t = steadyNs();
    if (t - windowStart_ >= 1'000'000'000LL) {
        tps_ = windowTurns_ * 1e9 / double(t - windowStart_);
        windowStart_ = t;
        windowTurns_ = 0;
    }
    if (now - refreshedAt_ >= REFRESH_MS) {
        refreshedAt_ = now;
        int64_t before = budget_.perCall;
        refresh(budget_, host_);
        a.setFuel(budget_.perCall, budget_.callNanos);
        if (budget_.perCall < before * 9 / 10 || budget_.perCall > before * 11 / 10)
            watch_->announce(budget_.describe(), 0xB0BEC5, now, Watch::MESSAGE_MS, false);
    }
    if (now - savedAt_ >= SAVE_MS) {
        savedAt_ = now;
        save(false);
    }
    bool table = now - standingsAt_ >= sbr::Standings::REFRESH_MS;
    if (table) standingsAt_ = now;
    publish(table);
}

void Match::publish(bool standings) {
    const sbr::Arena& a = *arena_;
    auto s = std::make_shared<Snapshot>();
    s->width = a.width;
    s->height = a.height;
    s->cells.assign(size_t(a.cells), 0);
    // a head flashes red while a rule changes for its snake, as in SNAKES.py
    bool blink = (playMs_ / BLINK_MS) % 2 == 0;
    s->links.assign(size_t(a.cells), 0);
    const int w = a.width;
    // joins two neighbouring segments (not across the board's edge, where the board wraps)
    auto join = [&](int p, int q) {
        int lo = std::min(p, q), hi = std::max(p, q);
        if (hi == lo + 1 && lo / w == hi / w) s->links[size_t(lo)] |= Snapshot::LINK_RIGHT;
        else if (hi == lo + w) s->links[size_t(lo)] |= Snapshot::LINK_DOWN;
    };
    for (auto& sp : a.snakes) {
        const sbr::Snake& sn = *sp;
        const Look& look = looks_[size_t(sn.id)];
        for (int k = sn.body.size() - 1; k >= 1; k--) {
            int cell = sn.body[k];
            if (cell < 0) continue;
            s->cells[size_t(cell)] = look.body;
            if (sn.body[k - 1] >= 0) join(cell, sn.body[k - 1]);
        }
        int head = sn.alive ? sn.body.head() : -1;  // a snake out of the episode is not on the board
        if (head >= 0) {
            s->cells[size_t(head)] = blink && (sn.warning || a.frame < sn.flashUntil) ? ALERT : look.head;
            s->links[size_t(head)] |= Snapshot::HEAD_CELL;
        }
        if (sn.alive) s->left++;
        if (sn.kind == sbr::Kind::TACTIC) s->tactics++;
        if (sn.kind == sbr::Kind::DQN) s->dqn++;
    }
    // food on top of the bodies (snakes overlap, and a dead snake leaves food under the living): everyone sees it
    for (int i = 0; i < a.foodCount(); i++) {
        int f = a.foods[size_t(i)];
        if (!(s->links[size_t(f)] & Snapshot::HEAD_CELL)) s->cells[size_t(f)] = FOOD;
    }
    for (int i = 0; i < humans_; i++) {
        const sbr::Snake& sn = *a.snakes[size_t(i)];
        Snapshot::Human h;
        h.head = sn.alive ? sn.body.head() : -1;
        h.out = !sn.alive;
        h.dir = sn.dir;
        h.score = sn.score;
        h.episodeBest = sn.episodeBest;
        h.color = colors_[size_t(i)];
        h.headColor = looks_[size_t(i)].head;
        h.name = settings_.nameOf(i);
        if (sn.alive)
            for (int k = 0; k < sn.body.size(); k++)
                if (sn.body[k] >= 0) h.body.push_back(sn.body[k]);
        s->humans.push_back(h);
    }
    s->turn = a.frame;
    s->episode = a.episode + 1;
    s->snakes = int(a.snakes.size());
    s->rivalsKillAt = a.cfg.rivalsKillAt;
    s->turnsPerSecond = tps_;
    s->tickMs = a.lastTickNanos / 1e6;
    s->decideMs = a.lastDecideNanos / 1e6;
    s->budget = budget_.brief();
    s->thermal = budget_.thermal;
    if (standings)
        standings_ = sbr::Standings::of(a, [this](const sbr::Snake& x) {
            return x.kind == sbr::Kind::TACTIC ? sbr::Standings::shortName(x.name) : nameOf(x);
        });
    s->standings = standings_;
    s->colors = colors_;
    std::lock_guard<std::mutex> g(snapLock_);
    snap_ = std::move(s);
}

std::shared_ptr<const Snapshot> Match::snapshot() const {
    std::lock_guard<std::mutex> g(snapLock_);
    return snap_;
}

// Every snake has died once: the match waits for the players (A) or goes on by itself after a minute of play.
void Match::beforeNewEpisode() {
    Json e = Json::object();
    e.set("episode", double(arena_->episode + 1)).set("turns", double(arena_->frame)).set("fuel_per_call", double(budget_.perCall));
    e.set("thermal", double(budget_.thermal));
    episodes_.a.push_back(e);
    publish(true);
    std::unique_lock<std::mutex> l(lock_);
    goOn_ = false;
    waitLeft_ = EPISODE_WAIT_MS;
    episodeEnd_ = true;
    int64_t waitStart = steadyNs();
    cv_.wait(l, [this] { return stopping_ || goOn_ || waitLeft_ <= 0; });
    waitedNanos_ += steadyNs() - waitStart;
    episodeEnd_ = false;
    credits_ = 0;
}

void Match::save(bool episodeEnded) {
    if (!arena_) return;
    const int64_t started = steadyNs();
    std::error_code ec;
    fs::create_directories(saveDir_, ec);
    if (!sbr::Brain::save(saveDir_ + "/" + QTABLES, brain_.get(), arena_->snakes, arena_->episode))
        host_->log("snake: learning not saved");
    for (int i = 0; i < humans_; i++) {
        const sbr::Snake& s = *arena_->snakes[size_t(i)];
        int place = 1;
        for (auto& o : arena_->snakes) place += o->rankingScore() > s.rankingScore();
        players_->update(settings_.nameOf(i), s.bestScore(), place, s.foodsEaten - savedFoods_[size_t(i)], episodeEnded);
        savedFoods_[size_t(i)] = s.foodsEaten;
    }
    players_->save();
    using sbr::Telemetry::json;
    sbr::Telemetry::Fields run{{"platform", json(std::string("android"))},
                               {"app", json(std::string("EmuGaMind"))},
                               {"players", std::to_string(humans_)},
                               {"turns_per_second", std::to_string(settings_.turnsPerSecond)},
                               {"dqn_only", settings_.dqnOnly ? "true" : "false"},
                               {"rivals_kill_at", rivalsKillAtJson()},
                               {"comeback", json(std::string(COMEBACK_NAMES[settings_.comeback]))},
                               {"threads", std::to_string(budget_.threads)},
                               {"fuel_per_call", std::to_string(budget_.perCall)},
                               {"fuel_per_ms", json(budget_.fuelPerMs)},
                               {"budget_locked", budget_.locked ? "true" : "false"},
                               {"tactics_built", json(source_.built)},
                               {"tactics_sha256", json(source_.sha256)}};
    if (!sbr::Telemetry::write(saveDir_ + "/telemetry.json", *arena_, brain_.get(), run, {}, localTime()))
        host_->log("snake: telemetry not saved");
    // what a save costs on this device (the learning, the players and the telemetry), for the heat tests
    char line[64];
    std::snprintf(line, sizeof line, "snake: saved in %.1f ms", double(steadyNs() - started) / 1e6);
    host_->log(line);
}

std::string Match::rivalsKillAtJson() const {
    int at = arena_ ? arena_->cfg.rivalsKillAt : sbr::Rules::NEVER;
    return at >= sbr::Rules::NEVER ? "null" : std::to_string(at);
}

Json Match::finish(bool record) {
    if (thread_.joinable()) {
        {
            std::lock_guard<std::mutex> g(lock_);
            stopping_ = true;
        }
        cv_.notify_all();
        thread_.join();
    }
    Json r = Json::object();
    if (!arena_) return r;
    save(false);
    const sbr::Arena& a = *arena_;
    r.set("date", startedAt_).set("ended", localTime()).set("play_seconds", double(playMs_ / 1000));
    r.set("rivals_kill_at", Json::parse(rivalsKillAtJson()));
    r.set("comeback", COMEBACK_NAMES[settings_.comeback]);
    r.set("turns", double(a.frame)).set("episodes", double(a.episode + 1)).set("snakes", double(a.snakes.size()));
    r.set("board", std::to_string(a.width) + "x" + std::to_string(a.height)).set("seed", double(seed_));
    r.set("turns_per_second", double(settings_.turnsPerSecond));
    Json tm = Json::object();
    tm.set("average", ticks_ ? double(tickNanos_) / double(ticks_) / 1e6 : 0.0).set("max", double(tickNanosMax_) / 1e6);
    r.set("turn_ms", tm);
    Json b = Json::object();
    b.set("locked", budget_.locked).set("fuel_per_call", double(budget_.perCall)).set("rule", double(budget_.rule));
    b.set("fuel_per_ms", budget_.fuelPerMs).set("threads", double(budget_.threads)).set("lowest", double(budget_.lowest));
    b.set("highest", double(budget_.highest)).set("thermal", double(budget_.thermal)).set("battery", double(budget_.level));
    b.set("text", budget_.describe());
    r.set("budget", b);
    r.set("episode_budgets", episodes_);
    Json t = Json::object();
    t.set("built", source_.built).set("sha256", source_.sha256).set("updated", source_.updated);
    r.set("tactics", t);
    Json top;
    top.type = Json::ARRAY;
    auto rows = sbr::Standings::of(a, [this](const sbr::Snake& x) {
        return x.kind == sbr::Kind::TACTIC ? sbr::Standings::shortName(x.name) : nameOf(x);
    });
    for (auto& row : rows) {
        Json o = Json::object();
        o.set("place", double(row.place)).set("name", row.name).set("episode", double(row.episode));
        o.set("best", double(row.best)).set("ranking", row.ranking).set("deaths", double(row.deaths));
        o.set("human", row.snake < humans_);
        top.a.push_back(o);
    }
    // the first 20 and every player
    Json kept;
    kept.type = Json::ARRAY;
    for (size_t i = 0; i < top.a.size(); i++)
        if (i < 20 || top.a[i].flag("human")) kept.a.push_back(top.a[i]);
    r.set("standings", kept);
    if (record) {
        History h(saveDir_ + "/games.json");
        h.add(r);
        h.save();
    }
    // the arena goes before the tactics it runs
    arena_.reset();
    watch_.reset();
    entries_.clear();
    bundle_.reset();
    return r;
}

bool Match::writeState(sbr::StateWriter& w) {
    if (state_ != State::PLAYING) return false;
    if (!episodeEnd_) {
        std::unique_lock<std::timed_mutex> l(playLock_, std::chrono::milliseconds(250));
        if (l.owns_lock() && !episodeEnd_) {
            writeMatch(w);
            return true;
        }
    }
    std::lock_guard<std::mutex> k(keptLock_);
    if (kept_.empty()) return false;
    w.raw(kept_.data(), kept_.size());
    return true;
}

void Match::writeMatch(sbr::StateWriter& w) const {
    w.pod(seed_);
    w.pod(int64_t(playMs_));
    w.str(startedAt_);
    w.str(episodes_.dump());
    w.pod(uint32_t(arena_->snakes.size()));
    for (auto& s : arena_->snakes) w.str(s->entry ? s->entry->name : std::string());
    arena_->writeState(w);
    brain_->writeState(w);
}

bool Match::Resume::read(sbr::StateReader& r, Resume& out) {
    out.seed = r.pod<int64_t>();
    out.playMs = r.pod<int64_t>();
    out.startedAt = r.str(256);
    out.episodes = r.str(16 << 20);
    auto n = r.pod<uint32_t>();
    if (!r.ok || n == 0 || n > uint32_t(MAX_SNAKES)) return false;
    out.tactics.resize(n);
    for (auto& t : out.tactics) t = r.str(256);
    return r.ok && sbr::Arena::readState(r, out.arena) && out.arena.snakes.size() == n &&
           sbr::Brain::readState(r, out.brain);
}

}  // namespace game
