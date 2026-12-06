// C++ translation of the published Kotlin tactic kotlin/tactics/Microsoft-MAI-Code-1.1-Flash.kt, move for move.
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        w = p.width;
        h = p.height;
        t = p.toroidal;
        const View<int>& b = p.myBody;
        int hd = b[0];
        int tl = b[b.size() - 1];
        const Scratch& ms = p.marks;
        bool self = p.myScore >= 99 || p.selfCollision || p.selfCollisionWarning;
        int g = self ? p.newMark() : 0;
        if (g > 0) {
            for (int i = 0; i < b.size(); i++) {
                p.newMark();
            }
            for (int i = 0; i < b.size(); i++) {
                ms[b[i]] = g + i + 1;
            }
        }
        bool danger = p.myScore >= 299 || p.enemyCollision;
        int block = p.newMark();
        if (danger) {
            for (const Enemy& e : p.enemies) {
                for (int c : e.body) {
                    ms[c] = block;
                }
                int a = e.body[0];
                for (int d = 0; d < 4; d++) {
                    int c = nx(a, d);
                    if (c >= 0) ms[c] = block;
                }
            }
        }
        int target = p.foods.empty() ? tl : p.foods[0];
        int bestCost = INT_MAX_VALUE;
        bool urgent = p.turnsWithoutFood >= p.starvationTurns - 150;
        for (int i = 0; i < p.foods.size(); i++) {
            int f = p.foods[i];
            int d = ds(hd, f);
            int rival = p.foodRivalDistance(i);
            int cost = d + (urgent ? 0 : (rival < d ? 8 + 2 * (d - rival) : (rival == d ? 2 : 0)));
            if (cost < bestCost) {
                bestCost = cost;
                target = f;
            }
        }
        const View<int>& moves = p.validMoves;
        int best = moves[0];
        i64 bestVal = LONG_MIN_VALUE;
        int cap = min(min(w * h, b.size() * 2 + 200),
                      p.nanosLeft() < 300000LL ? 48 : (p.nanosLeft() < 1000000LL ? 160 : w * h));
        int grow = p.previousReward > 10.0f ? 1 : 0;
        int want = min(b.size() * 2, cap);
        for (int m : moves) {
            if (bestVal != LONG_MIN_VALUE && p.nanosLeft() <= 0) break;
            int c = nx(hd, m);
            if (c < 0 || ms[c] == block) continue;
            bool f = food(p, c);
            int r = room(p, c, cap, g, block, grow + (f ? 1 : 0));
            if (r < 0) continue;
            bool enough = r >= (urgent ? 1 : want);
            i64 v = i64(min(r, want)) * 1000000000000LL + (enough ? 100000000000LL : 0LL) + (f ? 100000000LL : 0LL) -
                    i64(ds(c, target)) * 1000LL - ds(c, tl) * 2 + (m == p.myDirection ? 1 : 0);
            if (v > bestVal) {
                bestVal = v;
                best = m;
            }
        }
        return best;
    }

private:
    int w = 1, h = 1;
    bool t = false;

    int nx(int c, int d) const {
        int x = c % w + Move::DX[d];
        int y = c / w + Move::DY[d];
        if (t) return (y + h) % h * w + (x + w) % w;
        return (x >= 0 && x < w && y >= 0 && y < h) ? y * w + x : -1;
    }

    int ds(int a, int b) const {
        int x = abs(a % w - b % w);
        int y = abs(a / w - b / w);
        return t ? min(x, w - x) + min(y, h - y) : x + y;
    }

    bool food(const Perception& p, int c) const {
        for (int f : p.foods) {
            if (f == c) return true;
        }
        return false;
    }

    bool open(int v, int d, int g, int n, int r) const {
        if (g == 0 || v <= g || v > g + n) return true;
        return d >= n - (v - g - 1) + r;
    }

    int room(const Perception& p, int s, int cap, int g, int block, int r) const {
        const Scratch& mk = p.marks;
        const View<int>& b = p.myBody;
        if (g > 0) {
            for (int i = 0; i < b.size(); i++) {
                if (mk[b[i]] != block) mk[b[i]] = g + i + 1;
            }
        }
        if (s < 0 || mk[s] == block || !open(mk[s], 1, g, b.size(), r)) return -1;
        int z = p.newMark();
        const Scratch& q = p.queue;
        mk[s] = z;
        q[0] = s;
        int n = 1, i = 0, d = 1, end = 1;
        while (i < n && n <= cap) {
            if ((i & 15) == 0 && p.nanosLeft() <= 0) break;
            int c = q[i++];
            for (int k = 0; k < 4; k++) {
                int a = nx(c, k);
                if (a >= 0 && mk[a] != z && mk[a] != block && open(mk[a], d + 1, g, b.size(), r)) {
                    mk[a] = z;
                    q[n++] = a;
                    if (n > cap) break;
                }
            }
            if (i == end) {
                d++;
                end = n;
            }
        }
        return n;
    }
};
