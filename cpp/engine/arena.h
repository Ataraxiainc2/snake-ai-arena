// The game, in cells. One tick:
// every snake chooses (tactics in parallel: they only read the turn's state), all move (wrap while the score before
// the move is below 200), the collision grid is rebuilt, then in list order each snake eats (first food in list
// order on its head; ties go to the first snake) and is checked for death with its score after eating; rewards;
// finally the dead drop food on every 2nd cell and respawn. Food and respawn positions come from a Mersenne
// Twister with the same calls in the same order, so a game depends only on its seed and its tactics.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "snake_features.h"
#include "food_race.h"
#include "point_grid.h"
#include "py_random.h"
#include "rules.h"
#include "snake.h"
#include "state_io.h"
#include "workers.h"

namespace sbr {

class Brain;

// A moment worth showing: kind is rule100, warn100, walls, rivals, ten (detail = turns) or died (detail = cause).
struct GameEvent {
    int snake;
    std::string kind, detail;
    int64_t turn;
};

// After a death: back on the board at once, out until the next episode (the episode ends when one
// snake is left), or back only while fewer than half the snakes have fallen in this episode (then out).
enum Comeback { COMEBACK_ALWAYS, COMEBACK_NEVER, COMEBACK_AUTO };

struct ArenaConfig {
    int width = 195, height = 90, snakes = 10, foods = 8;
    int64_t seed = 1;
    int humans = 0;            // human players, the first snakes (0 to Rules::MAX_HUMANS)
    int64_t budgetNanos = 0;   // per-call time the fuel stands for (nanosLeft, statistics); 0 = Rules::budgetNanos(snakes)
    int64_t fuel = 0;          // per-call fuel; 0 = Rules::budgetFuel(snakes), < 0 = unlimited
    int64_t memoryPerTactic = Rules::MEMORY_PER_TACTIC;
    int threads = 1;           // threads that run the tactics' decide() calls (the rest of the tick is serial)
    bool fullState = false;    // compute the 7 planning values for tactics too even without learners
    int rivalsKillAt = Rules::ENEMY_COLLISION;  // the score from which touching another snake kills (NEVER: never)
    int selfAt = Rules::SELF_COLLISION;         // the score from which the own body kills (NEVER: never)
    int wallsAt = Rules::WALL_COLLISION;        // the score from which the walls kill and the board stops wrapping
    int warningTurns = Rules::RULE_WARNING_TURNS;  // turns between reaching a rule's score and the rule applying
    int starvationTurns = Rules::STARVATION_TURNS;
    int comeback = COMEBACK_ALWAYS;
    std::vector<std::string> dqnNames;  // the learners' names, the first ones first (empty: Rules::PHILOSOPHERS' order)
    std::function<int64_t()> callClock;  // times each call (statistics only); default steady_clock
};

// A save state's board, between two turns: what each snake is and has done, the food, the turn and the random
// stream. What a turn computes again (the grids, the tactics' views) is not kept, nor the tactics' own memory: a
// restored tactic starts fresh from the board it finds.
struct SavedSnake {
    std::string name;
    int kind = 0;
    std::vector<int> body;
    int hx = 0, hy = 0, dir = 0, score = 0, maxScore = 0, episodeBest = 0, gameBest = 0, lastTail = 0;
    int turnsWithoutFood = 0, lifeFoods = 0;
    bool alive = true, warning = false, selfOn = false, diedLastStep = false;
    bool rulesKnown = false;  // the walls' and rivals' clocks were saved (state version 2); else they follow the score
    Snake::RuleClock walls, rivals;
    std::string deathCode, killer, firstError;
    int64_t warningEnd = 0, flashUntil = 0, steps = 0, lifeStartTurn = 0, foodsEaten = 0;
    double lastReward = 0, epsilon = 1.0;
    std::vector<Life> lives;
    Milestones milestones;
    int64_t decCount = 0, decOver = 0, timeouts = 0, exceptions = 0, invalid = 0, fuelSum = 0, fuelMax = 0;
    double decSumMs = 0, decMaxMs = 0;
};

struct SavedArena {
    int width = 0, height = 0, foodsWanted = 0, humans = 0;
    int64_t frame = 0, deathsTotal = 0;
    int episode = 0;
    std::vector<uint8_t> rng;
    std::vector<int> foods;
    std::vector<char> fallen;
    std::vector<SavedSnake> snakes;
};

class Arena {
public:
    Arena(const ArenaConfig& cfg, const std::vector<TacticEntry*>& tactics, Brain* brain = nullptr);
    ~Arena();
    Arena(const Arena&) = delete;

    void tick();

    // A new fuel budget per call (a device's own, measured while it plays); only between ticks. Ignored with
    // unlimited fuel (cfg.fuel < 0).
    // A new fuel per call, and the time it stands for (nanosLeft(), the over-budget count) when nanos > 0.
    void setFuel(int64_t perCall, int64_t nanos = 0) {
        if (cfg.fuel < 0 || perCall <= 0) return;
        fuel = perCall;
        cutoff = Rules::CUTOFF_FACTOR * perCall;
        if (nanos > 0) budget = nanos;
    }

    // Save states, between two ticks only. readState checks a state without an arena; applyState puts it back into
    // an arena built with the same size, snakes and humans (false, and nothing changed, when it does not fit).
    void writeState(StateWriter& w) const;
    // version 1: saved before the walls and rivals had a warning
    static bool readState(StateReader& r, SavedArena& out, int version = 2);
    bool applyState(const SavedArena& s);

