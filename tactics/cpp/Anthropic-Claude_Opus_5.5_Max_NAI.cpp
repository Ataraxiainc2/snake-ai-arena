#include "snake_api.h"
using namespace sapi;
class Tactic : public SnakeTactic {
public:
	int decide(const Perception& p) override {
		w = p.width;
		h = p.height;
		t = p.toroidal;
		el = p.enemyCollision;
		const View<int>& b = p.myBody;
		const View<int>& F = p.foods;
		hd = b[0];
		n = p.selfCollision || p.selfCollisionWarning ? b.size() : 0;
		int tl = b.last(), be = p.validMoves[0], k0 = -1, k1 = 0, k2 = 0, T = n * 3 / 2 + 16;
		g = p.newMark();
		bs = p.newMark();
		for (int i = 0; i < n; i++) {
			p.newMark();
		}
		if (p.newMark() < bs) return decide(p);
		for (int i = 0; el && i < p.enemies.size(); i++) {
			for (int k = 0; k < 4; k++) {
				int x = nx(p.enemies[i].body[0], k);
				if (x >= 0) p.marks[x] = g;
			}
		}
		fh.assign(w + h + 2, 0);
		for (int f : F) {
			fh[ds(hd, f)]++;
		}
		for (int i = 1; i < fh.size(); i++) {
			fh[i] += fh[i - 1];
		}
		bool hu = p.turnsWithoutFood > p.starvationTurns*800/1500;
		for (int m : p.validMoves) {
			if (k0 >= 0 && p.nanosLeft() <= 0) break;
			int c = nx(hd, m), a0 = room(p, b, m, 2 * n + 150), a1 = INT_MAX_VALUE, a2 = hu ? 0 : -ds(c, tl);
			a0 = min(a0, T + (a0 - T) / 16);
			for (int i = 0; i < F.size(); i++) {
				int f = F[i], r = p.foodRivalDistance(i), e = p.marks[f] >= s ? p.marks[f] - s : max(dd + 1, ds(c, f) + 1);
				a1 = min(a1, hu ? e : (el && r < 8 ? e + 800000 : (r < e ? 3 * e - 2 * r + 8 : e)));
			}
			if (a0 > k0 || (a0 == k0 && (a1 < k1 || (a1 == k1 && a2 > k2)))) {
				be = m;
				k0 = a0;
				k1 = a1;
				k2 = a2;
			}
		}
		for (int m : p.validMoves) {
			int c = nx(hd, m);
			if (k0 < 1 && c >= 0 && (p.bodies[c] == 0 || (c == tl && !F.contains(c)))) return m;
		}
		return be;
	}
private:
	int w = 0, h = 0, hd = 0, n = 0, g = 0, bs = 0, s = 0, dd = 0;
	bool t = true, el = false;
	Vec<int> fh;
	int nx(int c, int k) const {
		int x = c % w + Move::DX[k], y = c / w + Move::DY[k];
		if (t) return (y + h) % h * w + (x + w) % w;
		return x >= 0 && x < w && y >= 0 && y < h ? y * w + x : -1;
	}
	int ds(int a, int c) const {
		int i = abs(a % w - c % w), j = abs(a / w - c / w);
		return t ? min(i, w - i) + min(j, h - j) : i + j;
	}
	int room(const Perception& p, const View<int>& b, int m, int cap) {
		const Scratch& o = p.marks;
		const Scratch& q = p.queue;
		for (int i = n - 1; i >= 0; i--) {
			if (o[b[i]] != g) o[b[i]] = bs + 1 + i;
		}
		s = p.newMark();
		o[hd] = s;
		q[0] = hd;
		int r = 1, k = 0, e = 0, f = 0;
		dd = -1;
		while (k < r) {
			if (k == e) {
				dd++;
				e = r;
				f = fh[min(dd + 1, fh.size() - 1)];
				if (p.newMark() < s) return 0;
			}
			int a = q[k++], x = a % w, y = a / w;
			for (int j = 0; j < 4; j++) {
				int u = x + Move::DX[j], z = y + Move::DY[j];
				if (t) {
					u = (u + w) % w;
					z = (z + h) % h;
				}
				int c = z * w + u;
				if (u < 0 || u >= w || z < 0 || z >= h || (dd == 0 && j != m) || o[c] >= s) {
					continue;
				}
				int i = o[c] - bs - 1;
				bool own = i >= 0 && i < n;
				if (o[c] == g || (own && dd < n - i + f) || (el && p.bodies[c] > (own ? 1 : 0))) {
					continue;
				}
				o[c] = s + dd + 1;
				q[r++] = c;
				if (r > cap) return cap;
			}
		}
		dd = 1 << 20;
		return r - 1;
	}
};
