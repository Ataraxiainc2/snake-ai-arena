#include "snake_api.h"
using namespace sapi;
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        w = p.width;
        h = p.height;
        t = p.toroidal;
        sd = p.selfCollision || p.selfCollisionWarning;
        el = p.enemyCollision;
        const View<int>& b = p.myBody;
        hd = b[0];
        ln = b.size();
        g = p.newMark();
        bs = p.newMark();
        for (int i = 0; i < ln; i++) {
            p.newMark();
        }
        if (p.newMark() < bs) {
            return decide(p);
        }
        int g0 = p.previousReward == 15.0f ? 1 : 0;
        if (el) {
            for (const Enemy& e : p.enemies) {
                for (int c : e.body) {
                    p.marks[c] = g;
                }
                for (int k = 0; k < 4; k++) {
                    int x = nx(e.body[0], k);
                    if (x >= 0) {
                        p.marks[x] = g;
                    }
                }
            }
        }
        bool hungry = p.turnsWithoutFood > p.starvationTurns*800/1500;
        bool starving = p.turnsWithoutFood > p.starvationTurns - 150;
        int tg = b[ln - 1];
        int bk = INT_MAX_VALUE;
        for (int i = 0; i < p.foods.size(); i++) {
            int f = p.foods[i];
            int d = dist(hd, f);
            int r = p.foodRivalDistance(i);
            int k = el && r < 8 ? d + 800000 : (hungry ? d : (r < d ? d + 8 + 2 * (d - r) : (r == d ? d + 2 : d)));
            if (k < bk) {
                bk = k;
                tg = f;
            }
        }
        int need = starving ? 1 : 2 * ln + 20 + (el ? 40 : 0);
        int best = p.validMoves[0];
        int bestRoom = -1;
        int bestEat = 0;
        int bestNear = 0;
        for (int m : p.validMoves) {
            if (bestRoom >= 0 && p.nanosLeft() <= 0) {
                break;
            }
            int c = nx(hd, m);
            if (c < 0) {
                continue;
            }
            int eat = p.foods.contains(c) ? 1 : 0;
            gr = g0 + eat + (sd ? 1 : 0);
            for (int i = 0; i < ln; i++) {
                if (p.marks[b[i]] != g) {
                    p.marks[b[i]] = bs + 1 + i;
                }
            }
            p.marks[hd] = g;
            int room = ok(p, c, 1) ? flood(p, p.newMark(), c, need) : 0;
            int near = -dist(c, tg);
            if (room > bestRoom || (room == bestRoom && (eat > bestEat || (eat == bestEat && near > bestNear)))) {
                best = m;
                bestRoom = room;
                bestEat = eat;
                bestNear = near;
            }
        }
        if (bestRoom < 1) {
            for (int m : p.validMoves) {
                int c = nx(hd, m);
                if (c >= 0 && p.bodies[c] == 0 && p.marks[c] != g) {
                    return m;
                }
            }
        }
        return best;
    }
private:
    int w = 0, h = 0, hd = 0, ln = 0, g = 0, bs = 0, gr = 0;
    bool t = true, sd = false, el = false;
    int nx(int c, int k) const {
        int x = c % w + Move::DX[k];
        int y = c / w + Move::DY[k];
        if (t) {
            return (y + h) % h * w + (x + w) % w;
        }
        return (x >= 0 && x < w && y >= 0 && y < h) ? y * w + x : -1;
    }
    int dist(int a, int c) const {
        int i = abs(a % w - c % w);
        int j = abs(a / w - c / w);
        return t ? min(i, w - i) + min(j, h - j) : i + j;
    }
    bool ok(const Perception& p, int c, int d) const {
        int m = p.marks[c];
        if (m == g) {
            return false;
        }
        if (m > bs && m <= bs + ln) {
            return !sd || d >= ln - (m - bs - 1) + gr;
        }
        return true;
    }
    int flood(const Perception& p, int s, int c, int cap) const {
        const Scratch& o = p.marks;
        const Scratch& q = p.queue;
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
                    if (n >= cap) {
                        return n;
                    }
                }
            }
        }
        return n;
    }
};
