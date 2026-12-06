// C++ translation of the published Kotlin tactic kotlin/tactics/Google-Gemini_Flash_Latest.kt, move for move.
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
        int v = p.myScore;
        int tl = b[b.size() - 1];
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
                int z = e.body[0];
                for (int d = 0; d < 4; d++) {
                    int x = nx(z, d);
                    if (x >= 0) o[x] = g;
                }
            }
        }
        o[hd] = g;
        int tw = p.turnsWithoutFood;
        bool hu = tw > 800;
        bool sv = tw > p.starvationTurns - 150;
        int tg = tl;
        int bk = INT_MAX_VALUE;
        for (int i = 0; i < p.foods.size(); i++) {
            int f = p.foods[i];
            int d = ds(hd, f);
            int r = p.foodRivalDistance(i);
            int k = hu ? d : d + (el && r < 8 ? 800000 : (r < d ? 8 + 2 * (d - r) : (r == d ? 2 : 0)));
            if (k < bk) {
                bk = k;
                tg = f;
            }
        }
        int cp = b.size() * 2 + 180;
        int req = b.size() * 5 / 4;
        int bm = p.validMoves[0];
        int k0 = -1, k1 = 0, k2 = 0, k3 = 0, k4 = 2;
        for (int m : p.validMoves) {
            if (k0 >= 0 && p.nanosLeft() <= 0) break;
            int c = nx(hd, m);
            bool f = c >= 0 && p.foods.contains(c);
            gr = g0 + (f ? 1 : 0);
            int r = rm(p, b, c, cp, p.newMark());
            int a0 = r >= req ? req : r;
            int a1 = sv ? (r > 0 ? 1 : 0) : (hu ? (r >= req ? 1 : 0) : r);
            int a2 = f ? 1 : 0;
            int a3 = -ds(c, tg);
            int a4 = m == p.myDirection ? 0 : 1;
            if (a0 > k0 || (a0 == k0 && (a1 > k1 || (a1 == k1 && (a2 > k2 || (a2 == k2 && (a3 > k3 || (a3 == k3 && a4 < k4)))))))) {
                bm = m;
                k0 = a0;
                k1 = a1;
                k2 = a2;
                k3 = a3;
                k4 = a4;
            }
        }
        return bm;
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
        int i = abs(a % w - c % w);
        int j = abs(a / w - c / w);
        return t ? min(i, w - i) + min(j, h - j) : i + j;
    }

    bool ok(const Perception& p, int c, int d) const {
        const Scratch& o = p.marks;
        return c >= 0 && o[c] != g && (o[c] <= bs || o[c] > bs + ln || d >= ln + bs + 1 - o[c] + gr);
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
                int z = nx(a, m);
                if (ok(p, z, d + 1) && o[z] != s) {
                    o[z] = s;
                    q[n++] = z;
                    if (n > cp) return cp;
                }
            }
        }
        return n;
    }
};
