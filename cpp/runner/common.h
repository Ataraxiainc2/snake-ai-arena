// The PC runner's shared pieces: options, bundles, the game digest.
#pragma once

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "arena.h"
#include "bundle_loader.h"

namespace sbr {

// Command-line options as --name value pairs (and bare --flags).
class Options {
public:
    explicit Options(const std::vector<std::string>& args) {
        for (size_t i = 0; i < args.size(); i++) {
            const std::string& a = args[i];
            if (a.rfind("--", 0) == 0) {
                if (i + 1 < args.size() && args[i + 1].rfind("--", 0) != 0) map_[a.substr(2)] = args[++i];
                else map_[a.substr(2)] = "true";
            } else {
                positional.push_back(a);
            }
        }
    }
    std::string str(const std::string& n, const std::string& d) const { auto it = map_.find(n); return it == map_.end() ? d : it->second; }
    int integer(const std::string& n, int d) const { auto it = map_.find(n); return it == map_.end() ? d : std::stoi(it->second); }
    int64_t i64(const std::string& n, int64_t d) const { auto it = map_.find(n); return it == map_.end() ? d : std::stoll(it->second); }
    double real(const std::string& n, double d) const { auto it = map_.find(n); return it == map_.end() ? d : std::stod(it->second); }
    bool flag(const std::string& n) const { auto it = map_.find(n); return it != map_.end() && it->second == "true"; }
    bool has(const std::string& n) const { return map_.count(n) > 0; }
    // --rivals-kill-at N: the score from which touching another snake kills; "never" as on the phone by default.
    // --comeback always|never|auto: what a snake does after dying (sbr::Comeback)
    int comeback() const {
        std::string v = str("comeback", "always");
        return v == "never" ? sbr::COMEBACK_NEVER : v == "auto" ? sbr::COMEBACK_AUTO : sbr::COMEBACK_ALWAYS;
    }
    int rivalsKillAt() const { return ruleScore("rivals-kill-at", sbr::Rules::ENEMY_COLLISION); }
    // --self-at N|never, --walls-at N|never: the scores from which the own body and the walls kill; --warning N: the
    // turns before a reached rule applies; --starvation N: the turns without food that kill
    int ruleScore(const char* key, int fallback) const {
        std::string v = str(key, "");
        return v.empty() ? fallback : v == "never" ? sbr::Rules::NEVER : std::stoi(v);
    }
    void rules(sbr::ArenaConfig& cfg) const {
        cfg.rivalsKillAt = rivalsKillAt();
        cfg.selfAt = ruleScore("self-at", sbr::Rules::SELF_COLLISION);
        cfg.wallsAt = ruleScore("walls-at", sbr::Rules::WALL_COLLISION);
        cfg.warningTurns = integer("warning", sbr::Rules::RULE_WARNING_TURNS);
        cfg.starvationTurns = integer("starvation", sbr::Rules::STARVATION_TURNS);
    }

    // Board in cells from --cells WxH, or --size WxH in pixels (20 px per cell).
    void board(int& w, int& h) const {
        for (const char* k : {"cells", "size"}) {
            auto it = map_.find(k);
            if (it == map_.end()) continue;
            size_t x = it->second.find_first_of("xX");
            w = std::stoi(it->second.substr(0, x));
            h = std::stoi(it->second.substr(x + 1));
            if (std::string(k) == "size") { w /= Arena::PX; h /= Arena::PX; }
            return;
        }
    }
    std::vector<std::string> positional;

private:
    std::map<std::string, std::string> map_;
};

inline int64_t nanoTime() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

inline int cpuCount() { return std::max(1u, std::thread::hardware_concurrency()); }

// Where bundles live by default.
inline std::string defaultBundle(const std::string& name) { return "build/bundles/" + bundleFile(name); }

// The organizer's reference ports (reference/*.cpp, checked and compiled like any tactic), named ref-<file>[#k],
// in this order: Kimi K3 High, Opus 5.5 IAN, Opus 5.5 NAI, Skeleton.
std::vector<std::unique_ptr<TacticEntry>> referenceEntries(const Bundle& refs, int copies);

// CRC32 of the game state: per snake id, life, score and cells, then the foods.
std::string digest(const Arena& a);

// Keeps a loop at fps turns per second (0 = as fast as possible).
class Pacer {
public:
    explicit Pacer(int fps) : fps_(fps), next_(nanoTime()) {}
    void await() {
        if (fps_ <= 0) return;
        int64_t step = 1'000'000'000LL / fps_;
        int64_t wait = next_ - nanoTime();
        if (wait > 0) std::this_thread::sleep_for(std::chrono::nanoseconds(wait));
        next_ = std::max(next_ + step, nanoTime() - step);
    }

private:
    int fps_;
    int64_t next_;
};

std::string localTime();

int benchCommand(const Options& o);
int runCommand(const Options& o);
int checkCommand(const Options& o);

}  // namespace sbr
