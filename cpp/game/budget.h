// How much thinking each tactic gets per turn on this device. The rules' fuel (Rules::budgetFuel) was measured on a
// PC; a phone is slower or faster, has 8 cores and heats up. So before a match the game measures how much fuel this
// device burns per millisecond with the match's own tactics, board and threads (all cores together), and gives each
// call the fuel that fills SHARE of a turn's time. Heat and a low battery shrink it. A tournament fixes it instead.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "gamdroid.h"
#include "snake.h"

namespace game {

struct Budget {
    bool locked = false;      // the rules' (or a tournament's) fuel, the same on every device
    int tactics = 0;          // tactic snakes sharing the turn
    int64_t perCall = 0;      // fuel per decide() call now
    int64_t rule = 0;         // the rules' fuel for this many snakes
    double fuelPerMs = 0;     // measured: fuel this device burns per ms, all its threads together; 0 = not measured
    int64_t callNanos = 0;    // the time perCall stands for on one of the device's threads (the tactics' nanosLeft())
    double turnMs = 0;        // a turn's time at the match's speed
    double heat = 1, battery = 1;  // factors applied (1 = none)
    int thermal = -1;         // Android's thermal status (0 none ... 6 shutdown); -1 unknown
    float headroom = -1;      // Android's thermal headroom (1 = throttling); -1 unknown
    int level = -1;           // battery %, -1 unknown
    bool charging = false;
    int threads = 1;
    int64_t lowest = 0, highest = 0;  // over the match

    // One line for the reports: "312,000 fuel per call (this phone: 41,000/ms, 8 threads; heat x0.6)".
    std::string describe() const;
    // Short, for the HUD corner.
    std::string brief() const;
};

// What the match plays: a calibration needs the same tactics, board, threads and snake count.
struct BudgetPlan {
    std::vector<sbr::TacticEntry*> tactics;
    int width = 195, height = 90, snakes = 10, threads = 1, turnsPerSecond = 15;
    int64_t lockedFuel = 0;  // > 0: a tournament's fuel; with `locked`, 0 = the rules'
    bool locked = false;
    std::string bundleSha;  // part of the cache key
};

// Measures fuel per ms by playing the match's tactics alone on a hidden board for about MEASURE_MS (after a warm-up),
// at unlimited fuel. Blocking: run it off the frame thread. The result is kept for the launch, by plan.
double measureFuelPerMs(const BudgetPlan& plan);

// The budget for the plan now: the measured rate (or the rules' when fixed / nothing to measure), capped by heat and
// battery as the host reports them.
Budget budgetFor(const BudgetPlan& plan, double fuelPerMs, const gd_host* host);

// The same budget re-evaluated for the device's heat and battery now (keeps the measured rate).
void refresh(Budget& b, const gd_host* host);

}  // namespace game
