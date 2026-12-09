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

// s in exactly `width` characters, cut or padded with spaces (left- or right-aligned): printf's widths count bytes,
// and a name or label with an accent (UTF-8) would shift every column after it. Labels (cut false) are never cut.
std::string fit(const std::string& s, int width, bool left = true, bool cut = true) {
    std::string out;
    int chars = 0;
    for (size_t i = 0; i < s.size() && (chars < width || !cut);) {
        size_t n = 1;
        while (i + n < s.size() && (static_cast<unsigned char>(s[i + n]) & 0xC0) == 0x80) n++;
        out.append(s, i, n);
        i += n;
        chars++;
    }
    std::string pad(size_t(std::max(0, width - chars)), ' ');
    return left ? out + pad : pad + out;
}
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
    return fmt("%3s %s %s %s %s %s %s", "#", fit("", NAME).c_str(), fit(l.now, 4, false, false).c_str(),
               fit(l.episode, 4, false, false).c_str(), fit(l.best, 4, false, false).c_str(),
               fit(l.ranking, 6, false, false).c_str(), fit("\xe2\x80\xa0", 3, false).c_str());
}

std::string line(const Row& r) {
    std::string deaths = std::to_string(r.deaths) + (r.fell ? "*" : "");
    return fmt("%3d %s %4d %4d %4d %6.1f %3s", r.place, fit(r.name, NAME).c_str(), r.now, r.episode, r.best, r.ranking,
               deaths.c_str());
}

std::string detailHeader(const Labels& l) {
    std::string cells;
    for (const std::string* label : {&l.self, &l.wall, &l.rival, &l.hunger, &l.average, &l.foods})
        cells += " " + fit(*label, 6, false, false);
    cells += " " + fit("ms", 6, false) + " " + fit(l.game, 5, false, false) + " " +
             fit(l.reached300, 6, false, false) + " " + fit(l.to300, 6, false, false) + " " +
             fit(l.killer, KILLER, true, false);
    return header(l) + cells;
}

std::string detail(const Row& r) {
    std::string ms = r.ms < 0 ? "-" : fmt("%.3f", r.ms);
    std::string t300 = r.to300 < 0 ? "-" : std::to_string(r.to300);
    std::string killer = fit(r.killer.empty() ? "-" : r.killer, KILLER);
    return line(r) + fmt(" %6d %6d %6d %6d %6d %6lld %6s %5d %6d %6s %s", r.self, r.wall, r.rival, r.hunger, r.average,
                         (long long)r.foods, ms.c_str(), r.game, r.reached300, t300.c_str(), killer.c_str());
}

}  // namespace sbr::Standings
