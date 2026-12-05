#include "standings.h"

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <map>

namespace sbr::Standings {

namespace {
std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
std::string fmt(const char* f, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, f);
    std::vsnprintf(buf, sizeof buf, f, ap);
    va_end(ap);
    return buf;
}
constexpr int KILLER = 14;
}  // namespace

std::string shortName(const std::string& name) {
    size_t dash = name.find('-');
    if (dash != std::string::npos && dash > 0 && name.substr(0, dash).find('_') == std::string::npos &&
        dash + 1 < name.size() && std::isalpha(static_cast<unsigned char>(name[dash + 1])))
        return name.substr(dash + 1);
    return name;
}

std::vector<Row> of(const Arena& a, const std::function<std::string(const Snake&)>& name) {
    std::vector<Row> rows;
    int i = 0;
    for (Snake* s : a.episodeStandings()) {
        std::vector<const Life*> ended;
        for (auto& l : s->lives)
            if (l.cause != "episode_reset") ended.push_back(&l);
        auto dead = [&](const char* cause) {
            int n = 0;
            for (auto* l : ended) n += l->cause == cause;
            return n;
        };
        std::vector<int64_t> to300;
        for (auto* l : ended)
            for (auto& m : l->turnsToScore)
                if (m.first == Rules::ENEMY_COLLISION) to300.push_back(m.second);
        for (auto& m : s->milestones)
            if (m.first == Rules::ENEMY_COLLISION) to300.push_back(m.second);
        std::sort(to300.begin(), to300.end());
        int sum = 0, at300 = 0;
        std::map<std::string, int> killers;
        std::vector<std::string> order;
        for (auto* l : ended) {
            sum += l->score;
            at300 += l->score >= Rules::ENEMY_COLLISION;
            if (!l->killer.empty()) {
                if (!killers.count(l->killer)) order.push_back(l->killer);
                killers[l->killer]++;
            }
        }
        std::string killer;
        int most = 0;
        for (auto& k : order)
            if (killers[k] > most) { most = killers[k]; killer = shortName(k); }
        Row r;
        r.place = ++i;
        r.snake = s->id;
        r.name = name ? name(*s) : shortName(s->name);
        r.now = s->score;
        r.episode = s->episodeBest;
        r.best = s->bestScore();
        r.ranking = s->rankingScore();
        r.deaths = int(ended.size());
        r.fell = a.fell(*s);
        r.self = dead("self");
        r.wall = dead("wall");
        r.rival = dead("enemy");
        r.hunger = dead("starvation");
        r.average = ended.empty() ? 0 : sum / int(ended.size());
        r.foods = s->foodsEaten;
        r.ms = (s->kind == Kind::TACTIC && s->decCount > 0) ? s->decSumMs / double(s->decCount) : -1;
        r.game = s->gameBest;
        r.reached300 = ended.empty() ? 0 : at300 * 100 / int(ended.size());
        r.to300 = to300.empty() ? -1 : to300[to300.size() / 2];
        r.killer = killer;
        rows.push_back(r);
    }
    return rows;
}

std::string header(const Labels& l) {
    return fmt("%3s %-*s %4s %4s %4s %6s %3s", "#", NAME, "", l.now.c_str(), l.episode.c_str(), l.best.c_str(),
               l.ranking.c_str(), "\xe2\x80\xa0");
}

std::string line(const Row& r) {
    std::string deaths = std::to_string(r.deaths) + (r.fell ? "*" : "");
    return fmt("%3d %-*s %4d %4d %4d %6.1f %3s", r.place, NAME, r.name.substr(0, NAME).c_str(), r.now, r.episode,
               r.best, r.ranking, deaths.c_str());
}

std::string detailHeader(const Labels& l) {
    return header(l) + fmt(" %6s %6s %6s %6s %6s %6s %6s %5s %6s %6s %-*s", l.self.c_str(), l.wall.c_str(),
                           l.rival.c_str(), l.hunger.c_str(), l.average.c_str(), l.foods.c_str(), "ms",
                           l.game.c_str(), l.reached300.c_str(), l.to300.c_str(), KILLER, l.killer.c_str());
}

std::string detail(const Row& r) {
    std::string ms = r.ms < 0 ? "-" : fmt("%.3f", r.ms);
    std::string t300 = r.to300 < 0 ? "-" : std::to_string(r.to300);
    std::string killer = r.killer.empty() ? "-" : r.killer.substr(0, KILLER);
    return line(r) + fmt(" %6d %6d %6d %6d %6d %6lld %6s %5d %6d %6s %-*s", r.self, r.wall, r.rival, r.hunger,
                         r.average, (long long)r.foods, ms.c_str(), r.game, r.reached300, t300.c_str(), KILLER,
                         killer.c_str());
}

}  // namespace sbr::Standings
