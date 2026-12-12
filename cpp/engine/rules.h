// The game's constants, in cells and turns.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace sbr {

namespace Rules {
constexpr int SELF_COLLISION = 100;
constexpr int WALL_COLLISION = 200;
constexpr int ENEMY_COLLISION = 300;  // the PC's rule; the phone chooses its own (ArenaConfig::rivalsKillAt)
constexpr int NEVER = 1 << 30;        // a score no snake reaches: a rule that never applies
constexpr int SELF_WARNING_TURNS = 600;
// The walls and the rivals' bodies kill only after the same warning: the board wraps and rivals pass until then.
// These are the defaults; each match sets its own (ArenaConfig).
constexpr int RULE_WARNING_TURNS = 600;
constexpr int STARVATION_TURNS = 1500;
constexpr int FLOOD_CAP = 80;
constexpr int FLOOD_CAP_DQN = 2500;
// The state: 23 values (target, danger, direction, rules, room, length, hunger), then a 7x7 view around the head.
constexpr int BASE_STATE = 23;
constexpr int VIEW_RADIUS = 3;
constexpr int VIEW = 2 * VIEW_RADIUS + 1;
constexpr int STATE_SIZE = BASE_STATE + VIEW * VIEW;
constexpr int EXTRA_FOOD_ON_DEATH = 25;
constexpr double CODE_SIZE_PENALTY = 0.05;
constexpr double REWARD_EAT = 15.0;
constexpr double REWARD_DIE = -15.0;
// What a death costs the learners on top of REWARD_DIE: more the longer the snake was, up to this much.
constexpr double DEATH_COST_PER_POINT = 0.1;
constexpr double DEATH_COST_MAX = 85.0;

constexpr const char* NAMES[4] = {"UP", "DOWN", "LEFT", "RIGHT"};
constexpr int DX[4] = {0, 0, -1, 1};
constexpr int DY[4] = {-1, 1, 0, 0};
constexpr int OPPOSITE[4] = {1, 0, 3, 2};

constexpr const char* PHILOSOPHERS[] = {
    "Aristotle", "Plato", "Socrates", "Descartes", "Kant",
    "Nietzsche", "Hegel", "Schopenhauer", "Sartre", "Camus",
    "Heidegger", "Merleau-Ponty", "Foucault", "Derrida", "Simondon",
    "Rousseau", "Voltaire", "Locke", "Hume", "Berkeley",
    "Spinoza", "Leibniz", "Rawls", "Habermas", "Wittgenstein",
    "Chomsky", "Marx", "Freud", "Jaspers", "Bergson",
    "Cioran", "Baudrillard", "Deleuze", "Guattari", "Arendt",
    "Aquinas", "Confucius", "Laozi", "Zhuangzi", "Epicurus",
    "Lucretius", "Marcus Aurelius", "Seneca", "Epictetus", "Plotinus",
    "Protagoras", "Gorgias", "Parmenides", "Empedocles", "Anaximander",
};
constexpr int PHILOSOPHER_COUNT = int(sizeof(PHILOSOPHERS) / sizeof(PHILOSOPHERS[0]));
constexpr const char* HUMAN_NAME = "Human (You)";
constexpr int MAX_HUMANS = 4;

inline std::string humanName(int player, int humans) {
    return humans == 1 ? std::string(HUMAN_NAME) : "Human " + std::to_string(player + 1);
}

// The default arena: tactics + 3 snakes (min 10), 0.8 foods per snake (min 8).
inline int defaultSnakes(int tactics, int max = 400) { return std::min(max, std::max(10, tactics + 3)); }
inline int defaultFoods(int snakes) { return std::max(8, int(std::nearbyint(snakes * 0.8))); }

// More snakes than this play on the large board.
constexpr int CROWD = 100;

// The phone's board: 195 x 90, or 390 x 180 for more than CROWD snakes.
inline void board(int snakes, int& w, int& h) {
    if (snakes > CROWD) { w = 390; h = 180; } else { w = 195; h = 90; }
}

// Time budget per decide() call: 100 ms shared by all snakes, between 0.1 ms and 15 ms. Kept for the
// statistics; what cuts a call off here is fuel.
inline int64_t budgetNanos(int snakes) {
    return std::clamp<int64_t>(100'000'000LL / std::max(1, snakes), 100'000LL, 15'000'000LL);
}

// Fuel per decide() call: one unit per function entry and per loop iteration of the tactic. The same on every
// machine, so a game depends only on its seed and its tactics. FUEL_PER_MS units per millisecond of the time
// budget above, measured on a PC (one unit is about 4 ns of a busy loop there): 400 snakes get 62,500 units, 6 or
// fewer 3.75 million. A phone is slower, so there a cut-off call has used more than its time budget.
constexpr int64_t FUEL_PER_MS = 250'000;
inline int64_t budgetFuel(int snakes) { return budgetNanos(snakes) * FUEL_PER_MS / 1'000'000; }

// A call is cut off (a timeout, a
// random move) only at twice its fuel budget, while its nanosLeft() reaches 0 at the budget itself. So a tactic that
// stops searching at nanosLeft() <= 0 keeps the best move it found.
constexpr int64_t CUTOFF_FACTOR = 2;

// Call depth and memory per tactic instance.
constexpr int MAX_DEPTH = 512;
constexpr int64_t MEMORY_PER_TACTIC = 1LL << 20;
}  // namespace Rules

}  // namespace sbr
