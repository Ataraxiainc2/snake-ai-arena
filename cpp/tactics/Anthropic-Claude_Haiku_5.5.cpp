// C++ translation of the published Kotlin tactic kotlin/tactics/Anthropic-Claude_Haiku_5.5.kt, move for move.
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        w = p.width;
        h = p.height;
        t = p.toroidal;
        const Scratch& o = p.marks;
        const View<int>& b = p.myBody;
        int hd = b[0];
        int v = p.myScore;
        int tl = b[b.size() - 1];
        g = p.newMark();
        bs = p.newMark();
        ln = 0;
        int g0 = p.previousReward == 15.0f ? 1 : 0;
        if (v > 98) {
            ln = b.size();
            for (int i = 0; i < ln; i++) {
                p.newMark();
            }
        }
        if (p.newMark() < bs) return decide(p);
        bool el = v > 298 || p.enemyCollision;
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
        int tg = tl;
        int bk = INT_MAX_VALUE;
        for (int i = 0; i < p.foods.size(); i++) {
            int f = p.foods[i];
            int d = ds(hd, f);
            int r = p.foodRivalDistance(i);
            int k = el && r < 8 ? d + 800000 : (r < d ? d + 8 + 2 * (d - r) : (r == d ? d + 2 : d));
            if (k < bk) {
                bk = k;
                tg = f;
            }
        }
        int tw = p.turnsWithoutFood;
        bool hu = tw > 800;
        bool sv = tw > p.starvationTurns - 150;
        int md = p.myDirection;
        int cap = sv ? 1 : (hu ? b.size() / 2 + 2 : b.size() * 3 / 2 + 120 + (el ? 40 : 0));
        int best = p.validMoves[0];
        int k0 = -1, k1 = 0, k2 = 0, k3 = 0, k4 = 2;
        for (int m : p.validMoves) {
            if (k0 >= 0 && p.nanosLeft() <= 0) break;
            int c = nx(hd, m);
            bool f = c >= 0 && p.foods.contains(c);
            gr = g0 + (f ? 1 : 0);
            for (int i = 0; i < ln; i++) {
                if (o[b[i]] != g) o[b[i]] = bs + 1 + i;
            }
            o[hd] = g;
            int r = (c < 0 || !ok(p, c, 1)) ? 0 : flood(p, p.newMark(), c, cap);
            int a0 = sv ? min(r, 1) : (hu ? (2 * r >= ln ? 1 : 0) : r);
            int a1 = (hu || !f) ? 0 : 1;
            int a2 = c < 0 ? -9999 : -ds(c, tg);
            int a3 = (hu || c < 0) ? 0 : -ds(c, tl);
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
        if (k0 < 1) {
            for (int m : p.validMoves) {
                int c = nx(hd, m);
                if (c >= 0 && p.bodies[c] == 0) return m;
            }
        }
        return best;
    }

private:
    int w = 0, h = 0, g = 0, bs = 0, ln = 0, gr = 0;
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
        return m != g && (m <= bs || m > bs + ln || d >= ln - (m - bs - 1) + gr);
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
                    if (n >= cap) return n;
                }
            }
        }
        return n;
    }
};
