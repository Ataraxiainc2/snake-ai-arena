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
    nf = p.foods.size();
    g = p.newMark();
    bs = p.newMark();
    for (int i = 0; i < ln; i++) {
      p.newMark();
    }
    fb = p.newMark();
    for (int j = 0; j < nf; j++) {
      p.newMark();
    }
    base = p.newMark();
    for (int i = 0; i < 3; i++) {
      p.newMark();
    }
    if (p.newMark() < g) {
      return decide(p);
    }
    g0 = p.previousReward == 15.0f ? 1 : 0;
    need = p.turnsWithoutFood > p.starvationTurns - 150 ? 1 : 2 * ln + 20 + (el ? 40 : 0);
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
    restore(p);
    for (int j = 0; j < nf; j++) {
      int f = p.foods[j];
      if (p.marks[f] != g) {
        p.marks[f] = fb + j;
      }
    }
    search(p);
    if (tgtMove >= 0 && roomOf(p, tgtMove, need) >= need) {
      return tgtMove;
    }
    int best = p.validMoves[0];
    int bestV = INT_MIN_VALUE;
    for (int m : p.validMoves) {
      if (bestV > INT_MIN_VALUE && p.nanosLeft() <= 0) {
        break;
      }
      int c = nx(hd, m);
      if (c >= 0) {
        int v = (roomOf(p, m, need) * 2 + (p.foods.contains(c) ? 1 : 0)) * 1024 - dist(c, tgtCell);
        if (v > bestV) {
          bestV = v;
          best = m;
        }
      }
    }
    return best;
  }
private:
  int w = 0, h = 0, hd = 0, ln = 0, nf = 0, g = 0, bs = 0, fb = 0, base = 0, gr = 0, g0 = 0, need = 0;
  int bestKey = 0, tgtMove = -1, tgtCell = 0;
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
  int price(int s, int r) const {
    return r > s ? s : (r == s ? s + 2 : s + 8 + 2 * (s - r));
  }
  void take(const Perception& p, int c, int st, int tag) {
    int j = p.marks[c] - fb;
    if (j >= 0 && j < nf) {
      int v = price(st, p.foodRivalDistance(j));
      if (v < bestKey) {
        bestKey = v;
        tgtCell = c;
        tgtMove = tag;
      }
    }
    p.marks[c] = base + tag;
  }
  void search(const Perception& p) {
    const Scratch& o = p.marks;
    const Scratch& q = p.queue;
    bestKey = INT_MAX_VALUE;
    tgtMove = -1;
    tgtCell = p.myBody[ln - 1];
    gr = g0 + 1;
    int n = 0;
    for (int m : p.validMoves) {
      int c = nx(hd, m);
      if (c >= 0 && o[c] < base && ok(p, c, 1)) {
        take(p, c, 1, m);
        q[n++] = c;
      }
    }
    int k = 0;
    int e = n;
    int d = 1;
    while (k < n && n < 800 && d < bestKey) {
      if (k == e) {
        d++;
        e = n;
      }
      int a = q[k++];
      for (int m = 0; m < 4; m++) {
        int x = nx(a, m);
        if (x >= 0 && o[x] < base && ok(p, x, d + 1)) {
          take(p, x, d + 1, o[a] - base);
          q[n++] = x;
        }
      }
    }
  }
  int roomOf(const Perception& p, int m, int cap) {
    int c = nx(hd, m);
    if (c < 0) {
      return 0;
    }
    gr = g0 + (p.foods.contains(c) ? 1 : 0) + (sd ? 1 : 0);
    restore(p);
    if (!ok(p, c, 1)) {
      return 0;
    }
    const Scratch& o = p.marks;
    const Scratch& q = p.queue;
    int s = p.newMark();
    o[c] = s;
    q[0] = c;
    int n = 1;
    int k = 0;
    int d = 1;
    int e = 1;
    while (k < n) {
      if (k == e) {
        d++;
        e = n;
      }
      int a = q[k++];
      for (int j = 0; j < 4; j++) {
        int x = nx(a, j);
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
  void restore(const Perception& p) const {
    const View<int>& b = p.myBody;
    for (int i = 0; i < ln; i++) {
      if (p.marks[b[i]] != g) {
        p.marks[b[i]] = bs + 1 + i;
      }
    }
    p.marks[hd] = g;
  }
};
