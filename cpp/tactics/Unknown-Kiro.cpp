// C++ translation of the published Kotlin tactic kotlin/tactics/Unknown-Kiro.kt, move for move.
// The Kotlin file's local functions are members here, and the locals they read are fields.
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        w = p.width;
        h = p.height;
        t = p.toroidal;
        const Scratch& mk = p.marks;
        g = p.newMark();
        const View<int>& b = p.myBody;
        hd = b[0];
        int v = p.myScore;
        int tl = b[b.size() - 1];
        int g0 = p.previousReward == 15.0f ? 1 : 0;
        // Fast path: below 100 nothing kills and the body is tiny, so go straight to the nearest food.
        if (v < 100) {
            int tg = tl;
            int bd = INT_MAX_VALUE;
            for (int f : p.foods) {
                int d = ds(hd, f);
                if (d < bd) {
                    bd = d;
                    tg = f;
                }
            }
            int md = p.myDirection;
            int best = p.validMoves[0];
            int bk = INT_MAX_VALUE;
            int bm = 2;
            for (int m : p.validMoves) {
                int c = nx(hd, m);
                int d = ds(c, tg);
                int mo = m == md ? 0 : 1;
                if (d < bk || (d == bk && mo < bm)) {
                    best = m;
                    bk = d;
                    bm = mo;
                }
            }
            return best;
        }
        // From 100 on: a flood fill bounded by the budget, and food chosen against the rivals.
        bs = p.newMark();
        ln = 0;
        gr = 0;
        if (p.selfCollision || p.selfCollisionWarning) {
            ln = b.size();
            for (int i = 0; i < b.size(); i++) {
                mk[b[i]] = bs + 1 + i;
                p.newMark();
            }
        }
        if (p.newMark() < bs) return decide(p);
        bool el = v > 298 || p.enemyCollision;
        if (el) {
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
        int tw = p.turnsWithoutFood;
        bool hu = tw > 800;
        bool sv = tw > p.starvationTurns - 150;
        int tg = tl;
        int bk = INT_MAX_VALUE;
        for (int i = 0; i < p.foods.size(); i++) {
            int f = p.foods[i];
            int d = ds(hd, f);
            int e = p.foodRivalDistance(i);
            int k = hu ? d : d + (el && e < 8 ? 800000 : (e < d ? 8 + 2 * (d - e) : (e == d ? 2 : 0)));
            if (k < bk) {
                bk = k;
                tg = f;
            }
        }
        int cap = b.size() * 3 / 2 + 120;
        int md = p.myDirection;
        int best = p.validMoves[0];
        int k0 = -1, k1 = 0, k2 = 0, k3 = 0, k4 = 2;
        for (int m : p.validMoves) {
            if (k0 >= 0 && p.nanosLeft() <= 0) break;
            int c = nx(hd, m);
            bool f = p.foods.contains(c);
            gr = g0 + (f ? 1 : 0);
            int r = room(p, b, c, cap, p.newMark());
            int a0 = hu ? (sv ? (r > 0 ? 1 : 0) : (2 * r >= ln ? 1 : 0)) : r;
            int a1 = (hu || !f) ? 0 : 1;
            int a2 = -ds(c, tg);
            int a3 = hu ? 0 : -ds(c, tl);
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
        return best;
    }

private:
    int w = 0, h = 0, g = 0, hd = 0, bs = 0, ln = 0, gr = 0;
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

    bool ok(const Perception& p, int c, int d) const {
        int m = p.marks[c];
        return m != g && (m <= bs || m > bs + ln || d >= ln + bs + 1 - m + gr);
    }

    int room(const Perception& p, const View<int>& b, int c, int cap, int sg) const {
        const Scratch& mk = p.marks;
        const Scratch& q = p.queue;
        for (int i = 0; i < ln; i++) {
            if (mk[b[i]] != g) mk[b[i]] = bs + 1 + i;
        }
        mk[hd] = g;
        if (!ok(p, c, 1)) return 0;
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
                int z = nx(a, m);
                if (mk[z] != sg && ok(p, z, d + 1)) {
                    mk[z] = sg;
                    q[n++] = z;
                    if (n > cap) return cap;
                }
            }
        }
        return n;
    }
};
