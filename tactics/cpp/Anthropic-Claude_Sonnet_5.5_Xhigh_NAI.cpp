#include "snake_api.h"
using namespace sapi;
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        w = p.width;
        h = p.height;
        t = p.toroidal && !p.wallCollision;
        el = p.enemyCollision;
        const Scratch& o = p.marks;
        const View<int>& b = p.myBody;
        hd = b[0];
        nf = p.foods.size();
        g = p.newMark();
        bs = p.newMark();
        ln = 0;
        if (p.selfCollision || p.selfCollisionWarning) {
            ln = b.size();
            for (int i = 0; i < ln; i++) {
                p.newMark();
            }
        }
        fb = p.newMark();
        for (int i = 0; i < nf; i++) {
            p.newMark();
        }
        if (p.newMark() < bs) return decide(p);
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
        int tw = p.turnsWithoutFood;
        bool sv = tw > p.starvationTurns - 150;
        hu = tw > p.starvationTurns*750/1500;
        int tg = hd;
        int bk = INT_MAX_VALUE;
        for (int i = 0; i < nf; i++) {
            int k = pc(ds(hd, p.foods[i]), p.foodRivalDistance(i));
            if (k < bk) {
                bk = k;
                tg = p.foods[i];
            }
        }
        int cp = b.size() * 5 / 2 + 200;
        i64 bu = (p.fuelLeft() / p.validMoves.size() - ln - nf - 40) / 6;
        int cc = bu >= cp ? cp : (bu < 1 ? 1 : static_cast<int>(bu));
        int be = p.validMoves[0];
        i64 bv = -1;
        int mr = 0;
        for (int m : p.validMoves) {
            int c = nx(hd, m);
            if (c < 0) continue;
            gr = p.foods.contains(c) ? 1 : 0;
            int r = rm(p, b, m, cc, p.newMark());
            mr = max(mr, r);
            i64 v = (sv ? min(r, 1) : r) * 2 + gr;
            v = (v * 65536 + 65535 - min(bp < INT_MAX_VALUE ? bp : ds(c, tg) + 1, 65535)) * 2 + (m == p.myDirection ? 1 : 0);
            if (v > bv) {
                bv = v;
                be = m;
            }
        }
        if (mr < 1) {
            for (int m : p.validMoves) {
                int c = nx(hd, m);
                if (c >= 0 && p.bodies[c] == 0) return m;
            }
        }
        return be;
    }
private:
    int g = 0, w = 0, h = 0, hd = 0, bs = 0, ln = 0, gr = 0, nf = 0, fb = 0, bp = 0;
    bool t = true, el = false, hu = false;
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
    int pc(int s, int r) const {
        return hu ? s : (el && r < 8 ? s + 800000 : (r < s ? s + 8 + 2 * (s - r) : (r == s ? s + 2 : s)));
    }
    int rm(const Perception& p, const View<int>& b, int m, int cap, int s) {
        const Scratch& o = p.marks;
        const Scratch& q = p.queue;
        for (int i = 0; i < nf; i++) {
            if (o[p.foods[i]] != g) o[p.foods[i]] = fb + i;
        }
        for (int i = 0; i < ln; i++) {
            int u = o[b[i]];
            o[b[i]] = (u == g || (u >= fb && u < fb + nf)) ? g : bs + 1 + i;
        }
        o[hd] = s;
        q[0] = hd;
        bp = INT_MAX_VALUE;
        int n = 1, k = 0, d = 0, e = 1;
        while (k < n) {
            if (k == e) {
                d++;
                e = n;
            }
            int a = q[k++];
            int ax = a % w, ay = a / w;
            for (int j = 0; j < 4; j++) {
                if (d == 0 && j != m) continue;
                int x = ax + Move::DX[j];
                int y = ay + Move::DY[j];
                if (t) {
                    x = (x + w) % w;
                    y = (y + h) % h;
                } else if (x < 0 || x >= w || y < 0 || y >= h) {
                    continue;
                }
                x += y * w;
                int v = o[x];
                if (v != s && v != g && (v <= bs || v > bs + ln || d >= ln + bs - v + gr)) {
                    if (v >= fb && v < fb + nf) bp = min(bp, pc(d + 1, p.foodRivalDistance(v - fb)));
                    o[x] = s;
                    q[n++] = x;
                    if (n > cap) return cap;
                }
            }
        }
        return n - 1;
    }
};
