#include "food_race.h"

#include <climits>

#include "api_access.h"

namespace sbr {

void FoodRace::compute(int w, int h, bool toroidal, const std::vector<int>& foods, const int* heads,
                       const int* headIds, int n, const PointGrid* index, PointGrid::Visits* visits) {
    int f = int(foods.size());
    if (int(best.size()) != f) {
        best.assign(size_t(f), 0);
        owner.assign(size_t(f), 0);
        second.assign(size_t(f), 0);
    }
    if (index && visits && index->enabled()) {
        int one[3];
        for (int i = 0; i < f; i++) {
            index->race(foods[size_t(i)] % w, foods[size_t(i)] / w, toroidal, *visits, one);
            best[size_t(i)] = one[0];
            owner[size_t(i)] = one[1];
            second[size_t(i)] = one[2];
        }
        return;
    }
    if (int(hx_.size()) < n) {
        hx_.resize(size_t(n));
        hy_.resize(size_t(n));
        ids_.resize(size_t(n));
    }
    for (int k = 0; k < n; k++) {
        hx_[size_t(k)] = heads[k] % w;
        hy_[size_t(k)] = heads[k] / w;
        ids_[size_t(k)] = headIds[k];
    }
    for (int i = 0; i < f; i++) {
        int fx = foods[size_t(i)] % w;
        int fy = foods[size_t(i)] / w;
        int b = INT_MAX, s = INT_MAX, o = -1;
        for (int k = 0; k < n; k++) {
            int dx = hx_[size_t(k)] > fx ? hx_[size_t(k)] - fx : fx - hx_[size_t(k)];
            int dy = hy_[size_t(k)] > fy ? hy_[size_t(k)] - fy : fy - hy_[size_t(k)];
            if (toroidal) {
                if (w - dx < dx) dx = w - dx;
                if (h - dy < dy) dy = h - dy;
            }
            int d = dx + dy;
            if (d < b) {
                s = b;
                b = d;
                o = ids_[size_t(k)];
            } else if (d < s) {
                s = d;
            }
        }
        best[size_t(i)] = b;
        owner[size_t(i)] = o;
        second[size_t(i)] = s;
    }
}

void FoodRace::attach(sapi::Perception& p) const {
    sapi::detail::Access::rivals(p, best.data(), owner.data(), second.data());
}

}  // namespace sbr
