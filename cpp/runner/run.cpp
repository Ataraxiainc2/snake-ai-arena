// run: the unattended tournament (the Kotlin arena's Runner.kt). Games follow each other until --hours (or --ticks)
// is up; the bundle's tactics play, spare slots are learning DQN snakes; every --save-minutes and at each episode's
// end the telemetry and the DQN weights are saved in --out.
#include <atomic>
#include <cinttypes>
#include <csignal>
#include <cstdio>
#include <filesystem>

#include "brain.h"
#include "common.h"
#include "telemetry.h"

namespace sbr {

namespace {
std::atomic<bool> stopping{false};
void onSignal(int) { stopping = true; }

std::string top(const Arena& a, int n) {
    std::vector<const Snake*> v;
    for (auto& s : a.snakes) v.push_back(s.get());
    std::stable_sort(v.begin(), v.end(), [](auto* x, auto* y) { return x->rankingScore() > y->rankingScore(); });
    std::string out;
    for (int i = 0; i < n && i < int(v.size()); i++) {
        char b[160];
        std::snprintf(b, sizeof b, "%s%s %.1f", i ? ", " : "", v[size_t(i)]->name.c_str(), v[size_t(i)]->rankingScore());
        out += b;
    }
    return out;
}
}  // namespace

int runCommand(const Options& o) {
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);
    double hours = o.real("hours", 0);
    int64_t maxTicks = o.i64("ticks", 0);
    double roundMinutes = o.real("round-minutes", 0);
    int fps = o.integer("fps", 15);
    int64_t saveNs = int64_t(o.real("save-minutes", 5.0) * 60e9);
    std::string outDir = o.str("out", "build/run");
    std::filesystem::create_directories(outDir);
    std::string telemetryFile = outDir + "/telemetry.json", qFile = outDir + "/q_tables.bin";
    int64_t start = nanoTime();
    int64_t end = hours > 0 ? start + int64_t(hours * 3600e9) : INT64_MAX;
    std::vector<std::string> events{localTime() + " run started"};
    int64_t baseSeed = o.i64("seed", int64_t(std::time(nullptr) & 0x7fffffff));
    for (int round = 1; !stopping && nanoTime() < end; round++) {
        std::string err;
        std::vector<std::unique_ptr<TacticEntry>> owned;
        std::vector<TacticEntry*> entries;
        std::unique_ptr<Bundle> tactics = Bundle::open(o.str("bundle", defaultBundle("tactics")), err);
        if (tactics) {
            for (auto& e : tactics->entries()) {
                entries.push_back(e.get());
                owned.push_back(std::move(e));
            }
        } else {
            std::printf("[ARENA] no tactics bundle: %s\n", err.c_str());
        }
        std::unique_ptr<Bundle> refs;
        if (o.flag("refs")) {
            refs = Bundle::open(o.str("refs-bundle", defaultBundle("reference")), err);
            if (!refs) {
                std::printf("%s\n", err.c_str());
                return 2;
            }
            for (auto& e : referenceEntries(*refs, o.integer("ref-copies", 1))) {
                entries.push_back(e.get());
                owned.push_back(std::move(e));
            }
        }
        int players = int(entries.size());
        int snakes = o.integer("snakes", 0) > 0 ? o.integer("snakes", 0) : std::max(players, Rules::defaultSnakes(players));
        if (o.flag("no-dqn")) snakes = std::min(snakes, players);
        if (snakes <= 0) {
            std::printf("[ARENA] nothing to play\n");
            return 2;
        }
        ArenaConfig cfg;
        Rules::board(snakes, cfg.width, cfg.height);
        o.board(cfg.width, cfg.height);
        cfg.snakes = snakes;
        cfg.foods = o.integer("foods", 0) > 0 ? o.integer("foods", 0) : Rules::defaultFoods(snakes);
        cfg.seed = baseSeed + round - 1;
        cfg.budgetNanos = o.i64("budget-us", 0) * 1000;
        cfg.fuel = o.i64("fuel", 0);
        cfg.threads = o.integer("threads", std::min(cpuCount(), 8));
        cfg.rivalsKillAt = o.rivalsKillAt();
        cfg.comeback = o.comeback();
        std::unique_ptr<Brain> brain =
            snakes > players && !o.flag("no-dqn") ? std::make_unique<Brain>(cfg.seed) : nullptr;
        if (int(entries.size()) > snakes) entries.resize(size_t(snakes));
        Arena arena(cfg, entries, brain.get());
        Brain::load(qFile, brain.get(), arena.snakes);
        Telemetry::Fields info{{"platform", Telemetry::json(std::string("pc"))},
                               {"number", std::to_string(round)},
                               {"mode", Telemetry::json(std::string("unattended"))},
                               {"fps", std::to_string(fps)}};
        auto save = [&] {
            if (!Brain::save(qFile, brain.get(), arena.snakes, arena.episode)) std::printf("[SAVE] cannot write %s\n", qFile.c_str());
            if (!Telemetry::write(telemetryFile, arena, brain.get(), info, events, localTime()))
                std::printf("[SAVE] cannot write %s\n", telemetryFile.c_str());
        };
        arena.onEpisodeEnd = save;
        int dqnCount = 0;
        for (auto& s : arena.snakes) dqnCount += s->kind == Kind::DQN;
        std::printf("[ARENA] game %d: %dx%d cells, %d snakes (%d tactics, %d DQN), %d foods, seed %" PRId64
                    ", fuel %" PRId64 " per call (cut off at %" PRId64 "), %d threads\n",
                    round, cfg.width, cfg.height, snakes, players, dqnCount, cfg.foods, cfg.seed, arena.fuel,
                    arena.cutoff, cfg.threads);
        int64_t roundEnd = roundMinutes > 0 ? std::min(end, nanoTime() + int64_t(roundMinutes * 60e9)) : end;
        int64_t lastSave = nanoTime(), lastPrint = lastSave, lastFrame = 0;
        Pacer pace(fps);
        while (!stopping && nanoTime() < roundEnd && (maxTicks <= 0 || arena.frame < maxTicks)) {
            pace.await();
            arena.tick();
            int64_t now = nanoTime();
            if (now - lastPrint >= 30'000'000'000LL) {
                double rate = (arena.frame - lastFrame) * 1e9 / double(now - lastPrint);
                std::printf("[ARENA] turn %" PRId64 ", %.0f turns/s, episode %d: %s\n", arena.frame, rate,
                            arena.episode, top(arena, 3).c_str());
                std::fflush(stdout);
                lastPrint = now;
                lastFrame = arena.frame;
            }
            if (now - lastSave >= saveNs) {
                lastSave = now;
                save();
            }
        }
        save();
        std::printf("[ARENA] game %d done after %" PRId64 " turns: %s\n", round, arena.frame, top(arena, 3).c_str());
        if (maxTicks > 0) break;
    }
    std::printf("[ARENA] finished; telemetry in %s\n", telemetryFile.c_str());
    return 0;
}

}  // namespace sbr
