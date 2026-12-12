// What the game keeps in its save folder (the console's save folder, which EmuGaMind takes to Google Drive): the
// setup of the next match, the human players' history by name (players.json) and the last matches with their
// budget (games.json).
#pragma once

#include <array>
#include <string>
#include <vector>

#include "json.h"

namespace game {

struct Settings {
    enum Board { AUTO, SMALL, MEDIUM, LARGE, GIANT, BOARDS };
    // NORMAL is the automatic amount (0.8 a snake); EXACT_FOOD: exactFood on the board
    enum Food { SCARCE, NORMAL, PLENTY, EXACT_FOOD, FOODS };
    // Whether touching another snake kills: never (hundreds of snakes cannot keep off each other), decided by how
    // crowded the board is, from 300 points as in the original game, or from exactTouch points.
    enum Touch { TOUCH_NEVER, TOUCH_AUTO, TOUCH_300, TOUCH_EXACT, TOUCHES };
    // After a death: back on the board at once, out until the next episode (it ends when one snake is left), or
    // automatic: back while fewer than half have fallen in the episode, then out. The order is sbr::Comeback's.
    enum Comeback { BACK_ALWAYS, BACK_NEVER, BACK_AUTO, COMEBACKS };
    int humans = 1;          // 0 = watch only
    int snakes = 0;          // 0 = auto: the tactics, the players and 3 learners (at least 10); EXACT: exactSnakes
    int exactSnakes = 30;    // the number the player typed, used when snakes is EXACT
    int board = AUTO;
    bool dqnOnly = false;
    int speed = 15;          // turns a second, one of SPEED_CHOICES, or EXACT: exactSpeed
    int exactSpeed = 30;
    int food = NORMAL;
    int exactFood = 150;
    int touch = TOUCH_NEVER;
    int exactTouch = 300;
    // The other rules: AUTO (0), a score or a number of turns from the row's choices, Rules::NEVER (a rule that never
    // applies), or EXACT: the number typed.
    int selfAt = AUTO_RULE, exactSelfAt = 100;          // the own body kills from this score
    int wallsAt = AUTO_RULE, exactWallsAt = 200;        // the walls kill (the board stops wrapping) from this score
    int warning = AUTO_RULE, exactWarning = 600;        // turns between reaching a rule's score and the rule applying
    int starvation = AUTO_RULE, exactStarvation = 1500; // turns without food that kill
    int comeback = BACK_ALWAYS;
    bool showRanking = false;
    bool voice = true;             // lines read aloud with the phone's voice
    bool aiAfterEpisode = true;    // the player's AI model comments each episode's end (when they have one)
    bool lockedBudget = false;     // the rules' fuel on every device, for tournaments
    long long lockedFuel = 0;      // a tournament's own fuel per call (only from the file); 0 = the rules'
    std::array<std::string, 4> names;

    static constexpr int EXACT = -1, MIN_EXACT = 2, AUTO_RULE = 0, MAX_SPEED = 60, MAX_TYPED = 99999, MIN_STARVATION = 50,
                         MIN_FOODS = 8;
    static const std::vector<int> SNAKE_CHOICES, SPEED_CHOICES, SELF_CHOICES, WALL_CHOICES, WARNING_CHOICES,
        STARVATION_CHOICES;
    int turnsPerSecond() const { return speed == EXACT ? exactSpeed : speed; }
    // The snakes asked for: 0 for the automatic count.
    int snakeCount() const { return snakes == EXACT ? exactSnakes : snakes; }
    // The most snakes a board holds: they start side by side on its middle row, one per column, with the edge
    // columns free (AUTO: the largest board). The menu offers SNAKE_CHOICES below it, this number, then EXACT.
    static int maxSnakes(int board);
    static std::vector<int> snakeChoices(int board);
    // After the board changed: the snake count stays among that board's choices (the largest one not above it), an
    // exact one within what the board holds.
    void fitSnakes();
    static constexpr int MAX_NAME = 16;
    static void boardSize(int board, int& w, int& h);
    static double foodPerSnake(int food);
    // What a match on a w x h board with `snakes` snakes plays by: the automatic choices worked out.
    struct Rules {
        int foods, selfAt, wallsAt, rivalsAt, warning, starvation;
    };
    Rules rulesFor(int w, int h, int count) const;
    // The score from which touching another snake kills, for `snakes` snakes on a w x h board (Rules::NEVER: never).
    int rivalsKillAt(int w, int h, int count) const;

    static Settings load(const std::string& file);
    bool save(const std::string& file) const;
    // The same fields as settings.json (a save state carries the setup it was played with).
    static Settings fromJson(const Json& j);
    Json toJson() const;
    // Player i's name: the one typed, or "You" / "Player N".
    std::string nameOf(int i) const;
};

struct Player {
    std::string name;
    long long best = 0, foods = 0;
    std::string bestDay;
    int bestPlace = 0, games = 0, episodes = 0;
};

class Players {
public:
    explicit Players(std::string file);
    const Player* best() const;
    Player of(const std::string& name) const;
    void startGame(const std::vector<std::string>& names);
    void update(const std::string& name, long long score, int place, long long foods, bool episodeEnded);
    bool save() const;

private:
    std::string file_;
    std::vector<Player> players_;
    Player& slot(const std::string& name);
};

// The last matches, newest first (at most KEEP).
class History {
public:
    explicit History(std::string file);
    void add(const Json& match);
    const std::vector<Json>& matches() const { return matches_; }
    bool save() const;
    static constexpr int KEEP = 30;

private:
    std::string file_;
    std::vector<Json> matches_;
};

// Today as yyyy-mm-dd and now as yyyy-mm-dd HH:MM:SS (local time).
std::string today();
std::string localTime();

}  // namespace game
