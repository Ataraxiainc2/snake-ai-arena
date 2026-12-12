#include "snake_features.h"

#include <algorithm>
#include <cstdlib>
#include <cstdint>

#include "arena.h"

namespace sbr {

Features::Features(Arena& a)
    : marks(size_t(a.cells)), queue(size_t(a.cells + 1)), a_(a), ownStamp_(size_t(a.cells)), ownCnt_(size_t(a.cells)),
      ownIdx_(size_t(a.cells)), seen_(size_t(a.cells)), stack_(size_t(a.cells + 8)), foodVisits_(a.foodIndex), headVisits_(a.headIndex) {}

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
            ownIdx_[size_t(c)] = i;  // the segment nearest the head: the last to leave the cell
        }
        ownCnt_[size_t(c)]++;
    }
    head_ = b.head();
    len_ = b.size();
    grownTail_ = ate ? b.tail() : NONE;
}

bool Features::othersInGrid(int c) const { return a_.distinct[size_t(c)] - (meInGrid(c) ? 1 : 0) > 0; }

void Features::target() {
    Snake& s = *s_;
    int w = a_.width;
    bool tor = !s.walls.on;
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
    bool tor = !s.walls.on;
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
    out[15] = s.walls.on ? 1.f : (s.walls.warning ? 0.5f : 0.f);
    if (!full) return;
    int cap = s.kind == Kind::DQN ? Rules::FLOOD_CAP_DQN : Rules::FLOOD_CAP;
    int need = std::max(1, std::min(s.body.size() + 5, cap));
    for (int d = 0; d < 4; d++) {
        out[16 + d] = out[6 + d] >= 1.f
                          ? 0.f
                          : float(std::min(1.0, double(freeSpace(s.hx + Rules::DX[d], s.hy + Rules::DY[d], need)) / need));
    }
    out[20] = float(std::min(1.0, s.body.size() / 300.0));
    out[21] = s.rivals.on ? 1.f : (s.rivals.warning ? 0.5f : 0.f);
    out[22] = float(std::min(1.0, double(s.turnsWithoutFood) / std::max(1, a_.cfg.starvationTurns)));
    // The view: each cell around the head, rows top down: 1 what kills there when reached (a wall, a rival's body,
    // the own body still there by then; 0.5 the own body before it kills), -1 a food, 0 free.
    float* v = out + Rules::BASE_STATE;
    bool walls = s.walls.on;
    float self = s.selfOn ? 1.f : (s.warning || a_.nearSelfRule(s.score, 60) ? 0.5f : 0.f);
    bool rivals = s.rivals.on;
    constexpr int R = Rules::VIEW_RADIUS;
    int i = 0;
    for (int dy = -R; dy <= R; dy++) {
        for (int dx = -R; dx <= R; dx++, i++) {
            int x = s.hx + dx, y = s.hy + dy;
            if (x < 0 || x >= w || y < 0 || y >= h) {
                if (walls) {
                    v[i] = 1.f;
                    continue;
                }
                x = floorMod(x, w);
                y = floorMod(y, h);
            }
            int c = y * w + x;
            float val = 0.f;
            if (a_.distinct[size_t(c)] > 0) {
                if (rivals && othersInGrid(c)) val = 1.f;
                else if (self > 0.f && (dx || dy) && meInGrid(c) && std::abs(dx) + std::abs(dy) < leavesIn(c))
                    val = self;
            }
            if (val == 0.f && a_.foodAt(c)) val = -1.f;
            v[i] = val;
        }
    }
}

double Features::danger(int x0, int y0) const {
    Snake& s = *s_;
    int x = x0, y = y0;
    if (x < 0 || x >= a_.width || y < 0 || y >= a_.height) {
        if (s.walls.on) return 1.0;
        if (s.walls.warning) return 0.5;
        x = floorMod(x, a_.width);
        y = floorMod(y, a_.height);
    }
    int c = y * a_.width + x;
    if (inNeckToTail(c)) {
        if (s.selfOn) return 1.0;
        if (s.warning || a_.nearSelfRule(s.score, 60)) return 0.5;
    }
    if (s.rivals.on && othersInGrid(c)) return 1.0;
    if (s.rivals.warning && othersInGrid(c)) return 0.5;
    return 0.0;
}

// Whether c stops a walk that reaches it in steps moves: a rival's body, or the own body still there by then.
bool Features::blocked(int c, int steps, bool avoidSelf, bool avoidEnemy) const {
    if (a_.distinct[size_t(c)] == 0) return false;
    if (avoidSelf && meInGrid(c) && steps < leavesIn(c)) return true;
    return avoidEnemy && othersInGrid(c);
}

// The cells reachable from (x0, y0), up to cap, walking outward in order of distance: the own body opens as its
// tail moves on.
int Features::freeSpace(int x0, int y0, int cap) {
    Snake& s = *s_;
    int w = a_.width, h = a_.height;
    bool tor = !s.walls.on;
    bool avoidSelf = s.selfOn || s.warning || a_.nearSelfRule(s.score, 90);
    bool avoidEnemy = s.rivals.on || s.rivals.warning || a_.rivalsKill(s.score + 10);
    int x = x0, y = y0;
    if (tor) {
        x = floorMod(x, w);
        y = floorMod(y, h);
    } else if (x < 0 || x >= w || y < 0 || y >= h) {
        return 0;
    }
    int start = y * w + x;
    if (blocked(start, 1, avoidSelf, avoidEnemy)) return 0;
    if (++seenStamp_ == 0x7fffffff) {
        std::fill(seen_.begin(), seen_.end(), 0);
        seenStamp_ = 1;
    }
    seen_[size_t(start)] = seenStamp_;
    int count = 1, k = 0, steps = 1, levelEnd = 1;
    stack_[0] = start;
    while (k < count && count < cap) {
        if (k == levelEnd) {
            steps++;
            levelEnd = count;
        }
        int c = stack_[size_t(k++)];
        int cx = c % w, cy = c / w;
        for (int d = 0; d < 4 && count < cap; d++) {
            int nx = cx + Rules::DX[d], ny = cy + Rules::DY[d];
            if (tor) {
                if (nx < 0) nx += w; else if (nx >= w) nx -= w;
                if (ny < 0) ny += h; else if (ny >= h) ny -= h;
            } else if (nx < 0 || nx >= w || ny < 0 || ny >= h) {
                continue;
            }
            int n = ny * w + nx;
            if (seen_[size_t(n)] != seenStamp_ && !blocked(n, steps + 1, avoidSelf, avoidEnemy)) {
                seen_[size_t(n)] = seenStamp_;
                stack_[size_t(count++)] = n;
            }
        }
    }
    return count;
}

}  // namespace sbr
