// check: what happens to a tactic file before it plays (the Kotlin arena's Check.kt): the safe-subset checker and the
// compiler (tools/sbr_build.py builds a bundle of the files), then 216 random positions on two boards in every rule
// phase and a crowd test (400 snakes on 390 x 180, the 400-snake fuel budget). Each call is cut off at twice its
// budget, as in a game. FAIL: rejected by the checker, any fault or invalid move, a median call cut off. WARNING: the
// crowd average above the budget. Positions come from the same generator as the Kotlin check.
#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "api_access.h"
#include "common.h"
#include "kotlin_random.h"

namespace sbr {

namespace {

using sapi::detail::Access;

// One synthetic position and the memory its views point to.
struct Position {
    std::vector<int> me, foods, marks, queue, validMoves;
    std::vector<std::vector<int>> bodiesOf;
    std::vector<sapi::Enemy> all;
    std::vector<int8_t> bodies;
    std::vector<float> state = std::vector<float>(16);
    int markCounter = 0;
    FoodRace race;
    sapi::Perception p;
};

std::vector<int> walk(int w, int h, int length, bool wrap, KotlinRandom& rnd) {
    int x = rnd.nextInt(w), y = rnd.nextInt(h);
    std::vector<int> out(static_cast<size_t>(length));
    out[0] = y * w + x;
    for (int i = 1; i < length; i++) {
        int d = rnd.nextInt(4);
        x += Rules::DX[d];
        y += Rules::DY[d];
        if (wrap) {
            x = floorMod(x, w);
            y = floorMod(y, h);
        } else {
            x = std::clamp(x, 0, w - 1);
            y = std::clamp(y, 0, h - 1);
        }
        out[size_t(i)] = y * w + x;
    }
    return out;
}

std::unique_ptr<Position> position(int w, int h, int score, KotlinRandom& rnd, int enemies = 14, int foods = 12,
                                   std::vector<int> enemyScores = {0, 5, 50, 150, 250, 310, 400},
                                   int maxEnemyLen = 900) {
    auto pos = std::make_unique<Position>();
    Position& q = *pos;
    q.me = walk(w, h, std::min(score + 1, 900), score < Rules::WALL_COLLISION, rnd);
    q.bodies.assign(size_t(w * h), 0);
    auto add = [&](const std::vector<int>& b) {
        for (int c : b)
            if (q.bodies[size_t(c)] < 127) q.bodies[size_t(c)]++;
    };
    add(q.me);
    q.bodiesOf.resize(size_t(enemies));
    q.all.resize(size_t(enemies + 1));
    for (int i = 0; i < enemies; i++) {
        int s = enemyScores[size_t(rnd.nextInt(int(enemyScores.size())))];
        int len = maxEnemyLen < 900 ? 1 + rnd.nextInt(maxEnemyLen) : std::min(s + 1, 900);
        q.bodiesOf[size_t(i)] = walk(w, h, len, s < Rules::WALL_COLLISION, rnd);
        add(q.bodiesOf[size_t(i)]);
        sapi::Enemy& e = q.all[size_t(i + 1)];
        e.id = i + 1;
        e.score = s;
        e.direction = rnd.nextInt(4);
        e.body = Access::view(q.bodiesOf[size_t(i)].data(), len);
    }
    sapi::Perception& p = q.p;
    p.width = w;
    p.height = h;
    p.turn = 1;
    p.myId = 0;
    p.myScore = score;
    int dir = rnd.nextInt(4);
    p.myDirection = dir;
    q.all[0].body = Access::view(q.me.data(), int(q.me.size()));
    p.myBody = q.all[0].body;
    q.foods.resize(size_t(foods));
    for (int& f : q.foods) f = rnd.nextInt(w * h);
    p.foods = Access::view(q.foods.data(), foods);
    p.enemies = Access::enemies(q.all.data(), enemies + 1, 0);
    p.bodies = Access::view(reinterpret_cast<const sapi::i8*>(q.bodies.data()), w * h);
    p.selfCollision = score >= Rules::SELF_COLLISION + 10;
    p.selfCollisionWarning = score >= Rules::SELF_COLLISION && score < Rules::SELF_COLLISION + 10;
    p.wallCollision = score >= Rules::WALL_COLLISION;
    p.enemyCollision = score >= Rules::ENEMY_COLLISION;
    p.toroidal = score < Rules::WALL_COLLISION;
    q.validMoves = q.me.size() >= 2 ? Arena::VALID[dir] : Arena::VALID[4];
    p.validMoves = Access::view(q.validMoves.data(), int(q.validMoves.size()));
    const int hunger[3] = {0, 500, 1200};
    p.turnsWithoutFood = hunger[rnd.nextInt(3)];
    p.starvationTurns = Rules::STARVATION_TURNS;
    const float reward[3] = {0.f, 15.f, -1.2f};
    p.previousReward = reward[rnd.nextInt(3)];
    p.stateVector16 = Access::view(q.state.data(), 16);
    q.marks.assign(size_t(w * h), 0);
    q.queue.assign(size_t(w * h + 1), 0);
    p.marks = Access::scratch(q.marks.data(), w * h);
    p.queue = Access::scratch(q.queue.data(), w * h + 1);
    Access::markCounter(p, &q.markCounter);
    std::vector<int> heads(static_cast<size_t>(enemies)), ids(static_cast<size_t>(enemies));
    for (int k = 0; k < enemies; k++) {
        heads[size_t(k)] = q.bodiesOf[size_t(k)][0];
        ids[size_t(k)] = k + 1;
    }
    q.race.compute(w, h, p.toroidal, q.foods, heads.data(), ids.data(), enemies);
    q.race.attach(p);
    return pos;
}

struct Outcome {
    int move, fault;
    int64_t fuel;
    double ms;
};

Outcome call(const SbrTactic& t, void* inst, sapi::Perception& p, int64_t fuel) {
    const int64_t cutoff = Rules::CUTOFF_FACTOR * fuel;
    Access::clock(p, cutoff, fuel, fuel * 1'000'000 / Rules::FUEL_PER_MS);
    SbrCall c{cutoff, Rules::MEMORY_PER_TACTIC, Rules::MAX_DEPTH, 0};
    int64_t t0 = nanoTime();
    int m = t.decide(inst, &p, &c);
    return {m, c.fault, cutoff - c.fuel, (nanoTime() - t0) / 1e6};
}

bool battery(const SbrTactic& t, std::string& line) {
    SbrCall c{Rules::budgetFuel(1), Rules::MEMORY_PER_TACTIC, Rules::MAX_DEPTH, 0};
    void* inst = t.create(&c);
    if (!inst) {
        line = std::string("FAIL constructor: ") + faultName(c.fault);
        return false;
    }
    KotlinRandom rnd(7);
    int errors = 0, invalid = 0, cut = 0;
    std::string first;
    std::vector<int64_t> fuel;
    std::vector<double> times;
    const int SCORES[] = {0, 20, 99, 120, 199, 210, 299, 305, 420};
    const int64_t budget = Rules::budgetFuel(1);
    auto note = [&](const Outcome& r, const sapi::Perception& p) {
        if (r.fault == sapi::detail::FUEL) cut++;
        else if (r.fault) {
            errors++;
            if (first.empty()) first = faultName(r.fault);
        } else {
            bool ok = false;
            for (int m : p.validMoves) ok |= m == r.move;
            invalid += !ok;
        }
    };
    for (int round = 0; round < 3; round++) {
        for (auto [w, h] : {std::pair{192, 108}, std::pair{50, 35}}) {
            for (int score : SCORES) {
                for (int k = 0; k < 12; k++) {
                    auto pos = position(w, h, score, rnd);
                    Outcome r = call(t, inst, pos->p, budget);
                    if (round < 2) continue;  // warm-up rounds
                    note(r, pos->p);
                    fuel.push_back(r.fuel);
                    times.push_back(r.ms);
                }
            }
        }
    }
    std::sort(fuel.begin(), fuel.end());
    std::sort(times.begin(), times.end());
    const int64_t crowdBudget = Rules::budgetFuel(400);
    std::vector<std::unique_ptr<Position>> crowd;
    const int crowdScores[4] = {50, 150, 250, 310};
    for (int k = 0; k < 12; k++) crowd.push_back(position(390, 180, crowdScores[k % 4], rnd, 399, 320, {5, 150, 250, 310}, 160));
    std::vector<int64_t> crowdFuel;
    std::vector<double> crowdMs;
    int crowdCut = 0;
    for (int round = 0; round < 4; round++) {
        for (auto& pos : crowd) {
            Outcome r = call(t, inst, pos->p, crowdBudget);
            if (round == 0) continue;
            if (r.fault == sapi::detail::FUEL) crowdCut++;
            else note(r, pos->p);
            crowdFuel.push_back(r.fuel);
            crowdMs.push_back(r.ms);
        }
    }
    std::sort(crowdFuel.begin(), crowdFuel.end());
    double crowdAvg = 0;
    for (int64_t f : crowdFuel) crowdAvg += double(f);
    crowdAvg /= double(crowdFuel.size());
    double crowdMsAvg = 0;
    for (double m : crowdMs) crowdMsAvg += m;
    crowdMsAvg /= double(crowdMs.size());
    int64_t kb = t.memory(inst) / 1024;
    t.destroy(inst);
    char buf[640];
    std::snprintf(buf, sizeof buf,
                  "errors=%d, invalid=%d, out of fuel=%d; fuel median %" PRId64 ", p99 %" PRId64 ", max %" PRId64
                  " (budget %" PRId64 "); %.3f ms median; 400-snake crowd: fuel avg %.0f, median %" PRId64
                  " (budget %" PRId64 "), %d cut off, %.3f ms avg; memory %" PRId64 " KB per snake",
                  errors, invalid, cut, fuel[fuel.size() / 2], fuel[size_t(fuel.size() * 0.99)], fuel.back(), budget,
                  times[times.size() / 2], crowdAvg, crowdFuel[crowdFuel.size() / 2], crowdBudget, crowdCut,
                  crowdMsAvg, kb);
    line = buf;
    if (errors > 0 || invalid > 0) {
        line += "  FAIL " + (first.empty() ? std::string("invalid moves") : first);
        return false;
    }
    if (fuel[fuel.size() / 2] >= Rules::CUTOFF_FACTOR * budget) {
        line += "  FAIL the median call is cut off (twice the budget)";
        return false;
    }
    if (crowdFuel[crowdFuel.size() / 2] >= Rules::CUTOFF_FACTOR * crowdBudget) {
        line += "  FAIL the median crowd call is cut off at twice the budget (random moves)";
        return false;
    }
    if (crowdAvg > double(crowdBudget)) line += "  WARNING: crowd average above the fuel budget";
    if (kb > 256) line += "  WARNING: above 256 KB per snake";
    return true;
}

std::string python() {
    if (const char* p = std::getenv("SBR_PYTHON")) return p;
#if defined(_WIN32)
    return "py -3.15";
#else
    return "python3";
#endif
}

}  // namespace

int checkCommand(const Options& o) {
    std::vector<std::string> files = o.positional;
    if (files.empty()) files.push_back(o.str("folder", "../tactics/cpp"));
#if defined(_WIN32)
    const std::string target = "pc";
#else
    const std::string target = "linux-x86_64";
#endif
    std::string out = "build/check/" + bundleFile("check");
    std::filesystem::remove(out);
    std::string cmd = python() + " tools/sbr_build.py --quiet --target " + target + " --out " + out;
    for (auto& f : files) cmd += " \"" + f + "\"";
    std::fflush(stdout);
    int built = std::system(cmd.c_str());
    if (!std::filesystem::exists(out)) {
        std::printf("no bundle built (%d)\n", built);
        return 1;
    }
    std::string err;
    auto bundle = Bundle::open(out, err);
    if (!bundle) {
        std::printf("%s\n", err.c_str());
        return 1;
    }
    bool ok = built == 0;
    for (int i = 0; i < bundle->table().count; i++) {
        const SbrTactic& t = bundle->table().tactics[i];
        std::string line;
        bool good = battery(t, line);
        std::printf("%s %s.cpp: %d chars, %s\n", good ? "PASS" : "FAIL", t.name, t.chars, line.c_str());
        ok = ok && good;
    }
    return ok ? 0 : 1;
}

}  // namespace sbr
