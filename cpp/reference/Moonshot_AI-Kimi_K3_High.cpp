// Reference port (organizer's, not an entry) of tactics/py/Moonshot_AI-Kimi_K3_High.py, move for move as the Kotlin
// arena's arena/reference/Reference.kt (KimiK3High). Written in the safe subset; plays as "ref-<file name>".
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        setUp(p);
        const View<int>& b = p.myBody;
        int v = p.myScore;
        int tl = b[b.size() - 1];
        if (v > 98) {
            int upto = p.previousReward != 0.f ? b.size() : b.size() - 1;
            for (int i = 0; i < upto; i++) {
                blocked[b[i]] = bg;
            }
        }
        if (v > 298) {
            for (const Enemy& e : p.enemies) {
                for (int i = 0; i < e.body.size() - 1; i++) {
                    blocked[e.body[i]] = bg;
                }
                blockAround(e.body[0]);
            }
        }
        int t = target(p, tl);
        int cap = b.size() + 8;
        bool hungry = p.turnsWithoutFood > 800;
        int best = -1;
        int k0 = 0, k1 = 0, k2 = 0, k3 = 0;
        for (int a : p.validMoves) {
            int c = next(head, a);
            int r = room(p, c, cap, tl);
            int x0, x1, x2, x3;
            if (hungry) {
                x0 = r > 0 ? 1 : 0;
                x1 = -dist(c, t);
                x2 = 0;
                x3 = 0;
            } else {
                x0 = r;
                x1 = p.foods.contains(c) ? 1 : 0;
                x2 = -dist(c, t);
                x3 = -dist(c, tl);
            }
            if (best < 0 || x0 > k0 || (x0 == k0 && (x1 > k1 || (x1 == k1 && (x2 > k2 || (x2 == k2 && x3 > k3)))))) {
                best = a;
                k0 = x0;
                k1 = x1;
                k2 = x2;
                k3 = x3;
            }
        }
        return best;
    }

private:
    int w = 0, h = 0, bg = 0, head = 0;
    bool toroidal = true;
    Vec<int> blocked;

    void setUp(const Perception& p) {
        w = p.width;
        h = p.height;
        if (blocked.size() != w * h) {
            blocked.assign(w * h, 0);
            bg = 0;
        }
        bg++;
        head = p.myBody[0];
        toroidal = p.myScore < 200;
    }

    // The next cell; off the board (walls on) it is the snake's own head, as in the Python file.
    int next(int c, int d) const {
        int x = c % w + Move::DX[d];
        int y = c / w + Move::DY[d];
        if (toroidal) return floorMod(y, h) * w + floorMod(x, w);
        return (x >= 0 && x < w && y >= 0 && y < h) ? y * w + x : head;
    }

    int dist(int a, int c) const {
        int i = abs(a % w - c % w);
        int j = abs(a / w - c / w);
        return toroidal ? min(i, w - i) + min(j, h - j) : i + j;
    }

    void blockAround(int c) {
        int x = c % w;
        int y = c / w;
        for (int d = 0; d < 4; d++) {
            int nx = x + Move::DX[d];
            int ny = y + Move::DY[d];
            if (nx >= 0 && nx < w && ny >= 0 && ny < h) blocked[ny * w + nx] = bg;
        }
    }

    // The food with the least distance, worse if an enemy head is nearer (ties count half).
    int target(const Perception& p, int fallback) const {
        if (p.foods.empty()) return fallback;
        int hx = head % w;
        int hy = head / w;
        int best = fallback;
        int bestK = INT_MAX_VALUE;
        for (int i = 0; i < p.foods.size(); i++) {
            int f = p.foods[i];
            int d = d2(hx, hy, f % w, f / w);
            int e = p.foodRivalDistance(i);
            int k = d + (e < d ? 8 + 2 * (d - e) : 0) + (e == d ? 2 : 0);
            if (k < bestK) {
                bestK = k;
                best = f;
            }
        }
        return best;
    }

    int d2(int ax, int ay, int bx, int by) const {
        int i = ax > bx ? ax - bx : bx - ax;
        int j = ay > by ? ay - by : by - ay;
        return toroidal ? min(i, w - i) + min(j, h - j) : i + j;
    }

    // Breadth-first count of free cells from c, capped: cap once more than cap cells (or stopAt) are reached.
    int room(const Perception& p, int c, int cap, int stopAt) {
        if (blocked[c] == bg) return 0;
        int sg = p.newMark();
        p.marks[c] = sg;
        int count = 1;
        p.queue[0] = c;
        int qh = 0, qt = 1;
        while (qh < qt) {
            int cc = p.queue[qh++];
            for (int d = 0; d < 4; d++) {
                int k = next(cc, d);
                if (p.marks[k] != sg && blocked[k] != bg) {
                    p.marks[k] = sg;
                    count++;
                    p.queue[qt++] = k;
                    if (count > cap || k == stopAt) return cap;
                }
            }
        }
        return count;
    }
};
