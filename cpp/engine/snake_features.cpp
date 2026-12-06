#include "snake_features.h"

#include <algorithm>
#include <cstdint>

#include "arena.h"

namespace sbr {

Features::Features(Arena& a)
    : marks(size_t(a.cells)), queue(size_t(a.cells + 1)), a_(a), ownStamp_(size_t(a.cells)), ownCnt_(size_t(a.cells)),
      seen_(size_t(a.cells)), stack_(size_t(a.cells + 8)), foodVisits_(a.foodIndex), headVisits_(a.headIndex) {}

void Features::bind(Snake& snake, bool ate) {
    s_ = &snake;
    if (++stamp_ == 0x7fffffff) {
        std::fill(ownStamp_.begin(), ownStamp_.end(), 0);
        stamp_ = 1;
    }
    const Body& b = snake.body;
    for (int i = 0; i < b.size(); i++) {
        int c = b[i];
        if (c < 0) continue;
        if (ownStamp_[size_t(c)] != stamp_) {
            ownStamp_[size_t(c)] = stamp_;
            ownCnt_[size_t(c)] = 0;
        }
        ownCnt_[size_t(c)]++;
    }
    head_ = b.head();
    grownTail_ = ate ? b.tail() : NONE;
}

bool Features::othersInGrid(int c) const { return a_.distinct[size_t(c)] - (meInGrid(c) ? 1 : 0) > 0; }

void Features::target() {
    Snake& s = *s_;
    int w = a_.width;
    bool tor = s.score < Rules::WALL_COLLISION;
    const std::vector<int>& foods = a_.foods;
    int n = a_.foodCount();
    int best = -1;
    if (s.kind == Kind::DQN && n > 1 && a_.headIndex.enabled()) {
        // no rival as near as d: no other living head within d (PointGrid looks only near the food)
        int64_t bestD = INT64_MAX;
        for (int i = 0; i < n; i++) {
            int f = foods[size_t(i)];
            int fx = f % w, fy = f / w;
            int64_t d = a_.dist2(s.hx, s.hy, fx, fy, tor);
            if (d >= bestD) continue;
            if (!a_.headIndex.anyWithin(fx, fy, d, tor, s.id, headVisits_)) {
                bestD = d;
                best = f;
            }
        }
    } else if (s.kind == Kind::DQN && n > 1) {
        int64_t bestD = INT64_MAX;
        for (int i = 0; i < n; i++) {
            int f = foods[size_t(i)];
            int fx = f % w, fy = f / w;
            int64_t d = a_.dist2(s.hx, s.hy, fx, fy, tor);
            if (d >= bestD) continue;
            int64_t rival = INT64_MAX;
            for (auto& op : a_.snakes) {
                Snake& o = *op;
                if (&o == &s || !o.alive) continue;
                int64_t r = a_.dist2(o.hx, o.hy, fx, fy, tor);
                if (r < rival) {
                    rival = r;
                    if (r <= d) break;
                }
            }
            if (d < rival) {
                bestD = d;
                best = f;
            }
        }
    }
    if (best < 0 && a_.foodIndex.enabled()) {
        int i = a_.foodIndex.nearest(s.hx, s.hy, tor, foodVisits_);
        if (i >= 0) best = foods[size_t(i)];
    } else if (best < 0) {
        int64_t bestD = INT64_MAX;
        for (int i = 0; i < n; i++) {
            int f = foods[size_t(i)];
            int64_t d = a_.dist2(s.hx, s.hy, f % w, f / w, tor);
            if (d < bestD) {
                bestD = d;
                best = f;
            }
        }
    }
    targetX = best % w;
    targetY = best / w;
}

void Features::state(float* out, bool full) {
    Snake& s = *s_;
    int w = a_.width, h = a_.height;
    bool tor = s.score < Rules::WALL_COLLISION;
    int dx = Arena::shortestDelta(s.hx, targetX, w, tor);
    int dy = Arena::shortestDelta(s.hy, targetY, h, tor);
    out[0] = float(std::clamp(dx / std::max(1.0, w / 2.0), -1.0, 1.0));
    out[1] = float(std::clamp(dy / std::max(1.0, h / 2.0), -1.0, 1.0));
    out[2] = dy < 0 ? 1.f : 0.f;
    out[3] = dy > 0 ? 1.f : 0.f;
    out[4] = dx < 0 ? 1.f : 0.f;
    out[5] = dx > 0 ? 1.f : 0.f;
    for (int d = 0; d < 4; d++) out[6 + d] = float(danger(s.hx + Rules::DX[d], s.hy + Rules::DY[d]));
    for (int d = 0; d < 4; d++) out[10 + d] = s.dir == d ? 1.f : 0.f;
    out[14] = s.selfOn ? 1.f : (s.warning ? 0.5f : 0.f);
    out[15] = s.score >= Rules::WALL_COLLISION ? 1.f : 0.f;
    if (!full) return;
    int cap = s.kind == Kind::DQN ? Rules::FLOOD_CAP_DQN : Rules::FLOOD_CAP;
    int need = std::max(1, std::min(s.body.size() + 5, cap));
    for (int d = 0; d < 4; d++) {
        out[16 + d] = out[6 + d] >= 1.f
                          ? 0.f
                          : float(std::min(1.0, double(freeSpace(s.hx + Rules::DX[d], s.hy + Rules::DY[d], need)) / need));
    }
    out[20] = float(std::min(1.0, s.body.size() / 300.0));
    out[21] = s.score >= Rules::ENEMY_COLLISION ? 1.f : 0.f;
    out[22] = float(std::min(1.0, double(s.turnsWithoutFood) / Rules::STARVATION_TURNS));
}

double Features::danger(int x0, int y0) const {
    Snake& s = *s_;
    int x = x0, y = y0;
    if (x < 0 || x >= a_.width || y < 0 || y >= a_.height) {
        if (s.score >= Rules::WALL_COLLISION) return 1.0;
        x = floorMod(x, a_.width);
        y = floorMod(y, a_.height);
    }
    int c = y * a_.width + x;
    if (inNeckToTail(c)) {
        if (s.selfOn) return 1.0;
        if (s.warning || s.score >= 60) return 0.5;
    }
    if (s.score >= Rules::ENEMY_COLLISION && othersInGrid(c)) return 1.0;
    return 0.0;
}

bool Features::blocked(int c, bool avoidSelf, bool avoidEnemy, int tail) const {
    if (a_.distinct[size_t(c)] == 0) return false;
    if (avoidSelf && c != tail && meInGrid(c)) return true;
    return avoidEnemy && othersInGrid(c);
}

int Features::freeSpace(int x0, int y0, int cap) {
    Snake& s = *s_;
    int w = a_.width, h = a_.height;
    bool tor = s.score < Rules::WALL_COLLISION;
    bool avoidSelf = s.selfOn || s.warning || s.score >= 90;
    bool avoidEnemy = s.score >= Rules::ENEMY_COLLISION - 10;
    int tail = s.body.tail();
    int x = x0, y = y0;
    if (tor) {
        x = floorMod(x, w);
        y = floorMod(y, h);
    } else if (x < 0 || x >= w || y < 0 || y >= h) {
        return 0;
    }
    int start = y * w + x;
    if (blocked(start, avoidSelf, avoidEnemy, tail)) return 0;
    if (++seenStamp_ == 0x7fffffff) {
        std::fill(seen_.begin(), seen_.end(), 0);
        seenStamp_ = 1;
    }
    seen_[size_t(start)] = seenStamp_;
    int count = 1, sp = 0;
    stack_[size_t(sp++)] = start;
    while (sp > 0 && count < cap) {
        int c = stack_[size_t(--sp)];
        int cx = c % w, cy = c / w;
        for (int d = 0; d < 4; d++) {
            int nx = cx + Rules::DX[d], ny = cy + Rules::DY[d];
            if (tor) {
                if (nx < 0) nx += w; else if (nx >= w) nx -= w;
                if (ny < 0) ny += h; else if (ny >= h) ny -= h;
            } else if (nx < 0 || nx >= w || ny < 0 || ny >= h) {
                continue;
            }
            int n = ny * w + nx;
            if (seen_[size_t(n)] != seenStamp_ && !blocked(n, avoidSelf, avoidEnemy, tail)) {
                seen_[size_t(n)] = seenStamp_;
                count++;
                stack_[size_t(sp++)] = n;
            }
        }
    }
    return count;
}

}  // namespace sbr
