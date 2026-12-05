#include "looks.h"

#include "palette.h"

namespace game {

namespace {

constexpr int COLORS = 24;

// The patterns in the order they are handed out, the plainest to tell apart first: two colours alternating (each
// pair once, 276), the same two in a 2:1 rhythm (552), each pair again the other way round (276: a b a b and b a b a
// differ only at the head), then three different colours (12,144). Each round shifts the second colour one more step
// around the palette, so the first snakes of a round use every colour once as their main one.
Look pattern(int k) {
    const int n = COLORS;
    const auto& p = lookColors();
    Look l;
    const int half = n / 2;
    const int pairs = n * (half - 1) + half;  // unordered pairs: steps 1..n/2-1 from every colour, then n/2 once
    auto pair = [&](int i, int& a, int& b) {
        int d = 1 + i / n;
        a = d < half ? i % n : i - n * (half - 1);
        b = (a + d) % n;
    };
    int a, b;
    if (k < pairs) {  // a b a b ...
        pair(k, a, b);
        l.c[0] = p[size_t(a)];
        l.c[1] = p[size_t(b)];
        l.period = 2;
        return l;
    }
    k -= pairs;
    const int ordered = n * (n - 1);
    if (k < ordered) {  // a a b a a b ...
        int d = 1 + k / n;
        a = k % n;
        l.c[0] = l.c[1] = p[size_t(a)];
        l.c[2] = p[size_t((a + d) % n)];
        l.period = 3;
        return l;
    }
    k -= ordered;
    if (k < pairs) {  // b a b a ...
        pair(k, a, b);
        l.c[0] = p[size_t(b)];
        l.c[1] = p[size_t(a)];
        l.period = 2;
        return l;
    }
    k -= pairs;
    // a b c a b c ...: every ordered triple of three different colours, then round again
    k %= n * (n - 1) * (n - 2);
    a = k % n;
    int rest = k / n;
    b = (a + 1 + rest % (n - 1)) % n;
    int skip = rest / (n - 1);  // 0..n-3: which of the colours other than a and b comes third
    int c = 0;
    for (int x = 0, seen = 0; x < n; x++) {
        int cand = (b + 1 + x) % n;
        if (cand == a || cand == b) continue;
        if (seen++ == skip) {
            c = cand;
            break;
        }
    }
    l.c[0] = p[size_t(a)];
    l.c[1] = p[size_t(b)];
    l.c[2] = p[size_t(c)];
    l.period = 3;
    return l;
}

}  // namespace

const std::vector<uint32_t>& lookColors() {
    static const std::vector<uint32_t> colors = [] {
        std::vector<uint32_t> taken(std::begin(sbr::Palette::HUMANS), std::end(sbr::Palette::HUMANS));
        std::vector<uint32_t> out;
        for (uint32_t c : taken) out.push_back(c & 0xFFFFFF);
        for (uint32_t c : sbr::Palette::colors(COLORS - int(taken.size()), taken)) out.push_back(c & 0xFFFFFF);
        return out;
    }();
    return colors;
}

std::vector<Look> looksFor(const std::vector<std::unique_ptr<sbr::Snake>>& snakes) {
    const auto& p = lookColors();
    std::vector<Look> looks(snakes.size());
    std::vector<bool> used(p.size(), false);
    std::vector<bool> done(snakes.size(), false);
    // the players: their own colour, by player number
    for (size_t i = 0; i < snakes.size(); i++)
        if (snakes[i]->kind == sbr::Kind::HUMAN && i < 4) {
            looks[i].c[0] = p[i];
            used[i] = true;
            done[i] = true;
        }
    // then the AI models, then anyone else, one colour each while colours last
    size_t next = 0;
    auto solid = [&](size_t i) {
        while (next < p.size() && used[next]) next++;
        if (next >= p.size()) return false;
        looks[i].c[0] = p[next];
        used[next] = true;
        done[i] = true;
        return true;
    };
    for (size_t i = 0; i < snakes.size(); i++)
        if (!done[i] && snakes[i]->kind == sbr::Kind::TACTIC && !solid(i)) break;
    bool tactics = false;
    for (auto& s : snakes) tactics = tactics || s->kind == sbr::Kind::TACTIC;
    // with no AI models the learning snakes take the colours left; otherwise they wear patterns, so a model's colour
    // is its own
    if (!tactics)
        for (size_t i = 0; i < snakes.size(); i++)
            if (!done[i] && !solid(i)) break;
    int k = 0;
    for (size_t i = 0; i < snakes.size(); i++)
        if (!done[i]) looks[i] = pattern(k++);
    return looks;
}

}  // namespace game
