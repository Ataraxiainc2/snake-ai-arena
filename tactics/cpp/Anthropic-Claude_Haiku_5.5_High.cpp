// Claude Haiku 5.5 (High): a food race below 99; from 99 each move must keep 2 x length + 20 free cells (my body
// is a static wall); from 299 enemy bodies and the cells next to enemy heads are walls too.
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        w = p.width;
        h = p.height;
        t = p.toroidal;
        const View<int>& b = p.myBody;
        hd = b[0];
        int len = b.size();
        int v = p.myScore;
        int g = p.newMark();   // cells an enemy would kill me on
        int bs = p.newMark();  // my body cells
        if (p.newMark() < bs) {
            return decide(p);  // the mark counter wrapped during this call: start again
        }
        for (int i = 0; i < len; i++) {
            p.marks[b[i]] = bs;
        }
        if (v > 298) {
            for (const Enemy& e : p.enemies) {
                for (int c : e.body) {
                    p.marks[c] = g;
                }
                for (int d = 0; d < 4; d++) {
                    int x = nx(e.body[0], d);
                    if (x >= 0) {
                        p.marks[x] = g;
                    }
                }
            }
        }
        bool hungry = p.turnsWithoutFood > 800;
        bool starving = p.turnsWithoutFood > p.starvationTurns - 150;
        // The nearest food I reach before every rival (hungry: the nearest food at all).
        int tg = b[len - 1];
        int bk = INT_MAX_VALUE;
        for (int i = 0; i < p.foods.size(); i++) {
            int f = p.foods[i];
            int d = dist(hd, f);
            int r = p.foodRivalDistance(i);
            int k = hungry ? d : d + (r < d ? 8 + 2 * (d - r) : (r == d ? 2 : 0));
            if (k < bk) {
                bk = k;
                tg = f;
            }
        }
        int need = starving ? 1 : 2 * len + 20;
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
            int room = v > 98 ? flood(p, c, need, g, bs) : need;
            int eat = p.foods.contains(c) ? 1 : 0;
            int near = -dist(c, tg);
            if (room > bestRoom || (room == bestRoom && (eat > bestEat || (eat == bestEat && near > bestNear)))) {
                best = m;
                bestRoom = room;
                bestEat = eat;
                bestNear = near;
            }
        }
        return best;
    }

private:
    int w = 0;
    int h = 0;
    int hd = 0;
    bool t = true;

    // The cell one step from c in direction d; -1 off the board when the board does not wrap.
    int nx(int c, int d) const {
        int x = c % w + Move::DX[d];
        int y = c / w + Move::DY[d];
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

    // Free cells reachable from c, counted up to cap; my body and the enemy kill cells are walls.
    int flood(const Perception& p, int c, int cap, int g, int bs) const {
        int s = p.newMark();
        if (p.marks[c] == g || p.marks[c] == bs) {
            return 0;
        }
        p.marks[c] = s;
        p.queue[0] = c;
        int n = 1;
        for (int k = 0; k < n && n < cap; k++) {
            int a = p.queue[k];
            for (int d = 0; d < 4; d++) {
                int x = nx(a, d);
                if (x >= 0 && p.marks[x] != s && p.marks[x] != g && p.marks[x] != bs) {
                    p.marks[x] = s;
                    p.queue[n++] = x;
                }
            }
        }
        return min(n, cap);
    }
};
