// C++ translation of the published Kotlin tactic kotlin/tactics/Google-Gemini_3.1_Pro_Preview.kt, move for move.
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        if (p.validMoves.size() == 1) return p.validMoves[0];
        w = p.width;
        h = p.height;
        t = p.toroidal;
        const Scratch& o = p.marks;
        g = p.newMark();
        const View<int>& b = p.myBody;
        hd = b[0];
        int v = p.myScore;
        int tl = b[b.size() - 1];
        bs = p.newMark();
        ln = 0;
        int g0 = p.previousReward == 15.0f ? 1 : 0;
        if (v > 98 || p.selfCollision || p.selfCollisionWarning) {
            ln = b.size();
            for (int i = 0; i < b.size(); i++) {
                o[b[i]] = bs + 1 + i;
                p.newMark();
            }
        }
        if (p.newMark() < bs) return decide(p);
        bool el = v > 298 || p.enemyCollision;
        if (el) {
            for (const Enemy& e : p.enemies) {
                const View<int>& eb = e.body;
                if (eb.empty()) continue;
                for (int c : eb) {
                    o[c] = g;
                }
                for (int d = 0; d < 4; d++) {
                    int nb = nx(eb[0], d);
                    if (nb >= 0 && nb != hd) o[nb] = g;
                }
            }
        }
        o[hd] = g;
        int tw = p.turnsWithoutFood;
        bool hu = tw > 700;
        bool sv = tw > 1350;
        int tg = tl;
        int bk = 999999;
        for (int i = 0; i < p.foods.size(); i++) {
            int f = p.foods[i];
            int d = ds(hd, f);
            int e = p.foodRivalDistance(i);
            int k = d + (el && e < 8 ? 80000 : (e < d ? 8 + 2 * (d - e) : (e == d ? 2 : 0)));
            if (k < bk) {
                bk = k;
                tg = f;
            }
        }
        bool wl = v >= 200 && v <= 299;
        int cp = wl ? ln * 2 + 180 : ln * 3 / 2 + (el ? 150 : 120);
        int be = p.validMoves[0];
        int k0 = -1, k1 = 0, k2 = -999999, k3 = -999999, k4 = -999999, k5 = 2;
        for (int m : p.validMoves) {
            if (k0 >= 0 && p.nanosLeft() <= 0) break;
            int c = nx(hd, m);
            if (c < 0) continue;
            bool f = p.foods.contains(c);
            gr = g0 + (f ? 1 : 0);
            int r = rm(p, b, c, sv ? 2 : cp, p.newMark());
            int x = c % w;
            int y = c / w;
            int wx = min(x, w - 1 - x);
            int wy = min(y, h - 1 - y);
            int bw = min(wx, wy) * 4 + min(wx + wy, 30);
            int a0 = hu ? (sv ? (r > 0 ? 1 : 0) : (r >= (wl ? ln : ln / 2) ? 1 : 0)) : r;
            int a1 = (hu || !f) ? 0 : 1;
            int a2 = -ds(c, tg) * 3 + (wl ? min(bw, 12) : 0);
            int a3 = wl ? bw : (hu ? 0 : -ds(c, tl));
            int a4 = wl ? (hu ? 0 : -ds(c, tl)) : 0;
            int a5 = m == p.myDirection ? 0 : 1;
            if (a0 > k0 ||
                (a0 == k0 &&
                 (a1 > k1 ||
                  (a1 == k1 && (a2 > k2 || (a2 == k2 && (a3 > k3 || (a3 == k3 && (a4 > k4 || (a4 == k4 && a5 < k5)))))))))) {
                be = m;
                k0 = a0;
                k1 = a1;
                k2 = a2;
                k3 = a3;
                k4 = a4;
                k5 = a5;
            }
        }
        return be;
    }

private:
    int g = 0, w = 0, h = 0, hd = 0, bs = 0, ln = 0, gr = 0;
    bool t = true;

    int nx(int c, int d) const {
        int x = c % w + Move::DX[d];
        int y = c / w + Move::DY[d];
        if (t) return (y + h) % h * w + (x + w) % w;
        return (x >= 0 && x < w && y >= 0 && y < h) ? y * w + x : -1;
    }

    int ds(int a, int c) const {
        if (a < 0 || c < 0) return 99999;
        int i = abs(a % w - c % w);
        int j = abs(a / w - c / w);
        return t ? min(i, w - i) + min(j, h - j) : i + j;
    }

    bool ok(const Perception& p, int c, int d) const {
        if (c < 0) return false;
        int m = p.marks[c];
        return m != g && (m <= bs || m > bs + ln || d >= ln + bs + 1 - m + gr);
    }

    int rm(const Perception& p, const View<int>& b, int c, int cp, int s) const {
        const Scratch& o = p.marks;
        const Scratch& q = p.queue;
        for (int i = 0; i < ln; i++) {
            if (o[b[i]] != g) o[b[i]] = bs + 1 + i;
        }
        o[hd] = g;
        if (!ok(p, c, 1)) return 0;
        o[c] = s;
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
                if (x >= 0 && o[x] != s && ok(p, x, d + 1)) {
                    o[x] = s;
                    q[n++] = x;
                    if (n >= cp) return cp;
                }
            }
        }
        return n;
    }
};
