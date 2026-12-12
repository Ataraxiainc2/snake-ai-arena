#include "snake_api.h"
using namespace sapi;
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        w = p.width;
        h = p.height;
        t = p.toroidal;
        el = p.enemyCollision;
        const View<int>& b = p.myBody;
        hd = b[0];
        int tl = b.last();
        n = p.selfCollision || p.selfCollisionWarning ? b.size() : 0;
        g = p.newMark();
        bs = p.newMark();
        for (int i = 0; i < n; i++) {
            p.newMark();
        }
        if (p.newMark() < bs) return decide(p);
        if (el) {
            for (const Enemy& e : p.enemies) {
                for (int k = 0; k < 4; k++) {
                    int x = nx(e.body[0], k);
                    if (x >= 0) p.marks[x] = g;
                }
            }
        }
        fh.assign(w + h + 2, 0);
        for (int f : p.foods) {
            fh[ds(hd, f)]++;
        }
        for (int i = 1; i < fh.size(); i++) {
            fh[i] += fh[i - 1];
        }
        bool hu = p.turnsWithoutFood > p.starvationTurns*800/1500;
        int tg = tl;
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
        int be = p.validMoves[0];
        int k0 = -1, k1 = 0, k2 = 0, k3 = 0;
        for (int m : p.validMoves) {
            if (k0 >= 0 && p.nanosLeft() <= 0) break;
            int c = nx(hd, m);
            int a0 = room(p, b, m, 2 * n + 150);
            int a1 = c >= 0 && p.foods.contains(c) ? 1 : 0;
            int a2 = -ds(c, tg);
            int a3 = hu ? 0 : -ds(c, tl);
            if (a0 > k0 || (a0 == k0 && (a1 > k1 || (a1 == k1 && (a2 > k2 || (a2 == k2 && a3 > k3)))))) {
                be = m;
                k0 = a0;
                k1 = a1;
                k2 = a2;
                k3 = a3;
            }
        }
        if (k0 < 1) {
            for (int m : p.validMoves) {
                int c = nx(hd, m);
                if (c >= 0 && (p.bodies[c] == 0 || (c == tl && !p.foods.contains(c)))) return m;
            }
        }
        return be;
    }
private:
    int w = 0, h = 0, hd = 0, n = 0, g = 0, bs = 0;
    bool t = true, el = false;
    Vec<int> fh;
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
    int room(const Perception& p, const View<int>& b, int m, int cap) const {
        const Scratch& o = p.marks;
        const Scratch& q = p.queue;
        for (int i = n - 1; i >= 0; i--) {
            if (o[b[i]] != g) o[b[i]] = bs + 1 + i;
        }
        int s = p.newMark();
        o[hd] = s;
        q[0] = hd;
        int r = 1, k = 0, d = -1, e = 0, f = 0;
        while (k < r) {
            if (k == e) {
                d++;
                e = r;
                f = fh[min(d + 1, fh.size() - 1)];
            }
            int a = q[k++];
            int x = a % w, y = a / w;
            for (int j = 0; j < 4; j++) {
                int u = x + Move::DX[j], v = y + Move::DY[j];
                if (t) {
                    u = (u + w) % w;
                    v = (v + h) % h;
                }
                int c = v * w + u;
                if (u < 0 || u >= w || v < 0 || v >= h || (d == 0 && j != m)) {
                    continue;
                }
                int i = o[c] - bs - 1;
                bool own = i >= 0 && i < n;
                if (o[c] == s || o[c] == g || (own && d < n - i + f) || (el && p.bodies[c] > (own ? 1 : 0))) {
                    continue;
                }
                o[c] = s;
                q[r++] = c;
                if (r > cap) return cap;
            }
        }
        return r - 1;
    }
};
