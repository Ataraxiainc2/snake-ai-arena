// The looks of a crowded board (1 player, 19 AI models, the rest learners; 50 to 2,000 snakes): one colour per snake;
// the contestants' colours all different, apart in CIELAB and never white food or alert red; the learners' muted,
// darker than every contestant, and never in the player's hue family.
#include <cmath>
#include <cstdio>
#include <set>

#include "looks.h"
#include "palette.h"

namespace {

double deltaE(uint32_t x, uint32_t y) {
    double a[3], b[3];
    sbr::Palette::lab(x, a);
    sbr::Palette::lab(y, b);
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

double lightness(uint32_t c) {
    double l[3];
    sbr::Palette::lab(c, l);
    return l[0];
}

}  // namespace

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
        std::set<uint32_t> vivid;
        double closest = 1e9, darkestVivid = 1e9, lightestMuted = 0, playerGap = 360, rivalGap = 360;
        bool reserved = true;
        auto gap = [&](uint32_t c) {
            double d = std::fabs(hueOf(c) - hueOf(looks[0].body));
            return std::min(d, 360 - d);
        };
        for (size_t i = 0; i < looks.size(); i++) {
            const Look& l = looks[i];
            if (i <= 19) {
                for (uint32_t c : vivid) closest = std::min(closest, deltaE(c, l.body));
                vivid.insert(l.body);
                darkestVivid = std::min(darkestVivid, lightness(l.body));
                reserved = reserved && l.vivid && l.body != 0xFFFFFF && l.body != 0xFF3232;
                if (i > 0) rivalGap = std::min(rivalGap, gap(l.body));
            } else {
                lightestMuted = std::max(lightestMuted, lightness(l.body));
                playerGap = std::min(playerGap, gap(l.body));
                reserved = reserved && !l.vivid;
            }
        }
        bool ok = vivid.size() == 20 && closest >= 15 && lightestMuted < darkestVivid && playerGap >= 30 && rivalGap >= 20 &&
                  reserved;
        std::printf("%5d snakes: %zu contestant colours (closest %.1f dE), learners' lightness <= %.1f < %.1f, "
                    "learners %.0f and AI models %.0f deg from the player's hue %s\n",
                    n, vivid.size(), closest, lightestMuted, darkestVivid, playerGap, rivalGap, ok ? "ok" : "FAILED");
        failures += !ok;
    }
    std::printf("%zu learner tones with one player\n", mutedColors({sbr::Palette::HUMANS[0] & 0xFFFFFF}).size());
    return failures ? 1 : 0;
}