    // Hot reload: a new instance for every snake whose entry's implementation changed.
    void refreshTactics();
    void updateCodeFactors();

    bool fell(const Snake& s) const { return fallen_[size_t(s.id)]; }
    bool rivalsKill(int score) const { return score >= cfg.rivalsKillAt; }
    // Near the own-body rule (a fraction of its score): the learners start keeping off their body.
    bool nearSelfRule(int score, int percent) const {
        return cfg.selfAt < Rules::NEVER && int64_t(score) * 100 >= int64_t(cfg.selfAt) * percent;
    }
    bool foodAt(int cell) const { return foodOnCell_[size_t(cell)] > 0; }
    std::vector<Snake*> episodeStandings() const;
    void steer(int player, int move) {
        if (player >= 0 && player < Rules::MAX_HUMANS) humanDirs_[player].store(move);
    }

    int64_t dist2(int x0, int y0, int x1, int y1, bool tor) const {
        return sbr::dist2(width, height, x0, y0, x1, y1, tor);
    }
    int foodCount() const { return int(foods.size()); }

    // Snake.shortest_delta: direct, +size or -size, whichever is shortest (the first on ties).
    static int shortestDelta(int from, int to, int size, bool toroidal) {
        int direct = to - from;
        if (!toroidal) return direct;
        int best = direct;
        if (std::abs(direct + size) < std::abs(best)) best = direct + size;
        if (std::abs(direct - size) < std::abs(best)) best = direct - size;
        return best;
    }

    static constexpr int PX = 20;
    static constexpr int FLASH_TURNS = 45;
    static constexpr int OUT = -1;

    const ArenaConfig cfg;
    const int width, height, cells;
    PyRandom rng;
    int64_t budget;  // ns
    int64_t fuel;    // fuel budget per call: nanosLeft() reaches 0 there
    int64_t cutoff;  // fuel at which a call is cut off: Rules::CUTOFF_FACTOR x fuel
    std::vector<std::unique_ptr<Snake>> snakes;
    std::vector<int> foods;
    std::vector<int> distinct;   // per cell: how many different snakes have a cell there
    std::vector<int8_t> bodies;  // per cell: body cells of all snakes, capped at 127
    PointGrid foodIndex, headIndex;
    int64_t frame = 0;
    int episode = 0;
    int64_t deathsTotal = 0;
    int64_t lastTickNanos = 0, lastDecideNanos = 0;
    std::function<void()> onEpisodeEnd, beforeNewEpisode;
    std::vector<GameEvent>* events = nullptr;  // collected only while set

private:
    int randomCell();
    void addFood(int cell);
    void removeFood(int index);
    void indexFoods();
    void indexHeads();
    void scratch(int n);
    void buildGrid(bool withBodies);
    void newEpisode();
    void eat(Snake& s, int head);
    void die(Snake& s, const char* code);
    std::string killerAt(const Snake& s, int head) const;
    void move(Snake& s);
    void respawn(Snake& s);
    const std::vector<int>& validMoves(const Snake& s) const;
    void observe(Snake& s, Features& f, bool full);
    bool learns(const Snake& s) const;
    void decide(Snake& s, Features& f, bool learning);
    void fillPerception(Snake& s, Features& f);
    void applyTacticChoice(Snake& s);
    void emit(const Snake& s, const char* kind, const std::string& detail = "");
    void createTactic(Snake& s);
    void destroyTactic(Snake& s);
    int64_t now() const;

    Brain* brain_;
    std::vector<int> foodOnCell_, mark_;
    std::vector<int> foodsSnapshot_;
    FoodRace raceTor_, raceWall_;
    std::unique_ptr<PointGrid::Visits> raceVisits_;
    std::vector<int> gx_, gy_, gid_, heads_, headIds_;
    std::vector<sapi::Enemy> enemyAll_;
    std::vector<char> fallen_, died_;
    // Snakes out of the episode (not alive between two turns): the tactics see only the living ones.
    std::vector<char> aliveAtStart_;
    bool anyOut_ = false;
    std::vector<sapi::Enemy> enemyLive_;
    std::vector<int> livePos_, liveHeads_, liveHeadIds_;
    void endLife(Snake& s);
    void place(Snake& s);
    void retire(Snake& s);
    bool episodeOver() const;
    int fallenCount_ = 0;
    std::atomic<int> humanDirs_[Rules::MAX_HUMANS];
    std::vector<std::unique_ptr<Features>> features_;  // one per thread, [0] = the game thread's
    std::vector<int> tacticIdx_;
    std::vector<int> otherIdx_;    // the DQN snakes and the players, observed together on all threads
    std::vector<int> exploitIdx_;  // this turn's DQN snakes whose move the network picks
    struct DqnMoves {
        int allowed[4];
        int n;
    };
    std::vector<DqnMoves> dqnMoves_;              // per snake: its shielded moves this turn
    std::vector<std::vector<float>> netScratch_;  // per thread: the network's activations
    std::unique_ptr<Workers> pool_;

public:
    // Valid moves without reversing (index = current direction), and all four (index 4), in ACTIONS order.
    static const std::vector<int> VALID[5];
};

const char* faultName(int fault);

}  // namespace sbr
