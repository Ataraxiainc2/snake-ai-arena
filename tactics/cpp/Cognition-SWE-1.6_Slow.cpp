// C++ translation of the published Kotlin tactic kotlin/tactics/Cognition-SWE-1.6_Slow.kt, move for move.
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        w = p.width;
        h = p.height;
        t = p.toroidal;
        const Scratch& mk = p.marks;
        int g = p.newMark();
        const View<int>& b = p.myBody;
        hd = b[0];
        int v = p.myScore;
        int tl = b[b.size() - 1];
        bs = p.newMark();
        ln = 0;
        int g0 = p.previousReward == 15.0f ? 1 : 0;
        if (v > 98) {
            ln = b.size();
            for (int i = 0; i < b.size(); i++) {
                mk[b[i]] = bs + 1 + i;
                p.newMark();
            }
        }
        if (v > 298) {
            for (const Enemy& e : p.enemies) {
                for (int c : e.body) {
                    mk[c] = g;
                }
                for (int d = 0; d < 4; d++) {
                    mk[nx(e.body[0], d)] = g;
                }
            }
        }
        mk[hd] = g;
        int tg = tl;
        int bk = INT_MAX_VALUE;
        for (int i = 0; i < p.foods.size(); i++) {
            int f = p.foods[i];
            int d = ds(hd, f);
            int e = p.foodRivalDistance(i);
            int k = d + (e < d ? 8 + 2 * (d - e) : 0) + (e == d ? 2 : 0);
            if (k < bk) {
                bk = k;
                tg = f;
            }
        }
        int cap = b.size() * 3 / 2 + 120;
        bool hungry = p.turnsWithoutFood > 700;
        bool starving = p.turnsWithoutFood >= 1350;
        int md = p.myDirection;
        int best = p.validMoves[0];
        int k0 = -1, k1 = 0, k2 = 0, k3 = 0, k4 = 2;
        bool foundAny = false;
        for (int m : p.validMoves) {
            if (k0 >= 0 && p.nanosLeft() <= 0) break;
            int c = nx(hd, m);
            bool f = p.foods.contains(c);
            gr = g0 + (f ? 1 : 0);
            int r = room(p, b, c, cap, p.newMark(), g);
            if (r > 0) foundAny = true;
            int minSpace = starving ? 1 : b.size();
            int a0 = hungry ? (r >= minSpace ? 1 : 0) : r;
            int a1 = (hungry || !f) ? 0 : 1;
            int a2 = -ds(c, tg);
            int a3 = hungry ? 0 : -ds(c, tl);
            int a4 = m == md ? 0 : 1;
            if (a0 > k0 || (a0 == k0 && (a1 > k1 || (a1 == k1 && (a2 > k2 || (a2 == k2 && (a3 > k3 || (a3 == k3 && a4 < k4)))))))) {
                best = m;
                k0 = a0;
                k1 = a1;
                k2 = a2;
                k3 = a3;
                k4 = a4;
            }
        }
        if (!foundAny) {
            for (int m : p.validMoves) {
                int c = nx(hd, m);
                if (mk[c] != g) return m;
            }
        }
        return best;
    }

private:
    int w = 0, h = 0, hd = 0, bs = 0, ln = 0, gr = 0;
    bool t = true;

    int nx(int c, int d) const {
        int x = c % w + Move::DX[d];
        int y = c / w + Move::DY[d];
        if (t) return (y + h) % h * w + (x + w) % w;
        return (x >= 0 && x < w && y >= 0 && y < h) ? y * w + x : hd;
    }

    int ds(int a, int c) const {
        int i = abs(a % w - c % w);
        int j = abs(a / w - c / w);
        return t ? min(i, w - i) + min(j, h - j) : i + j;
    }

    bool ok(int c, int d, const Scratch& mk, int g) const {
        int m = mk[c];
        return m != g && (m <= bs || m > bs + ln || d >= ln + bs + 1 - m + gr);
    }

    int room(const Perception& p, const View<int>& b, int c, int cap, int sg, int g) const {
        const Scratch& mk = p.marks;
        const Scratch& q = p.queue;
        for (int i = 0; i < ln; i++) {
            if (mk[b[i]] != g) mk[b[i]] = bs + 1 + i;
        }
        mk[hd] = g;
        if (!ok(c, 1, mk, g)) return 0;
        mk[c] = sg;
        q[0] = c;
        int n = 1, k = 0, d = 1, e = 1;
        while (k < n) {
            if (k == e) {
                d++;
                e = n;
            }
            int a = q[k++];
            for (int m = 0; m < 4; m++) {
                int x = nx(a, m);
                if (mk[x] != sg && ok(x, d + 1, mk, g)) {
                    mk[x] = sg;
                    q[n++] = x;
                    if (n > cap) return cap;
                }
            }
        }
        return n;
    }
};
