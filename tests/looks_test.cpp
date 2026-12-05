// The looks of a crowded board: every snake's look is its own (1 player, 19 AI models and the rest learners), up to
// 2,000 snakes; the 24 colours stay apart (no two closer than a set distance in CIELAB) and never white food or alert red.
#include <cmath>
#include <cstdio>
#include <set>
#include <tuple>

#include "looks.h"
#include "palette.h"

int main() {
    using namespace game;
    int failures = 0;
    for (int n : {50, 400, 600, 2000}) {
        std::vector<std::unique_ptr<sbr::Snake>> snakes;
        for (int i = 0; i < n; i++) {
            sbr::Kind kind = i == 0 ? sbr::Kind::HUMAN : i <= 19 ? sbr::Kind::TACTIC : sbr::Kind::DQN;
            snakes.push_back(std::make_unique<sbr::Snake>(i, "s" + std::to_string(i), kind, nullptr));
        }
        auto looks = looksFor(snakes);
        std::set<std::tuple<int, uint32_t, uint32_t, uint32_t>> seen;
        int solid = 0;
        for (auto& l : looks) {
            seen.insert({l.period, l.c[0], l.period > 1 ? l.c[1] : 0, l.period > 2 ? l.c[2] : 0});
            if (l.period == 1) solid++;
        }
        bool ok = int(seen.size()) == n && solid == 20;
        std::printf("%5d snakes: %zu different looks, %d of one colour %s\n", n, seen.size(), solid, ok ? "ok" : "FAILED");
        failures += !ok;
    }
    const auto& p = lookColors();
    double closest = 1e9;
    for (size_t i = 0; i < p.size(); i++)
        for (size_t j = i + 1; j < p.size(); j++) {
            double a[3], b[3];
            sbr::Palette::lab(p[i], a);
            sbr::Palette::lab(p[j], b);
            closest = std::min(closest, std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])));
        }
    bool reserved = true;
    for (uint32_t c : p) reserved = reserved && c != 0xFFFFFF && c != 0xFF3232;
    std::printf("%zu colours, the closest two %.1f apart in CIELAB, white and alert red %s\n", p.size(), closest,
                reserved ? "kept out" : "USED");
    failures += !reserved || closest < 15;
    return failures ? 1 : 0;
}
