#include "snake_api.h"
using namespace sapi;
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        w = p.width;
        h = p.height;
        t = p.toroidal && !p.wallCollision;
        const Scratch& m = p.marks;
        int g = p.newMark();
        const View<int>& b = p.myBody;
        int hd = b[0];
        int tl = b[b.size() - 1];
        bs = p.newMark();
        ln = 0;
        int g0 = p.previousReward == 15.0f ? 1 : 0;
        if (p.selfCollision || p.selfCollisionWarning) {
            ln = b.size();
            for (int i = 0; i < ln; i++) {
                p.newMark();
            }
            for (int i = ln - 1; i >= 0; i--) {
                m[b[i]] = bs + 1 + i;
            }
        }
        if (p.newMark() < bs) {
            return decide(p);
        }
        bool el = p.enemyCollision;
        if (el) {
            for (const Enemy& e : p.enemies) {
                if (e.body.empty()) {
                    continue;
                }
                for (int c : e.body) {
                    m[c] = g;
                }
                for (int d = 0; d < 4; d++) {
                    int nb = nx(e.body[0], d);
                    if (nb >= 0 && nb != hd) {
                        m[nb] = g;
                    }
                }
            }
        }
        m[hd] = g;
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
        int cp = b.size() + (el ? 40 : 8);
        bool hu = p.turnsWithoutFood > p.starvationTurns*800/1500;
        int md = p.myDirection;
        int be = p.validMoves[0];
        int k0 = -1, k1 = 0, k2 = -9999, k3 = -9999, k4 = 2;
        for (int x : p.validMoves) {
            if (k0 >= 0 && p.nanosLeft() <= 0) {
                break;
            }
            int c = nx(hd, x);
            if (c < 0) {
                continue;
            }
            bool f = p.foods.contains(c);
            gr = g0 + (f ? 1 : 0);
            int r = rm(p, c, cp, p.newMark(), g);
            int a0 = hu ? (r > 0 ? 1 : 0) : r;
            int a1 = (hu || !f) ? 0 : 1;
            int a2 = -ds(c, tg);
            int a3 = hu ? 0 : -ds(c, tl);
            int a4 = x == md ? 0 : 1;
            if (a0 > k0 || (a0 == k0 && (a1 > k1 || (a1 == k1 && (a2 > k2 || (a2 == k2 && (a3 > k3 || (a3 == k3 && a4 < k4)))))))) {
                be = x;
                k0 = a0;
                k1 = a1;
                k2 = a2;
                k3 = a3;
                k4 = a4;
            }
        }
        return be;
    }
private:
    int w = 0, h = 0, bs = 0, ln = 0, gr = 0;
    bool t = true;
    int nx(int c, int d) const {
        int x = c % w + Move::DX[d];
        int y = c / w + Move::DY[d];
        if (t) {
            return (y + h) % h * w + (x + w) % w;
        }
        return (x >= 0 && x < w && y >= 0 && y < h) ? y * w + x : -1;
    }
    int ds(int a, int c) const {
        if (a < 0 || c < 0) {
            return 9999;
        }
        int i = abs(a % w - c % w);
        int j = abs(a / w - c / w);
        return t ? min(i, w - i) + min(j, h - j) : i + j;
    }
    bool ok(int c, int d, const Scratch& m, int g) const {
        if (c < 0) {
            return false;
        }
        int v = m[c];
        return v != g && (v <= bs || v > bs + ln || d >= ln + bs + 1 - v + gr);
    }
    int rm(const Perception& p, int c, int cp, int sg, int g) const {
        const Scratch& m = p.marks;
        const Scratch& q = p.queue;
        for (int i = 0; i < ln; i++) {
            if (m[p.myBody[i]] != g) {
                m[p.myBody[i]] = bs + 1 + i;
            }
        }
        if (!ok(c, 1, m, g)) {
            return 0;
        }
        m[c] = sg;
        q[0] = c;
        int n = 1, k = 0, d = 1, e = 1;
        while (k < n) {
            if (k == e) {
                d++;
                e = n;
            }
            int a = q[k++];
            for (int x = 0; x < 4; x++) {
                int b = nx(a, x);
                if (b >= 0 && m[b] != sg && ok(b, d + 1, m, g)) {
                    m[b] = sg;
                    q[n++] = b;
                    if (n > cp) {
                        return cp;
                    }
                }
            }
        }
        return n;
    }
};
