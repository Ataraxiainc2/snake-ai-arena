#include "looks.h"

#include <algorithm>
#include <cmath>

#include "palette.h"

namespace game {

namespace {

constexpr int VIVID = 24;             // the players' four and 20 more
constexpr int MUTED_HUES = 15;        // learners' hues, every 24 degrees
constexpr double PLAYER_HUE_GAP = 35; // degrees kept clear of each player's hue by the learners
constexpr double RIVAL_HUE_GAP = 25;  // and by the AI models
// The learners' two tones: low saturation and a set CIELAB lightness, darker than every contestant (50 or more).
constexpr double MUTED[2][2] = {{0.40, 40}, {0.30, 46}};  // saturation, lightness

uint32_t hsv(double h, double s, double v) {
    double c = v * s, x = c * (1 - std::fabs(std::fmod(h / 60, 2) - 1)), m = v - c;
    double r = 0, g = 0, b = 0;
    switch (int(h / 60) % 6) {
        case 0: r = c; g = x; break;
        case 1: r = x; g = c; break;
        case 2: g = c; b = x; break;
        case 3: g = x; b = c; break;
        case 4: r = x; b = c; break;
        default: r = c; b = x; break;
    }
    auto byte = [&](double f) { return uint32_t(std::clamp(int((f + m) * 255 + 0.5), 0, 255)); };
    return byte(r) << 16 | byte(g) << 8 | byte(b);
}

// Part of the way to white.
uint32_t toward(uint32_t c, int percent) {
    auto ch = [&](int shift) {
        uint32_t v = (c >> shift) & 0xFF;
        return (v + (255 - v) * uint32_t(percent) / 100) << shift;
    };
    return ch(16) | ch(8) | ch(0);
}

double hueGap(double a, double b) {
    double d = std::fabs(a - b);
    return std::min(d, 360 - d);
}

}  // namespace

double hueOf(uint32_t rgb) {
    double r = ((rgb >> 16) & 0xFF) / 255.0, g = ((rgb >> 8) & 0xFF) / 255.0, b = (rgb & 0xFF) / 255.0;
    double mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
    if (d <= 0) return 0;
    double h = mx == r ? std::fmod((g - b) / d, 6.0) : mx == g ? (b - r) / d + 2 : (r - g) / d + 4;
    h *= 60;
    return h < 0 ? h + 360 : h;
}

std::vector<uint32_t> mutedColors(const std::vector<uint32_t>& players) {
    std::vector<uint32_t> out;
    for (int t = 0; t < 2; t++)
        for (int i = 0; i < MUTED_HUES; i++) {
            // the second tone sits between the first's hues
            double h = std::fmod((i + t * 0.5) * 360.0 / MUTED_HUES, 360);
            bool clear = true;
            for (uint32_t p : players) clear = clear && hueGap(h, hueOf(p)) >= PLAYER_HUE_GAP;
            if (!clear) continue;
            // the brightest value whose lightness stays at the tone's
            uint32_t c = 0;
            for (double v = 1.0; v > 0.05; v -= 0.01) {
                c = hsv(h, MUTED[t][0], v);
                double l[3];
                sbr::Palette::lab(c, l);
                if (l[0] <= MUTED[t][1]) break;
            }
            out.push_back(c);
        }
    return out;
}

std::vector<Look> looksFor(const std::vector<std::unique_ptr<sbr::Snake>>& snakes) {
    std::vector<uint32_t> humans, vivid;
    for (uint32_t c : sbr::Palette::HUMANS) humans.push_back(c & 0xFFFFFF);
    std::vector<Look> looks(snakes.size());
    std::vector<uint32_t> players;
    std::vector<bool> done(snakes.size(), false);
    auto give = [&](size_t i, uint32_t c, bool bright) {
        looks[i] = Look{c, toward(c, bright ? 55 : 25), bright};
        done[i] = true;
    };
    // the players: their own colour, by player number
    for (size_t i = 0; i < snakes.size() && i < humans.size(); i++)
        if (snakes[i]->kind == sbr::Kind::HUMAN) {
            give(i, humans[i], true);
            players.push_back(humans[i]);
        }
    // the vivid colours, farthest apart first, keeping clear of the players' hues while enough do
    const int wanted = VIVID - int(humans.size());
    std::vector<uint32_t> near;
    for (uint32_t c : sbr::Palette::colors(2 * wanted, {std::begin(sbr::Palette::HUMANS), std::end(sbr::Palette::HUMANS)})) {
        c &= 0xFFFFFF;
        bool clear = true;
        for (uint32_t pc : players) clear = clear && hueGap(hueOf(c), hueOf(pc)) >= RIVAL_HUE_GAP;
        (clear && int(vivid.size()) < wanted ? vivid : near).push_back(c);
    }
    for (uint32_t c : near)
        if (int(vivid.size()) < wanted) vivid.push_back(c);
    // the AI models, one vivid colour each (round again past 20: two models then share one)
    size_t next = 0;
    bool tactics = false;
    for (size_t i = 0; i < snakes.size(); i++)
        if (!done[i] && snakes[i]->kind == sbr::Kind::TACTIC) {
            give(i, vivid[next++ % vivid.size()], true);
            tactics = true;
        }
    // with no AI models the learners are the contestants: vivid while the colours last
    if (!tactics)
        for (size_t i = 0; i < snakes.size() && next < vivid.size(); i++)
            if (!done[i]) give(i, vivid[next++], true);
    const auto muted = mutedColors(players);
    size_t k = 0;
    for (size_t i = 0; i < snakes.size(); i++)
        if (!done[i]) give(i, muted[k++ % muted.size()], false);
    return looks;
}

}  // namespace game
