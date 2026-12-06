// C++ translation of the published Kotlin tactic kotlin/tactics/OpenAI-GPT-5.6_Terra_High.kt, move for move.
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        w = p.width;
        h = p.height;
        t = p.toroidal;
        g = p.newMark();
        const View<int>& b = p.myBody;
        hd = b[0];
        int v = p.myScore;
        int tl = b[b.size() - 1];
        bs = p.newMark();
        ln = v > 98 ? b.size() : 0;
        for (int i = 0; i < ln; i++) {
            p.newMark();
        }
        bool el = v > 298 || p.enemyCollision;
        const Scratch& o = p.marks;
        if (el) {
            for (const Enemy& x : p.enemies) {
                for (int c : x.body) {
                    o[c] = g;
                }
                for (int d = 0; d < 4; d++) {
                    o[nx(x.body[0], d)] = g;
                }
            }
        }
        o[hd] = g;
        int tg = tl;
        int bk = INT_MAX_VALUE;
        for (int i = 0; i < p.foods.size(); i++) {
            int f = p.foods[i];
            int d = ds(hd, f);
            int r = p.foodRivalDistance(i);
            int z = el && r < 8 ? d + 800000 : d + (r < d ? 8 + 2 * (d - r) : (r == d ? 2 : 0));
            if (z < bk) {
                bk = z;
                tg = f;
            }
        }
        int tw = p.turnsWithoutFood;
        bool hu = tw > 800;
        bool sv = tw > p.starvationTurns - 150;
        int cp = sv ? 1 : (hu ? b.size() / 2 + 2 : b.size() * 2 + 180 + (el ? 60 : 0));
        bool wl = v > 198;
        int md = p.myDirection;
        int be = p.validMoves[0];
        int k0 = -1, k1 = 0, k2 = 0, k3 = 0, k4 = 0, k5 = 2;
        for (int m : p.validMoves) {
            if (k0 >= 0 && p.nanosLeft() <= 0) break;
            int c = nx(hd, m);
            bool f = p.foods.contains(c);
            gr = (p.previousReward == 15.0f ? 1 : 0) + (f ? 1 : 0);
            int r = rm(p, b, c, cp, p.newMark());
            int x = c % w;
            int y = c / w;
            int bw = min(min(x, w - 1 - x), min(y, h - 1 - y)) * 4 + min(min(x, w - 1 - x) + min(y, h - 1 - y), 30);
            int a0 = sv ? (r > 0 ? 1 : 0) : (hu ? (r >= b.size() / 2 ? 1 : 0) : r);
            int a1 = (hu || !f) ? 0 : 1;
            int a2 = wl ? -ds(c, tg) * 3 + min(bw, 12) : -ds(c, tg);
            int a3 = wl ? bw : (hu ? 0 : -ds(c, tl));
            int a4 = (wl && !hu) ? -ds(c, tl) : 0;
            int a5 = m == md ? 0 : 1;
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
    int w = 0, h = 0, hd = 0, g = 0, bs = 0, ln = 0, gr = 0;
    bool t = true;

    int nx(int c, int d) const {
        int x = c % w + Move::DX[d];
        int y = c / w + Move::DY[d];
        if (t) return (y + h) % h * w + (x + w) % w;
        return (x >= 0 && x < w && y >= 0 && y < h) ? y * w + x : hd;
    }

    int ds(int a, int c) const {
        int x = abs(a % w - c % w);
        int y = abs(a / w - c / w);
        return t ? min(x, w - x) + min(y, h - y) : x + y;
    }

    bool ok(int c, int d, const Scratch& o) const {
        int m = o[c];
        return m != g && (m <= bs || m > bs + ln || d >= ln + bs + 1 - m + gr);
    }

    int rm(const Perception& p, const View<int>& b, int c, int cp, int s) const {
        const Scratch& o = p.marks;
        for (int i = 0; i < ln; i++) {
            if (o[b[i]] != g) o[b[i]] = bs + 1 + i;
        }
        o[hd] = g;
        if (!ok(c, 1, o)) return 0;
        o[c] = s;
        const Scratch& q = p.queue;
        q[0] = c;
        int n = 1, k = 0, d = 1, e = 1;
        while (k < n) {
            if (k == e) {
                d++;
                e = n;
            }
            int a = q[k++];
            if ((k & 127) == 0 && p.nanosLeft() <= 0) return n;
            for (int m = 0; m < 4; m++) {
                int z = nx(a, m);
                if (o[z] != s && ok(z, d + 1, o)) {
                    o[z] = s;
                    q[n++] = z;
                    if (n > cp) return cp;
                }
            }
        }
        return n;
    }
};
