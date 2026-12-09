// bench: a real game at full speed, timed (the Kotlin arena's Bench.kt). Default: 400 snakes on the phone's 390 x 180
// board, the bundle's tactics plus copies of the reference ports for the rest (or DQN snakes with --dqn N). It plays
// --warmup turns and then times --ticks turns: the whole tick, the decide() phase and the engine around it.
//
// --digest N prints, every N turns, a CRC of the whole game state. A game depends only on its seed, its tactics and
// the fuel per call, so the same command gives the same lines on every machine and in the Kotlin arena (with
// --no-time-limit there: no call is cut off for time; here the same flag means unlimited fuel).
#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <map>

#include "brain.h"
#include "common.h"

namespace sbr {

int benchCommand(const Options& o) {
    int w = 390, h = 180;
    o.board(w, h);
    int snakes = o.integer("snakes", 400);
    int dqn = o.integer("dqn", 0);
    std::string err;
    std::unique_ptr<Bundle> tactics, refs;
    std::vector<std::unique_ptr<TacticEntry>> owned;
    std::vector<TacticEntry*> loaded;
    if (!o.flag("no-files")) {
        tactics = Bundle::open(o.str("bundle", defaultBundle("tactics")), err);
        if (!tactics) {
            std::printf("%s\n", err.c_str());
            return 2;
        }
        for (auto& e : tactics->entries()) {
            loaded.push_back(e.get());
            owned.push_back(std::move(e));
        }
    }
    refs = Bundle::open(o.str("refs-bundle", defaultBundle("reference")), err);
    if (!refs) {
        std::printf("%s\n", err.c_str());
        return 2;
    }
    // --ref NAME fills the rest with one port only (Skeleton: almost free, so the engine's own cost shows)
    std::vector<std::unique_ptr<TacticEntry>> fillOwned;
    std::vector<TacticEntry*> fill;
    if (o.flag("fill-loaded") && !loaded.empty()) {
        fill = loaded;
    } else {
        fillOwned = referenceEntries(*refs, 1);
        std::string r = o.str("ref", "");
        for (auto& e : fillOwned)
            if (r.empty() || e->name == "ref-" + r) fill.push_back(e.get());
    }
    if (fill.empty()) {
        std::printf("no reference port %s\n", o.str("ref", "").c_str());
        return 2;
    }
    int wanted = snakes - dqn;
    std::vector<TacticEntry*> entries = loaded;
    for (int k = 1; int(entries.size()) < wanted; k++) {
        for (TacticEntry* e : fill) {
            auto c = std::make_unique<TacticEntry>(*e);
            c->name = e->name + "#" + std::to_string(k);
            c->chars = 0;
            c->reference = true;
            entries.push_back(c.get());
            owned.push_back(std::move(c));
        }
    }
    if (int(entries.size()) > wanted) entries.resize(size_t(std::max(0, wanted)));

    ArenaConfig cfg;
    cfg.width = w;
    cfg.height = h;
    cfg.snakes = snakes;
    cfg.foods = o.integer("foods", Rules::defaultFoods(snakes));
    cfg.seed = o.i64("seed", 1);
    cfg.budgetNanos = o.i64("budget-us", 0) * 1000;
    cfg.fuel = o.flag("no-time-limit") ? -1 : o.i64("fuel", 0);
    cfg.threads = o.integer("threads", 1);
    cfg.rivalsKillAt = o.rivalsKillAt();
    cfg.comeback = o.comeback();
    std::unique_ptr<Brain> brain = dqn > 0 ? std::make_unique<Brain>(1) : nullptr;
    Arena arena(cfg, entries, brain.get());
    int warm = o.integer("warmup", 2000);
    int ticks = o.integer("ticks", 500);
    int digestEvery = o.integer("digest", 0);
    int64_t t0 = nanoTime();
    for (int i = 0; i < warm; i++) arena.tick();
    double warmMs = (nanoTime() - t0) / 1e6;
    for (auto& s : arena.snakes) {
        s->decCount = 0;
        s->decSumMs = s->decMaxMs = 0;
        s->timeouts = s->decOver = 0;
        s->exceptions = s->invalid = 0;
        s->fuelSum = s->fuelMax = 0;
    }
    int64_t total = 0, decide = 0, maxTick = 0;
    Pacer pace(o.integer("fps", 0));
    for (int i = 0; i < ticks; i++) {
        pace.await();
        arena.tick();
        if (digestEvery > 0 && arena.frame % digestEvery == 0)
            std::printf("digest turn %" PRId64 " %s\n", arena.frame, digest(arena).c_str());
        total += arena.lastTickNanos;
        decide += arena.lastDecideNanos;
        maxTick = std::max(maxTick, arena.lastTickNanos);
    }
    double avgLen = 0;
    int longest = 0, best = 0;
    for (auto& s : arena.snakes) {
        avgLen += s->body.size();
        longest = std::max(longest, s->body.size());
        best = std::max(best, s->bestScore());
    }
    avgLen /= double(arena.snakes.size());
    std::string fuel = arena.fuel >= INT64_MAX / 8
                           ? std::string("unlimited")
                           : std::to_string(arena.fuel) + " (cut off at " + std::to_string(arena.cutoff) + ")";
    std::printf("%d snakes (%d tactics, %d DQN) on %dx%d, %d foods, %d threads, fuel %s per call; warm-up %d turns in "
                "%.1f s\n",
                snakes, wanted, dqn, w, h, cfg.foods, cfg.threads, fuel.c_str(), warm, warmMs / 1000);
    std::printf("bodies: average %.1f cells, longest %d; best score %d\n", avgLen, longest, best);
    if (ticks > 0)
        std::printf("per turn: %.3f ms (max %.3f) = decide %.3f ms + engine %.3f ms -> %.0f turns/s\n",
                    total / 1e6 / ticks, maxTick / 1e6, decide / 1e6 / ticks, (total - decide) / 1e6 / ticks,
                    ticks * 1e9 / double(std::max<int64_t>(1, total)));
    std::map<std::string, std::vector<const Snake*>> byTactic;
    for (auto& s : arena.snakes)
        if (s->kind == Kind::TACTIC) byTactic[s->name.substr(0, s->name.find('#'))].push_back(s.get());
    for (auto& [name, ss] : byTactic) {
        int64_t calls = 0, timeouts = 0, fuelSum = 0, fuelMax = 0, errors = 0;
        double ms = 0, mx = 0;
        for (auto* s : ss) {
            calls += s->decCount;
            ms += s->decSumMs;
            mx = std::max(mx, s->decMaxMs);
            timeouts += s->timeouts;
            errors += s->exceptions;
            fuelSum += s->fuelSum;
            fuelMax = std::max(fuelMax, s->fuelMax);
        }
        std::printf("  %8.4f ms per call (max %.3f), fuel %" PRId64 " per call (max %" PRId64 "), %" PRId64
                    " timeouts, %" PRId64 " errors  %s x%zu\n",
                    ms / double(std::max<int64_t>(1, calls)), mx, fuelSum / std::max<int64_t>(1, calls), fuelMax,
                    timeouts, errors, name.c_str(), ss.size());
    }
    return 0;
}

}  // namespace sbr
