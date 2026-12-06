// SNAKES.py's per-snake views of the board: the target food (get_target_food) and the 23-value state (get_state +
// planning_features), from the arena's collision grid (as the Kotlin arena's Features.kt). One per thread.
#pragma once

#include <vector>

#include "point_grid.h"

namespace sbr {

class Arena;
struct Snake;

class Features {
public:
    explicit Features(Arena& a);

    // Binds a snake: counts its cells. ate: it ate after the grid was built, so its last cell (the tail put back)
    // is not in the grid, as in SNAKES.py where the grid is rebuilt after the move and before eating.
    void bind(Snake& snake, bool ate);

    // get_target_food: the nearest food (first in list order on ties); DQN snakes prefer foods no rival is nearer.
    void target();

    // get_state toward (targetX, targetY) into out: the 16 classic values, then (if full) the planning ones.
    void state(float* out, bool full);

    int targetX = 0, targetY = 0;

    // Perception.marks / queue / newMark() of the tactics deciding on this thread.
    std::vector<int> marks, queue;
    int markCounter = 0;

private:
    int own(int c) const { return ownStamp_[size_t(c)] == stamp_ ? ownCnt_[size_t(c)] : 0; }
    bool inNeckToTail(int c) const { return own(c) - (c == head_ ? 1 : 0) > 0; }
    bool meInGrid(int c) const { return own(c) - (c == grownTail_ ? 1 : 0) > 0; }
    bool othersInGrid(int c) const;
    double danger(int x0, int y0) const;
    bool blocked(int c, bool avoidSelf, bool avoidEnemy, int tail) const;
    int freeSpace(int x0, int y0, int cap);

    static constexpr int NONE = -2147483647 - 1;

    Arena& a_;
    std::vector<int> ownStamp_, ownCnt_, seen_, stack_;
    int stamp_ = 0, seenStamp_ = 0;
    int grownTail_ = NONE, head_ = NONE;
    Snake* s_ = nullptr;
    PointGrid::Visits foodVisits_, headVisits_;
};

}  // namespace sbr
