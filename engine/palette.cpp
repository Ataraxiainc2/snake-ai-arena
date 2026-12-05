#include "palette.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>

namespace sbr::Palette {

namespace {
constexpr uint32_t RESERVED[2] = {0xFFFFFFFFu, 0xFFFF3232u};  // food, the head flashing while a rule changes
constexpr double MIN_LIGHTNESS = 50.0;
constexpr double RESERVED_WEIGHT = 1.8;

uint32_t hsv(float h, float s, float v) {
    float c = v * s;
    float x = c * (1 - std::fabs(std::fmod(h / 60.f, 2.f) - 1));
    float m = v - c;
    float r, g, b;
    switch (int(h / 60)) {
        case 0: r = c; g = x; b = 0; break;
        case 1: r = x; g = c; b = 0; break;
        case 2: r = 0; g = c; b = x; break;
        case 3: r = 0; g = x; b = c; break;
        case 4: r = x; g = 0; b = c; break;
        default: r = c; g = 0; b = x; break;
    }
    auto byte = [&](float f) { return uint32_t(std::clamp(int((f + m) * 255 + 0.5f), 0, 255)); };
    return 0xFF000000u | (byte(r) << 16) | (byte(g) << 8) | byte(b);
}

double distance(const double* a, const double* b) {
    double dl = a[0] - b[0], da = a[1] - b[1], db = a[2] - b[2];
    return std::sqrt(dl * dl + da * da + db * db);
}

const std::vector<uint32_t>& candidates() {
    static const std::vector<uint32_t> out = [] {
        std::vector<uint32_t> v;
        for (int h = 0; h < 360; h += 5)
            for (float s : {1.f, 0.75f, 0.5f})
                for (float val : {1.f, 0.8f}) {
                    uint32_t c = hsv(float(h), s, val);
                    double l[3];
                    lab(c, l);
                    if (l[0] >= MIN_LIGHTNESS) v.push_back(c);
                }
        return v;
    }();
    return out;
}
}  // namespace

void lab(uint32_t argb, double out[3]) {
    auto linear = [](uint32_t c) {
        double v = c / 255.0;
        return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    double r = linear((argb >> 16) & 0xFF), g = linear((argb >> 8) & 0xFF), b = linear(argb & 0xFF);
    double x = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047;
    double y = 0.2126 * r + 0.7152 * g + 0.0722 * b;
    double z = (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883;
    auto f = [](double t) { return t > 0.008856 ? std::cbrt(t) : 7.787 * t + 16.0 / 116; };
    out[0] = 116 * f(y) - 16;
    out[1] = 500 * (f(x) - f(y));
    out[2] = 200 * (f(y) - f(z));
}

std::vector<uint32_t> colors(int n, const std::vector<uint32_t>& taken) {
    const auto& pool = candidates();
    std::vector<std::array<double, 3>> labs(pool.size());
    for (size_t i = 0; i < pool.size(); i++) lab(pool[i], labs[i].data());
    std::vector<double> nearest(pool.size(), DBL_MAX);
    auto take = [&](const double* c, double weight) {
        for (size_t i = 0; i < pool.size(); i++) nearest[i] = std::min(nearest[i], distance(labs[i].data(), c) / weight);
    };
    std::vector<uint32_t> first(std::begin(RESERVED), std::end(RESERVED));
    first.insert(first.end(), taken.begin(), taken.end());
    for (uint32_t c : first) {
        double l[3];
        lab(c, l);
        take(l, RESERVED_WEIGHT);
    }
    std::vector<uint32_t> out;
    for (int k = 0; k < n; k++) {
        size_t best = 0;
        for (size_t i = 0; i < pool.size(); i++)
            if (nearest[i] > nearest[best]) best = i;
        take(labs[best].data(), 1.0);
        out.push_back(pool[best]);
    }
    return out;
}

std::vector<uint32_t> forSnakes(const std::vector<std::unique_ptr<Snake>>& snakes) {
    int others = 0;
    for (auto& s : snakes) others += s->kind != Kind::HUMAN;
    auto c = colors(others, std::vector<uint32_t>(std::begin(HUMANS), std::end(HUMANS)));
    std::vector<uint32_t> out;
    int k = 0;
    for (auto& s : snakes) out.push_back(s->kind == Kind::HUMAN ? HUMANS[s->id % 4] : c[size_t(k++)]);
    return out;
}

}  // namespace sbr::Palette
