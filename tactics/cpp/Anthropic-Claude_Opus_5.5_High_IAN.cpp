// C++ translation of the published Kotlin tactic kotlin/tactics/Anthropic-Claude_Opus_5.5_High_IAN.kt, move for move.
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
        if (v > 298) {
            for (const Enemy& e : p.enemies) {
                for (int c : e.body) {
                    o[c] = g;
                }
                if (!t) {
                    for (int d = 0; d < 4; d++) {
                        o[nx(e.body[0], d)] = g;
                    }
                }
            }
        }
        int tw = p.turnsWithoutFood;
        bool hu = tw > 800;
        int tg = tl;
        int bk = 1 << 30;
        for (int i = 0; i < p.foods.size(); i++) {
            int f = p.foods[i];
            int d = ds(hd, f);
            int e = p.foodRivalDistance(i);
            int k = hu ? d
                       : d + (v > 298 && e <= d ? 800000 : (e < d ? 8 + 2 * (d - e) : (e == d ? 2 : 0)));
            if (k < bk) {
                bk = k;
                tg = f;
            }
        }
        int cp = tw > p.starvationTurns - 150 ? 1 : (hu ? b.size() / 2 + 2 : b.size() * 2 + (v > 298 ? 260 : 200));
        int r0 = -1;
        int s0 = 0;
        int bm = p.validMoves[0];
        for (int m : p.validMoves) {
            if (r0 >= 0 && p.nanosLeft() <= 0) break;
            int c = nx(hd, m);
            bool f = p.foods.contains(c);
            gr = g0 + (f ? 1 : 0);
            int r = rm(p, b, c, cp, p.newMark());
            int z = 0;
            if (v > 298) {
                // Kotlin: min(8, enemies.minOfOrNull { ds(c, it.body[0]) } ?: 8)
                int nearest = 8;
                bool any = false;
                for (const Enemy& e : p.enemies) {
                    int x = ds(c, e.body[0]);
                    if (!any || x < nearest) nearest = x;
                    any = true;
                }
                z = min(8, nearest);
            }
            int s = (z << 21) + (f ? 1 << 20 : 0) - (ds(c, tg) << 10) - (hu ? 0 : ds(c, tl));
            if (r > r0 || (r == r0 && s > s0)) {
                r0 = r;
                s0 = s;
                bm = m;
            }
        }
        if (r0 < 1) {
            for (int m : p.validMoves) {
                int c = nx(hd, m);
                if (c != hd && p.bodies[c] == 0) return m;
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
        return (x >= 0 && x < w && y >= 0 && y < h) ? y * w + x : hd;
    }

    int ds(int a, int c) const {
        int i = abs(a % w - c % w);
        int j = abs(a / w - c / w);
        return t ? min(i, w - i) + min(j, h - j) : i + j;
    }

    bool ok(const Perception& p, int c, int d) const {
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
                if (o[x] != s && ok(p, x, d + 1)) {
                    o[x] = s;
                    q[n++] = x;
                    if (n > cp) return cp;
                }
            }
        }
        return n;
    }
};
