// Perception::foodRivalDistance for every snake at once: per food, the nearest head (and its owner) and the nearest
// head of anyone else, in Manhattan moves (the shorter way round while toroidal). One foods x snakes pass per turn
// and board mode instead of one per snake (as the Kotlin arena's FoodRace.kt).
#pragma once

#include <vector>

#include "point_grid.h"
#include "snake_api.h"

namespace sbr {

class FoodRace {
public:
    // heads: cells of the heads, headIds: whose they are, first n of them. index, when it holds exactly those heads,
    // answers each food without scanning them all (the same numbers).
    void compute(int w, int h, bool toroidal, const std::vector<int>& foods, const int* heads, const int* headIds,
                 int n, const PointGrid* index = nullptr, PointGrid::Visits* visits = nullptr);

    void attach(sapi::Perception& p) const;

    std::vector<int> best, owner, second;

private:
    std::vector<int> hx_, hy_, ids_;
};

}  // namespace sbr
