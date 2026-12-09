// The lines at the top centre of the board, as the Kotlin game showed them, in short plain words: each snake's rule
// changes and death, the fastest to 10 points, a new leader, the all-time top 5 every 4 minutes, and reports at
// their own pace (each player's place, the food, the AI models, the DQN snakes, the best human player, a hint, facts
// about how machines and people learn). Times are the match's play clock (ms while it plays, not while paused).
// Fed on the game thread after each turn; the frame thread reads current().
#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "arena.h"
#include "brain.h"
#include "records.h"

namespace game {

// How urgent a line is to hear, first the most urgent, and how long it stays worth hearing (as the Kotlin game):
// what happens to a player now, the game's news, what is still true a minute later, and last the other snakes.
enum class Voice { PLAYER, GAME, INFO, RIVAL };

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
    // A line of the game's own (who steers which snake, a new budget...); read aloud unless `spoken` is false.
    void announce(const std::string& text, uint32_t color, int64_t now, int64_t ms = MESSAGE_MS, bool spoken = true);
    std::vector<Message> current(int64_t now) const;
    // The next line to read aloud (the most urgent still fresh), or "" when there is none; it leaves the queue.
    std::string nextToSpeak(int64_t now);
    // Every report and fact at once, whatever their schedule, each line handed to `heard` as the voice would read
    // it (the voice test checks them all).
    void reportAll(int64_t now, const std::function<void(const std::string&)>& heard);

    static constexpr int64_t MESSAGE_MS = 5000;

private:
    struct Every {
        int64_t first, every, due;
        void (Watch::*action)(int64_t);
    };
    void add(Message m);
    void say(const std::string& text, uint32_t color, int64_t now, Voice voice, bool report = false, int64_t ms = MESSAGE_MS);
    // A line built twice: for the screen, then for the ear (ForVoice: numbers, versions and dates in words).
    void say(const std::function<std::string()>& line, uint32_t color, int64_t now, Voice voice, bool report = false,
             int64_t ms = MESSAGE_MS);
    void speak(const std::string& text, Voice voice, int64_t now);
    void event(const sbr::GameEvent& e, int64_t now);
    void rules(int64_t now);  // when walls and other snakes start to kill, in this match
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
    struct Spoken {
        std::string text;
        Voice voice;
        int64_t until, order;
    };
    std::vector<Spoken> toSpeak_;
    int64_t spokenOrder_ = 0;
    mutable std::mutex lock_;
    std::vector<Every> schedule_;
    int leader_ = -1;
    int64_t leaderAt_ = -1'000'000, lastTop_ = 0;
    int64_t record_ = INT64_MAX;
    std::set<std::string> taught_;  // the rule milestones already read aloud for a rival this match
    int nextPlayer_ = 0, fact_ = 0;
};

}  // namespace game
