// The lines at the top centre of the board, as the Kotlin game showed them, in short plain words: each snake's rule
// changes and death, the fastest to 10 points, a new leader, the all-time top 5 every 4 minutes, and reports at
// their own pace (each player's place, the food, the AI models, the DQN snakes, the best human player, a hint, facts
// about how machines and people learn). Times are the match's play clock (ms while it plays, not while paused).
// Fed on the game thread after each turn; the frame thread reads current().
#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "arena.h"
#include "brain.h"
#include "records.h"

namespace game {

struct Message {
    std::string text;
    uint32_t color;  // 0xRRGGBB
    int64_t until;
    bool report;
};

// What the reports read about the match.
struct WatchContext {
    const sbr::Arena* arena = nullptr;
    const sbr::Brain* brain = nullptr;
    const Players* players = nullptr;
    const std::vector<uint32_t>* colors = nullptr;
    std::function<std::string(const sbr::Snake&)> nameOf;
    std::function<std::string(int)> playerName;
    int humans = 0;
    bool dqnOnly = false;
};

class Watch {
public:
    explicit Watch(WatchContext ctx);
    // After each turn: the arena's new events, the leader, the top 5 and the reports that are due.
    void take(std::vector<sbr::GameEvent>& events, int64_t now);
    // A line of the game's own (who steers which snake, a new budget...).
    void announce(const std::string& text, uint32_t color, int64_t now, int64_t ms = MESSAGE_MS);
    std::vector<Message> current(int64_t now) const;

    static constexpr int64_t MESSAGE_MS = 5000;

private:
    struct Every {
        int64_t first, every, due;
        void (Watch::*action)(int64_t);
    };
    void add(Message m);
    void say(const std::string& text, uint32_t color, int64_t now, bool report = false, int64_t ms = MESSAGE_MS);
    void event(const sbr::GameEvent& e, int64_t now);
    void leader(int64_t now);
    void top5(int64_t now);
    std::string death(const std::string& n, const std::string& code) const;
    std::string words(const sbr::Snake& s) const;
    uint32_t colorOf(int id) const;

    void player(int64_t now);
    void food(int64_t now);
    void models(int64_t now);
    void dqn(int64_t now);
    void best(int64_t now);
    void hint(int64_t now);
    void fact(int64_t now);

    WatchContext ctx_;
    std::vector<Message> messages_;
    mutable std::mutex lock_;
    std::vector<Every> schedule_;
    int leader_ = -1;
    int64_t leaderAt_ = -1'000'000, lastTop_ = 0;
    int64_t record_ = INT64_MAX;
    int nextPlayer_ = 0, fact_ = 0;
};

}  // namespace game
