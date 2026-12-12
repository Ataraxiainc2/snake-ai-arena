#include "snake_api.h"
using namespace sapi;
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        w = p.width;
        h = p.height;
        tor = p.toroidal && !p.wallCollision;
        const View<int>& b = p.myBody;
        hd = b[0];
        int tl = b[b.size() - 1];
        bad = p.newMark();
        base = p.newMark();
        bool selfKills = p.selfCollision || p.selfCollisionWarning;
        len = selfKills ? b.size() : 0;
        for (int i = 0; i < len; i++) {
            p.newMark();
        }
        if (p.newMark() < base) {
            return decide(p);
        }
        bool enemiesKill = p.enemyCollision;
        const Scratch& mark = p.marks;
        if (enemiesKill) {
            for (const Enemy& e : p.enemies) {
                for (int c : e.body) {
                    mark[c] = bad;
                }
                for (int d = 0; d < 4; d++) {
                    int c = next(e.body[0], d);
                    if (c >= 0) {
                        mark[c] = bad;
                    }
                }
            }
        }
        mark[hd] = bad;
        bool hungry = p.turnsWithoutFood > p.starvationTurns*800/1500;
        bool starving = p.turnsWithoutFood > p.starvationTurns - 150;
        int target = tl;
        int bestFood = INT_MAX_VALUE;
        for (int i = 0; i < p.foods.size(); i++) {
            int f = p.foods[i];
            int d = dist(hd, f);
            int rival = p.foodRivalDistance(i);
            int price = hungry ? d :
                d + (enemiesKill && rival < 8 ? 800000 :
                    (rival < d ? 8 + 2 * (d - rival) : (rival == d ? 2 : 0)));
            if (price < bestFood) {
                bestFood = price;
                target = f;
            }
        }
        int cap = starving ? 1 : (hungry ? b.size() / 2 + 2 :
            b.size() * 2 + 180 + (enemiesKill ? 60 : 0));
        int enough = starving ? 1 : (hungry ? b.size() / 2 + 2 : b.size() * 5 / 4);
        int answer = p.validMoves[0];
        int k0 = -1;
        int k1 = -1;
        int k2 = -1;
        int k3 = INT_MIN_VALUE;
        int k4 = 2;
        for (int m : p.validMoves) {
            if (k0 >= 0 && p.nanosLeft() <= 0) {
                break;
            }
            int c = next(hd, m);
            bool eat = c >= 0 && p.foods.contains(c);
            grow = (p.previousReward == 15.0f ? 1 : 0) + (eat ? 1 : 0);
            int room = flood(p, b, c, cap, p.newMark());
            int a0 = min(room, enough);
            int a1 = starving ? (room > 0 ? 1 : 0) :
                (hungry ? (room >= enough ? 1 : 0) : room);
            int a2 = hungry || !eat ? 0 : 1;
            int a3 = c < 0 ? INT_MIN_VALUE : -dist(c, target);
            int a4 = m == p.myDirection ? 0 : 1;
            if (a0 > k0 ||
                (a0 == k0 &&
                 (a1 > k1 ||
                  (a1 == k1 &&
                   (a2 > k2 ||
                    (a2 == k2 &&
                     (a3 > k3 || (a3 == k3 && a4 < k4)))))))) {
                answer = m;
                k0 = a0;
                k1 = a1;
                k2 = a2;
                k3 = a3;
                k4 = a4;
            }
        }
        return answer;
    }
private:
    int w = 0, h = 0, hd = 0, bad = 0, base = 0, len = 0, grow = 0;
    bool tor = true;
    int next(int c, int d) const {
        int x = c % w + Move::DX[d];
        int y = c / w + Move::DY[d];
        if (tor) {
            return (y + h) % h * w + (x + w) % w;
        }
        return x >= 0 && x < w && y >= 0 && y < h ? y * w + x : -1;
    }
    int dist(int a, int b) const {
        int x = abs(a % w - b % w);
        int y = abs(a / w - b / w);
        return tor ? min(x, w - x) + min(y, h - y) : x + y;
    }
    bool free(const Perception& p, int c, int d) const {
        if (c < 0) {
            return false;
        }
        int v = p.marks[c];
        return v != bad &&
            (v <= base || v > base + len || d >= len + base + 1 - v + grow);
    }
    int flood(const Perception& p, const View<int>& b, int c, int cap, int stamp) const {
        const Scratch& mark = p.marks;
        const Scratch& q = p.queue;
        for (int i = len - 1; i >= 0; i--) {
            if (mark[b[i]] != bad) {
                mark[b[i]] = base + 1 + i;
            }
        }
        mark[hd] = bad;
        if (!free(p, c, 1)) {
            return 0;
        }
        mark[c] = stamp;
        q[0] = c;
        int n = 1;
        int at = 0;
        int d = 1;
        int end = 1;
        while (at < n) {
            if (at == end) {
                d++;
                end = n;
            }
            int a = q[at++];
            if ((at & 127) == 0 && p.nanosLeft() <= 0) {
                return n;
            }
            for (int m = 0; m < 4; m++) {
                int z = next(a, m);
                if (z >= 0 && mark[z] != stamp && free(p, z, d + 1)) {
                    mark[z] = stamp;
                    q[n++] = z;
                    if (n >= cap) {
                        return n;
                    }
                }
            }
        }
        return n;
    }
};
