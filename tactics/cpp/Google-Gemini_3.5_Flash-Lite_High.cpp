#include "snake_api.h"
using namespace sapi;
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        w = p.width;
        h = p.height;
        t = p.toroidal;
        const Scratch& mk = p.marks;
        g = p.newMark();
        const View<int>& b = p.myBody;
        hd = b[0];
        tl = b[b.size() - 1];
        if (p.selfCollision) {
            int z = p.previousReward > 0 ? b.size() : b.size() - 1;
            for (int i = 0; i < z; i++) {
                if (i < b.size()) {
                    mk[b[i]] = g;
                }
            }
        }
        mk[hd] = g;
        if (p.enemyCollision) {
            for (const Enemy& en : p.enemies) {
                for (int bc : en.body) {
                    mk[bc] = g;
                }
            }
        }
        int tg = tl;
        int bk = INT_MAX_VALUE;
        for (int i = 0; i < p.foods.size(); i++) {
            int f = p.foods[i];
            int d = ds(hd, f);
            int r = p.foodRivalDistance(i);
            int k = d + (p.enemyCollision && r < 8 ? 800000 : (r < d ? 8 + 2 * (d - r) : 0));
            if (k < bk) {
                bk = k;
                tg = f;
            }
        }
        int Y = b.size() * (t ? 1 : (p.enemyCollision ? 3 : 2)) + 120;
        bool hu = p.turnsWithoutFood > p.starvationTurns*800/1500;
        int md = p.myDirection;
        int be = p.validMoves[0];
        int k0 = -1, k1 = 0, k2 = 0, k3 = 0, k4 = 2;
        for (int m : p.validMoves) {
            int c = nx(hd, m);
            int r = rm(p, c, Y);
            int a0 = hu ? (r > Y / 2 ? 1 : 0) : r;
            int a1 = p.foods.contains(c) ? 1 : 0;
            int a2 = -ds(c, tg);
            int a3 = hu ? 0 : -ds(c, tl);
            int a4 = m == md ? 0 : 1;
            if (a0 > k0 || (a0 == k0 && (a1 > k1 || (a1 == k1 && (a2 > k2 || (a2 == k2 && (a3 > k3 || (a3 == k3 && a4 < k4)))))))) {
                be = m;
                k0 = a0;
                k1 = a1;
                k2 = a2;
                k3 = a3;
                k4 = a4;
            }
        }
        return be;
    }
private:
    int g = 0, w = 0, h = 0, hd = 0, tl = 0;
    bool t = true;
    int nx(int c, int k) const {
        int x = c % w + Move::DX[k];
        int y = c / w + Move::DY[k];
        if (t) {
            return (y + h) % h * w + (x + w) % w;
        }
        return (x >= 0 && x < w && y >= 0 && y < h) ? y * w + x : -1;
    }
    int ds(int a, int c) const {
        int i = abs(a % w - c % w);
        int j = abs(a / w - c / w);
        return t ? min(i, w - i) + min(j, h - j) : i + j;
    }
    bool bl(const Perception& p, int c) const {
        return c < 0 || p.marks[c] == g;
    }
    int rm(const Perception& p, int st, int cp) const {
        const Scratch& mk = p.marks;
        if (bl(p, st)) {
            return 0;
        }
        int mv = p.newMark();
        mk[st] = mv;
        const Scratch& q = p.queue;
        q[0] = st;
        int n = 1;
        int i = 0;
        while (i < n) {
            int c = q[i++];
            if (i % 64 == 0 && p.nanosLeft() < 50000) {
                return n;
            }
            for (int k = 0; k < 4; k++) {
                int b = nx(c, k);
                if (!bl(p, b) && mk[b] != mv) {
                    mk[b] = mv;
                    q[n++] = b;
                    if (n > cp) {
                        return cp;
                    }
                }
            }
        }
        return n;
    }
};
