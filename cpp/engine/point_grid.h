// Points of the board (foods, heads) sorted into square buckets, for exact "nearest" questions without looking at
// every point (as the Kotlin arena's PointGrid.kt). The bucket side divides both board sides, so every bucket is
// whole, and a bucket first reached r rings away from the one holding (x, y) is at least (r - 1) * side + 1 cells
// away along one axis (the shorter way round while toroidal). Each search walks the rings outward and stops at the
// first one that cannot hold anything as near as what it already found, so its answer is the full scan's, ties
// included (the lowest id wins). Boards whose sides share no divisor from 4 up keep the full scans (enabled false).
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace sbr {

// Squared distance, the shorter way round while toroidal (Arena.dist2).
inline int64_t dist2(int w, int h, int x0, int y0, int x1, int y1, bool toroidal) {
    int dx = std::abs(x1 - x0);
    int dy = std::abs(y1 - y0);
    if (toroidal) {
        dx = std::min(dx, std::min(std::abs(x1 - x0 + w), std::abs(x1 - x0 - w)));
        dy = std::min(dy, std::min(std::abs(y1 - y0 + h), std::abs(y1 - y0 - h)));
    }
    return int64_t(dx) * dx + int64_t(dy) * dy;
}

inline int floorMod(int v, int m) {
    int r = v % m;
    return (r != 0 && ((r < 0) != (m < 0))) ? r + m : r;
}

class PointGrid {
public:
    PointGrid(int w, int h, int expected);

    // Per-thread memory of the buckets a search already looked at.
    class Visits {
    public:
        explicit Visits(const PointGrid& g) : marks_(size_t(g.nbx_ * g.nby_)) {}
        void next() {
            if (++stamp_ == 0x7fffffff) {
                std::fill(marks_.begin(), marks_.end(), 0);
                stamp_ = 1;
            }
        }
        bool first(int b) {
            if (marks_[size_t(b)] == stamp_) return false;
            marks_[size_t(b)] = stamp_;
            return true;
        }

    private:
        std::vector<int> marks_;
        int stamp_ = 0;
    };

    bool enabled() const { return side_ > 0; }

    // The n points (x[k], y[k]) inside the board, each with its id (a food's list index, a snake's id).
    void build(int n, const int* x, const int* y, const int* id);

    // The id of the point nearest (x, y) by dist2, the lowest id on ties; -1 when there is none.
    int nearest(int x, int y, bool tor, Visits& v) const;

    // Whether a point other than exclude's lies at dist2 at most d from (x, y).
    bool anyWithin(int x, int y, int64_t d, bool tor, int exclude, Visits& v) const;

    // The nearest point in Manhattan moves, its id (lowest on ties) and the second nearest distance into out[0..2];
    // INT_MAX, -1, INT_MAX when there are no points.
    void race(int x, int y, bool tor, Visits& v, int* out) const;

private:
    template <class Stop, class Visit> void search(int x, int y, bool tor, Visits& v, Stop stop, Visit visit) const;
    static int bucketSide(int w, int h, int points);

    int w_, h_, side_, nbx_, nby_;
    std::vector<int> start_, fill_, px_, py_, ids_, bucketOf_;
};

}  // namespace sbr
