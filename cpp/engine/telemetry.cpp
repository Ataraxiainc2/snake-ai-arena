#include "telemetry.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <map>

#include "brain.h"

namespace sbr::Telemetry {

std::string json(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"') o += "\\\"";
        else if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n";
        else if (c < 0x20) {
            char b[8];
            std::snprintf(b, sizeof b, "\\u%04x", c);
            o += b;
        } else o += char(c);
    }
    return o + "\"";
}

std::string json(double v) {
    if (!std::isfinite(v)) return "null";
    char b[64];
    auto r = std::to_chars(b, b + sizeof b, v);
    std::string s(b, r.ptr);
    if (s.find_first_of(".e") == std::string::npos) s += ".0";
    return s;
}

namespace {
std::string num(int64_t v) { return std::to_string(v); }
// A rule's score, null when it never applies.
std::string rule(int v) { return v >= Rules::NEVER ? "null" : num(v); }
double round(double v, int digits) {
    double f = std::pow(10.0, digits);
    return std::round(v * f) / f;
}
std::string phase(int score) {
    if (score < 100) return "0-99";
    if (score < 200) return "100-199";
    if (score < 300) return "200-299";
    return "300+";
}
const char* type(const Snake& s) {
    switch (s.kind) {
        case Kind::HUMAN: return "human";
        case Kind::TACTIC: return "llm";
        default: return "dqn";
    }
}
// counts in first-seen order
std::string counts(const std::vector<std::string>& items) {
    std::vector<std::pair<std::string, int>> c;
    for (auto& i : items) {
        auto it = std::find_if(c.begin(), c.end(), [&](auto& p) { return p.first == i; });
        if (it == c.end()) c.emplace_back(i, 1); else it->second++;
    }
    std::string o = "{";
    for (size_t k = 0; k < c.size(); k++) o += (k ? ", " : "") + json(c[k].first) + ": " + num(c[k].second);
    return o + "}";
}
std::string object(const Fields& f) {
    std::string o = "{";
    for (size_t k = 0; k < f.size(); k++) o += (k ? ", " : "") + json(f[k].first) + ": " + f[k].second;
    return o + "}";
}
}  // namespace

