#include "point_grid.h"

#include <algorithm>
#include <climits>
#include <cmath>

namespace sbr {

PointGrid::PointGrid(int w, int h, int expected) : w_(w), h_(h), side_(bucketSide(w, h, expected)) {
    nbx_ = side_ > 0 ? w / side_ : 1;
    nby_ = side_ > 0 ? h / side_ : 1;
    start_.assign(size_t(nbx_ * nby_ + 1), 0);
    fill_.assign(size_t(nbx_ * nby_), 0);
}

int PointGrid::bucketSide(int w, int h, int points) {
    int g = w, b = h;
    while (b != 0) {
        int t = g % b;
        g = b;
        b = t;
    }
    double target = std::sqrt(double(w) * h / std::max(1, points));
    int best = 0;
    for (int d = 4; d <= g; d++) {
        if (g % d == 0 && (best == 0 || std::abs(d - target) < std::abs(best - target))) best = d;
    }
    return best;
}

void PointGrid::build(int n, const int* x, const int* y, const int* id) {
    if (!enabled()) return;
    if (int(px_.size()) < n) {
        px_.resize(size_t(n));
        py_.resize(size_t(n));
        ids_.resize(size_t(n));
        bucketOf_.resize(size_t(n));
    }
    std::fill(start_.begin(), start_.end(), 0);
    for (int k = 0; k < n; k++) {
        int b = (y[k] / side_) * nbx_ + x[k] / side_;
        bucketOf_[size_t(k)] = b;
        start_[size_t(b + 1)]++;
    }
    for (int b = 0; b < nbx_ * nby_; b++) start_[size_t(b + 1)] += start_[size_t(b)];
    std::copy(start_.begin(), start_.begin() + nbx_ * nby_, fill_.begin());
    for (int k = 0; k < n; k++) {
        int at = fill_[size_t(bucketOf_[size_t(k)])]++;
        px_[size_t(at)] = x[k];
        py_[size_t(at)] = y[k];
        ids_[size_t(at)] = id[k];
    }
}

template <class Stop, class Visit>
void PointGrid::search(int x, int y, bool tor, Visits& v, Stop stop, Visit visit) const {
    int bx = x / side_;
    int by = y / side_;
    int rings = std::max(nbx_, nby_);
    v.next();
    for (int r = 0; r <= rings; r++) {
        if (stop(r == 0 ? 0 : (r - 1) * side_ + 1)) return;
        for (int oy = -r; oy <= r; oy++) {
            int cy = by + oy;
            if (tor) cy = floorMod(cy, nby_);
            else if (cy < 0 || cy >= nby_) continue;
            bool edge = oy == -r || oy == r;
            int ox = -r;
            while (ox <= r) {
                int cx = bx + ox;
                bool inside;
                if (tor) {
                    cx = floorMod(cx, nbx_);
                    inside = true;
                } else {
                    inside = cx >= 0 && cx < nbx_;
                }
                if (inside) {
                    int b = cy * nbx_ + cx;
                    if (v.first(b)) visit(start_[size_t(b)], start_[size_t(b + 1)]);
                }
                // inner rows of a ring hold only its two ends
                ox = (edge || ox == r) ? ox + 1 : r;
            }
        }
    }
}

int PointGrid::nearest(int x, int y, bool tor, Visits& v) const {
    int64_t bestD = INT64_MAX;
    int best = -1;
    search(
        x, y, tor, v, [&](int lb) { return best >= 0 && int64_t(lb) * lb > bestD; },
        [&](int from, int to) {
            for (int k = from; k < to; k++) {
                int64_t d = dist2(w_, h_, x, y, px_[size_t(k)], py_[size_t(k)], tor);
                if (d < bestD || (d == bestD && ids_[size_t(k)] < best)) {
                    bestD = d;
                    best = ids_[size_t(k)];
                }
            }
        });
    return best;
}

bool PointGrid::anyWithin(int x, int y, int64_t d, bool tor, int exclude, Visits& v) const {
    bool found = false;
    search(
        x, y, tor, v, [&](int lb) { return found || int64_t(lb) * lb > d; },
        [&](int from, int to) {
            if (found) return;
            for (int k = from; k < to; k++) {
                if (ids_[size_t(k)] != exclude && dist2(w_, h_, x, y, px_[size_t(k)], py_[size_t(k)], tor) <= d) {
                    found = true;
                    return;
                }
            }
        });
    return found;
}

void PointGrid::race(int x, int y, bool tor, Visits& v, int* out) const {
    int b = INT_MAX, s = INT_MAX, o = -1;
    search(
        x, y, tor, v, [&](int lb) { return s != INT_MAX && lb > s; },
        [&](int from, int to) {
            for (int k = from; k < to; k++) {
                int dx = px_[size_t(k)] > x ? px_[size_t(k)] - x : x - px_[size_t(k)];
                int dy = py_[size_t(k)] > y ? py_[size_t(k)] - y : y - py_[size_t(k)];
                if (tor) {
                    if (w_ - dx < dx) dx = w_ - dx;
                    if (h_ - dy < dy) dy = h_ - dy;
                }
                int d = dx + dy;
                int i = ids_[size_t(k)];
                if (d < b || (d == b && i < o)) {
                    s = b;
                    b = d;
                    o = i;
                } else if (d < s) {
                    s = d;
                }
            }
        });
    out[0] = b;
    out[1] = o;
    out[2] = s;
}

}  // namespace sbr
