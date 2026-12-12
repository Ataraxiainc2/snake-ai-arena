// A snake and the tactic it plays.
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "body.h"
#include "rules.h"
#include "sbr_bundle.h"
#include "snake_api.h"

namespace sbr {

// A loaded tactic (one file): how to run it, and its size for the ranking.
struct TacticEntry {
    std::string name;
    std::string file;
    int chars = 0;
    const SbrTactic* impl = nullptr;  // from a bundle; null: the file failed to load
    bool reference = false;           // an organizer's port: plays, but takes no part in the code-size factor
    double codeFactor = 1.0;
    int reloads = 0;
};

enum class Kind { TACTIC, DQN, HUMAN };

using Milestones = std::vector<std::pair<int, int64_t>>;  // score -> turns into the life, in the order reached

// One life.
struct Life {
    int64_t startTurn, endTurn;
    int score, length, foods;
    std::string cause;
    std::string killer;  // empty: none
    int deathX, deathY;
    Milestones turnsToScore;
};

struct Snake {
    Snake(int id, std::string name, Kind kind, TacticEntry* entry)
        : id(id), name(std::move(name)), kind(kind), entry(entry) {}
    Snake(const Snake&) = delete;

    int id;
    std::string name;
    Kind kind;
    TacticEntry* entry;
    Body body;

    int hx = 0, hy = 0;  // the head; outside the board only on the turn the snake dies against a wall
    int dir = 0;
    int score = 0;
    int maxScore = 0;
    int episodeBest = 0;  // best score in this episode, over every life in it
    int gameBest = 0;     // best score in this game
    bool alive = true;
    int lastTail = 0;
    bool ateThisTick = false;
    std::string deathCode;  // empty: alive or reset
    std::string killer;
    bool warning = false;
    int64_t warningEnd = 0;
    bool selfOn = false;
    // A rule that starts after a warning: the walls (from 200 points) and the rivals' bodies (from the match's score).
    struct RuleClock {
        bool warning = false, on = false;
        int64_t end = 0;
    };
    RuleClock walls, rivals;
    int turnsWithoutFood = 0;
    double lastReward = 0;
    bool diedLastStep = false;
    int64_t flashUntil = 0;

    // learning
    double epsilon = 1.0;
    int64_t steps = 0;
    float prevState[Rules::STATE_SIZE] = {};
    float nextState[Rules::STATE_SIZE] = {};
    int prevHead = 0, prevHx = 0, prevHy = 0, prevAction = 0;
    int targetX = 0, targetY = 0;

    // tactic
    void* tactic = nullptr;
    const SbrTactic* tacticImpl = nullptr;
    sapi::Perception perception;
    std::vector<int> bodyArr;
    int chosen = 0;
    int64_t decisionNanos = 0;
    int fault = 0;           // sapi::detail::Fault of the last call
    int64_t fuelUsed = 0;    // of the last call

    // telemetry
    int64_t decCount = 0;
    double decSumMs = 0, decMaxMs = 0;
    int64_t decOver = 0;
    static constexpr int RECENT = 8192;
    std::vector<float> recentMs = std::vector<float>(RECENT);
    int64_t recentN = 0;
    int64_t timeouts = 0, exceptions = 0, invalid = 0;
    int64_t fuelSum = 0, fuelMax = 0;
    std::string firstError;
    std::vector<Life> lives;
    int64_t lifeStartTurn = 0;
    int lifeFoods = 0;
    Milestones milestones;
    int64_t foodsEaten = 0;

    int bestScore() const { return std::max(maxScore, score); }
    double codeFactor() const { return entry ? entry->codeFactor : 1.0; }
    double rankingScore() const { return bestScore() * codeFactor(); }

    bool hasMilestone(int m) const {
        for (auto& p : milestones)
            if (p.first == m) return true;
        return false;
    }

    void recordDecision(double ms, bool overBudget) {
        decCount++;
        decSumMs += ms;
        if (ms > decMaxMs) decMaxMs = ms;
        if (overBudget) decOver++;
        recentMs[size_t(recentN % RECENT)] = float(ms);
        recentN++;
    }

    // p99 of the recent decision times; negative when none.
    double p99Ms() const {
        int n = int(std::min<int64_t>(recentN, RECENT));
        if (n == 0) return -1;
        std::vector<float> v(recentMs.begin(), recentMs.begin() + n);
        std::sort(v.begin(), v.end());
        return v[size_t(0.99 * (n - 1))];
    }
};

}  // namespace sbr