bool write(const std::string& file, const Arena& a, const Brain* brain, const Fields& run,
           const std::vector<std::string>& events, const std::string& updated, const std::string& engine) {
    std::vector<const Snake*> ranked;
    for (auto& s : a.snakes) ranked.push_back(s.get());
    std::stable_sort(ranked.begin(), ranked.end(),
                     [](const Snake* x, const Snake* y) { return x->rankingScore() > y->rankingScore(); });
    std::vector<std::string> ranking;
    for (size_t i = 0; i < ranked.size(); i++) {
        const Snake& s = *ranked[i];
        ranking.push_back("[" + num(int64_t(i) + 1) + ", " + json(s.name) + ", " + json(round(s.rankingScore(), 1)) +
                          ", " + num(s.bestScore()) + ", " + (s.entry ? num(s.entry->chars) : "null") + ", " +
                          json(round(s.codeFactor(), 3)) + ", " + json(std::string(type(s))) + "]");
    }
    std::vector<std::string> llm;
    for (const Snake* sp : ranked) {
        const Snake& s = *sp;
        if (s.kind != Kind::TACTIC) continue;
        std::vector<const Life*> ended;
        for (auto& l : s.lives)
            if (l.cause != "episode_reset") ended.push_back(&l);
        std::vector<std::string> causes, phases, killers;
        for (auto* l : ended) {
            causes.push_back(l->cause);
            phases.push_back(phase(l->score));
            if (!l->killer.empty()) killers.push_back(l->killer);
        }
        std::map<int, std::vector<int64_t>> milestones;
        for (auto& l : s.lives)
            for (auto& m : l.turnsToScore) milestones[m.first].push_back(m.second);
        for (auto& m : s.milestones) milestones[m.first].push_back(m.second);
        Fields med;
        for (auto& [k, v] : milestones) {
            std::sort(v.begin(), v.end());
            med.emplace_back(std::to_string(k), num(v[v.size() / 2]));
        }
        std::string last = "[";
        size_t from = ended.size() > 8 ? ended.size() - 8 : 0;
        for (size_t k = from; k < ended.size(); k++) {
            const Life& l = *ended[k];
            last += std::string(k > from ? ", " : "") + "[" + num(l.score) + ", " + json(l.cause) + ", " +
                    (l.killer.empty() ? "null" : json(l.killer)) + ", " + num(l.endTurn - l.startTurn) + "]";
        }
        last += "]";
        double p99 = s.p99Ms();
        Fields ms{{"avg", s.decCount > 0 ? json(round(s.decSumMs / double(s.decCount), 3)) : "null"},
                  {"p99", p99 >= 0 ? json(round(p99, 3)) : "null"},
                  {"max", json(round(s.decMaxMs, 2))},
                  {"over_budget", num(s.decOver)}};
        Fields fuel{{"avg", s.decCount > 0 ? num(s.fuelSum / s.decCount) : "null"}, {"max", num(s.fuelMax)}};
        Fields f{{"max", num(s.bestScore())},
                 {"max_game", num(s.gameBest)},
                 {"now", num(s.score)},
                 {"foods", num(s.foodsEaten)},
                 {"deaths", counts(causes)},
                 {"death_score_phase", counts(phases)},
                 {"killed_by", counts(killers)},
                 {"ms", object(ms)},
                 {"fuel", object(fuel)},
                 {"timeouts", num(s.timeouts)},
                 {"errors", num(s.exceptions)},
                 {"invalid", num(s.invalid)},
                 {"first_error", s.firstError.empty() ? "null" : json(s.firstError)},
                 {"median_turns_to", object(med)},
                 {"last_lives", last}};
        llm.push_back(json(s.name) + ": " + object(f));
    }
    std::vector<const Snake*> dqn;
    for (auto& s : a.snakes)
        if (s->kind == Kind::DQN) dqn.push_back(s.get());
    std::vector<std::string> dqnDeaths;
    int bestMax = -1, bestGame = -1;
    for (auto* s : dqn) {
        bestMax = std::max(bestMax, s->bestScore());
        bestGame = std::max(bestGame, s->gameBest);
        for (auto& l : s->lives)
            if (l.cause != "episode_reset") dqnDeaths.push_back(l.cause);
    }
    Fields d{{"snakes", num(int64_t(dqn.size()))},
             {"best_max", dqn.empty() ? "null" : num(bestMax)},
             {"best_game", dqn.empty() ? "null" : num(bestGame)},
             {"deaths", counts(dqnDeaths)},
             {"epsilon", dqn.empty() ? "null" : json(round(dqn[0]->epsilon, 3))},
             {"replay_buffer", brain ? num(brain->size) : "null"},
             {"avg_train_loss",
              brain && brain->lossCount > 0 ? json(round(brain->lossSum / double(brain->lossCount), 4)) : "null"}};
    Fields arena{{"engine", json(engine)},
                 {"cells", "[" + num(a.width) + ", " + num(a.height) + "]"},
                 {"snakes", num(int64_t(a.snakes.size()))},
                 {"foods", num(a.cfg.foods)},
                 {"rules", "{\"self_at\": " + rule(a.cfg.selfAt) + ", \"walls_at\": " + rule(a.cfg.wallsAt) +
                               ", \"rivals_at\": " + rule(a.cfg.rivalsKillAt) + ", \"warning_turns\": " +
                               num(a.cfg.warningTurns) + ", \"starvation_turns\": " + num(a.cfg.starvationTurns) + "}"},
                 {"turns", num(a.frame)},
                 {"episodes", num(a.episode)},
                 {"budget_ms", json(round(double(a.budget) / 1e6, 3))},
                 {"fuel_per_call", num(a.fuel)},
                 {"fuel_cutoff", num(a.cutoff)},
                 {"threads", num(a.cfg.threads)},
                 {"seed", num(a.cfg.seed)},
                 {"run", object(run)}};
    std::string readme =
        "Snake Battle Royale. ranking rows = "
        "[rank, name, ranking_score, max_score, code_chars, code_factor, type]; llm.<name>: max (all games) / "
        "max_game (this game) / now score, foods, deaths by cause, death_score_phase, killed_by, ms = decide() wall "
        "time per call (avg, p99, max, over_budget = calls above arena.budget_ms, the time the fuel per call stands for on this device), fuel = units per call (avg, max); "
        "timeouts = calls cut off at arena.fuel_cutoff, twice the fuel per call (played at random), median_turns_to 10/100/200/300, "
        "last_lives rows = [score, cause, killer, turns lived].";
    std::string o = "{\n";
    o += " \"readme\": " + json(readme) + ",\n";
    o += " \"updated\": " + json(updated) + ",\n";
    o += " \"arena\": " + object(arena) + ",\n";
    o += " \"ranking\": ";
    if (ranking.empty()) o += "[]";
    else {
        o += "[\n  ";
        for (size_t k = 0; k < ranking.size(); k++) o += (k ? ",\n  " : "") + ranking[k];
        o += "\n ]";
    }
    o += ",\n \"llm\": ";
    if (llm.empty()) o += "{}";
    else {
        o += "{\n  ";
        for (size_t k = 0; k < llm.size(); k++) o += (k ? ",\n  " : "") + llm[k];
        o += "\n }";
    }
    o += ",\n \"dqn\": " + object(d) + ",\n";
    o += " \"integrity\": ";
    size_t from = events.size() > 30 ? events.size() - 30 : 0;
    if (from == events.size()) o += "[]";
    else {
        o += "[\n  ";
        for (size_t k = from; k < events.size(); k++) o += (k > from ? ",\n  " : "") + json(events[k]);
        o += "\n ]";
    }
    o += "\n}\n";
    std::string tmp = file + ".tmp";
    std::FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    std::fwrite(o.data(), 1, o.size(), f);
    if (std::fclose(f) != 0) return false;
    std::remove(file.c_str());
    return std::rename(tmp.c_str(), file.c_str()) == 0;
}

}  // namespace sbr::Telemetry
