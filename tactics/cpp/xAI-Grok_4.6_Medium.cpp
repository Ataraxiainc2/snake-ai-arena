#include "snake_api.h"
using namespace sapi;
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        i64 f0 = p.fuelLeft();
        w = p.width;
        h = p.height;
        nc = w * h;
        tor = p.toroidal && !p.wallCollision;
        sd = p.selfCollision || p.selfCollisionWarning;
        el = p.enemyCollision;
        const View<int>& b = p.myBody;
        hd = b[0];
        ln = b.size();
        tl = b[ln - 1];
        nf = p.foods.size();
        g0 = p.previousReward > 5.0f ? 1 : 0;
        g = p.newMark();
        bs = p.newMark();
        for (int i = 0; i < ln; i++) {
            p.newMark();
            p.marks[b[i]] = bs + 1 + i;
        }
        fb = p.newMark();
        for (int j = 0; j < nf; j++) {
            p.newMark();
        }
        sb = p.newMark();
        for (int k = 0; k < 8; k++) {
            p.newMark();
        }
        sk = 0;
        if (el) {
            for (const Enemy& e : p.enemies) {
                for (int k = 0; k < 4; k++) {
                    int x = nx(e.body[0], k);
                    if (x >= 0) {
                        p.marks[x] = g;
                    }
                }
            }
        }
        p.marks[hd] = g;
        for (int j = 0; j < nf; j++) {
            int f = p.foods[j];
            int m = p.marks[f];
            if (m != g && (m <= bs || m > bs + ln)) {
                p.marks[f] = fb + j;
            }
        }
        hu = p.turnsWithoutFood > p.starvationTurns*800/1500;
        sv = p.turnsWithoutFood > p.starvationTurns - 150;
        need = sv ? 1 : (hu ? max(4, ln) : ln * 2 + 24 + (el ? 40 : 0));
        mv = 0;
        fr = 0;
        for (int m : p.validMoves) {
            mv = mv | (1 << m);
            int c = nx(hd, m);
            if (c >= 0 && bite(p, c)) {
                fr = fr | (1 << m);
            }
        }
        bestKey = INT_MAX_VALUE;
        tgtMove = -1;
        tgtCell = tl;
        walk(p, mv, 900, true, f0 - f0 / 5);
        if (tgtMove >= 0 && walk(p, 1 << tgtMove, need, false, f0 - f0 * 2 / 5) >= need) {
            return tgtMove;
        }
        int best = -1;
        int bestV = INT_MIN_VALUE;
        int nm = p.validMoves.size();
        i64 share = nm > 0 ? (p.fuelLeft() - 400) / nm : 0;
        for (int m : p.validMoves) {
            int room = walk(p, 1 << m, need, false, p.fuelLeft() - share);
            int c = nx(hd, m);
            if (c < 0 || room <= 0) {
                continue;
            }
            int ed = 0;
            if (!tor) {
                int x = c % w;
                int y = c / w;
                ed = min(min(x, w - 1 - x), min(y, h - 1 - y));
            }
            int v = room * 2048 + (bite(p, c) ? 600 : 0) - dist(c, tgtCell) * 2 - (hu ? 0 : dist(c, tl)) + min(ed, 8) - (m == p.myDirection ? 0 : 1);
            if (v > bestV) {
                bestV = v;
                best = m;
            }
        }
        if (best >= 0) {
            return best;
        }
        for (int m : p.validMoves) {
            int c = nx(hd, m);
            if (c >= 0 && (p.bodies[c] == 0 || (c == tl && g0 == 0 && !bite(p, c)))) {
                return m;
            }
        }
        return p.validMoves[0];
    }
private:
    int w = 0, h = 0, nc = 0, hd = 0, ln = 0, tl = 0, nf = 0;
    int g = 0, bs = 0, fb = 0, sb = 0, sk = 0, g0 = 0, need = 0, mv = 0, fr = 0;
    int bestKey = 0, tgtMove = -1, tgtCell = 0;
    bool tor = true, sd = false, el = false, hu = false, sv = false;
    int nx(int c, int k) const {
        int u = c % w + Move::DX[k];
        int v = c / w + Move::DY[k];
        if (tor) {
            return (v + h) % h * w + (u + w) % w;
        }
        return (u >= 0 && u < w && v >= 0 && v < h) ? v * w + u : -1;
    }
    int dist(int a, int c) const {
        int i = abs(a % w - c % w);
        int j = abs(a / w - c / w);
        return tor ? min(i, w - i) + min(j, h - j) : i + j;
    }
    int fare(int s, int r) const {
        if (hu) {
            return s;
        }
        if (r > s) {
            return s;
        }
        if (r == s) {
            return s + 2;
        }
        return s + 8 + 2 * (s - r);
    }
    bool bite(const Perception& p, int c) const {
        for (int i = 0; i < p.foods.size(); i++) {
            if (p.foods[i] == c) {
                return true;
            }
        }
        return false;
    }
    int walk(const Perception& p, int moves, int cap, bool price, i64 lim) {
        const View<int>& b = p.myBody;
        for (int i = 0; i < ln; i++) {
            if (p.marks[b[i]] != g) {
                p.marks[b[i]] = bs + 1 + i;
            }
        }
        if (price) {
            for (int j = 0; j < nf; j++) {
                int f = p.foods[j];
                int m = p.marks[f];
                if (m != g && (m <= bs || m > bs + ln)) {
                    p.marks[f] = fb + j;
                }
            }
        }
        int vis = sb + sk;
        sk++;
        p.queue[0] = 4 * nc + hd;
        int n = 1;
        int k = 0;
        int e = 1;
        int d = 0;
        while (k < n && n - 1 < cap && d < (price ? bestKey : INT_MAX_VALUE) && p.fuelLeft() > lim) {
            if (k == e) {
                d++;
                e = n;
            }
            int ent = p.queue[k++];
            int a = ent % nc;
            int tg = ent / nc;
            int mg = g0 + ((fr >> tg) & 1);
            int ax = a % w;
            int ay = a / w;
            for (int j = 0; j < 4; j++) {
                if (d == 0 && ((moves >> j) & 1) == 0) {
                    continue;
                }
                int u = ax + Move::DX[j];
                int v = ay + Move::DY[j];
                if (tor) {
                    u = (u + w) % w;
                    v = (v + h) % h;
                } else if (u < 0 || u >= w || v < 0 || v >= h) {
                    continue;
                }
                int x = v * w + u;
                int m = p.marks[x];
                if (m == vis || m == g) {
                    continue;
                }
                if (m > bs && m <= bs + ln) {
                    if (sd && d + 1 < ln - (m - bs - 1) + mg) {
                        continue;
                    }
                } else if (el && p.bodies[x] > 0) {
                    continue;
                }
                int t = d == 0 ? j : tg;
                int f = m - fb;
                if (price && f >= 0 && f < nf) {
                    int c = fare(d + 1, p.foodRivalDistance(f));
                    if (c < bestKey) {
                        bestKey = c;
                        tgtCell = x;
                        tgtMove = t;
                    }
                    if (d == 0) {
                        p.queue[n++] = t * nc + x;
                    }
                    continue;
                }
                p.marks[x] = vis;
                p.queue[n++] = t * nc + x;
            }
        }
        return n - 1;
    }
};
