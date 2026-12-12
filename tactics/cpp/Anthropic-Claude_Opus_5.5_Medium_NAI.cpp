#include "snake_api.h"
using namespace sapi;
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        w = p.width;
        h = p.height;
        t = p.toroidal;
        const Scratch& o = p.marks;
        g = p.newMark();
        const View<int>& b = p.myBody;
        hd = b[0];
        bs = p.newMark();
        n = p.selfCollision || p.selfCollisionWarning ? b.size() : 0;
        for (int i = 0; i < n; i++) {
            p.newMark();
        }
        if (p.newMark() < bs) return decide(p);
        bool el = p.enemyCollision;
        if (el) {
            for (const Enemy& e : p.enemies) {
                for (int c : e.body) {
                    o[c] = g;
                }
                for (int k = 0; k < 4; k++) {
                    int x = nx(e.body[0], k);
                    if (x >= 0) o[x] = g;
                }
            }
        }
        bool hu = p.turnsWithoutFood > p.starvationTurns*800/1500;
        int g0 = p.previousReward == 15.0f ? 1 : 0;
        int tg = b[b.size() - 1];
        int bk = INT_MAX_VALUE;
        for (int i = 0; i < p.foods.size(); i++) {
            int f = p.foods[i];
            int d = ds(hd, f);
            int r = p.foodRivalDistance(i);
            int k = hu ? d : (el && r < 8 ? d + 800000 : (r < d ? d + 8 + 2 * (d - r) : (r == d ? d + 3 : d)));
            if (k < bk) {
                bk = k;
                tg = f;
            }
        }
        int cp = b.size() + 30;
        int be = p.validMoves[0];
        int k0 = -1, k1 = 0, k2 = 0;
        for (int m : p.validMoves) {
            if (k0 >= 0 && p.nanosLeft() <= 0) break;
            int c = nx(hd, m);
            bool f = c >= 0 && p.foods.contains(c);
            gr = g0 + (f ? 1 : 0);
            int a0 = c < 0 ? 0 : rm(p, b, c, cp);
            int a1 = f ? 1 : 0;
            int a2 = -ds(c, tg);
            if (a0 > k0 || (a0 == k0 && (a1 > k1 || (a1 == k1 && a2 > k2)))) {
                be = m;
                k0 = a0;
                k1 = a1;
                k2 = a2;
            }
        }
        if (k0 < 1) {
            for (int m : p.validMoves) {
                int c = nx(hd, m);
                if (c >= 0 && p.bodies[c] == 0) return m;
            }
        }
        return be;
    }
private:
    int g = 0, w = 0, h = 0, hd = 0, bs = 0, n = 0, gr = 0;
    bool t = true;
    int nx(int c, int k) const {
        int x = c % w + Move::DX[k];
        int y = c / w + Move::DY[k];
        if (t) return (y + h) % h * w + (x + w) % w;
        return (x >= 0 && x < w && y >= 0 && y < h) ? y * w + x : -1;
    }
    int ds(int a, int c) const {
        int i = abs(a % w - c % w);
        int j = abs(a / w - c / w);
        return t ? min(i, w - i) + min(j, h - j) : i + j;
    }
    bool ok(const Perception& p, int c, int d) const {
        int m = p.marks[c];
        return m != g && (m <= bs || m > bs + n || d >= n + bs + 1 - m + gr);
    }
    bool own(const Perception& p, int c) const {
        return p.marks[c] > bs && p.marks[c] <= bs + n;
    }
    int rm(const Perception& p, const View<int>& b, int c, int cp) const {
        const Scratch& o = p.marks;
        const Scratch& q = p.queue;
        for (int i = 0; i < n; i++) {
            if (o[b[i]] != g) o[b[i]] = bs + 1 + i;
        }
        o[hd] = g;
        if (!ok(p, c, 1)) return 0;
        if (own(p, c)) return cp;
        int s = p.newMark();
        o[c] = s;
        q[0] = c;
        int r = 1, k = 0, d = 1, e = 1;
        while (k < r) {
            if (k == e) {
                d++;
                e = r;
            }
            int a = q[k++];
            for (int m = 0; m < 4; m++) {
                int x = nx(a, m);
                if (x < 0 || o[x] == s || !ok(p, x, d + 1)) {
                    continue;
                }
                if (own(p, x)) return cp;
                o[x] = s;
                q[r++] = x;
                if (r >= cp) return cp;
            }
        }
        return r;
    }
};
