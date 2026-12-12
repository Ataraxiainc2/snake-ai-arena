// One match of Snake Battle Royale as the setup chose it: up to 4 players, the AI models' tactics (from the newest
// verified bundle) and learning DQN snakes in the other slots, on the engine shared with the PC.
//
// Threads: a game thread of its own loads the tactics, measures this device's budget, then plays. It plays only the
// turns the frame thread grants (turns per second / frames per second each frame), so when the console stops calling
// the game (EmuGaMind's pause, a question, the phone's home screen) the match stops too, and every hold (the 3-2-1,
// the end of an episode) is counted in frames. After each turn the game thread paints a Snapshot that the frame thread
// draws; the two never touch the arena at the same time.
#pragma once

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "arena.h"
#include "brain.h"
#include "budget.h"
#include "bundle_loader.h"
#include "gamdroid.h"
#include "json.h"
#include "looks.h"
#include "records.h"
#include "standings.h"
#include "updates.h"
#include "watch.h"

namespace game {

// What the frame thread draws: the board as one colour per cell, and the numbers around it.
struct Snapshot {
    int width = 0, height = 0;
    std::vector<uint32_t> cells;  // 0xRRGGBB, row by row
    // Per cell: LINK_RIGHT / LINK_DOWN when the cell to its right / below is the same snake's next segment (the body
    // is drawn as one narrow path, so two touching snakes read as two), HEAD_CELL on a head (drawn full).
    enum : uint8_t { LINK_RIGHT = 1, LINK_DOWN = 2, HEAD_CELL = 4 };
    std::vector<uint8_t> links;
    struct Human {
        int head = -1, dir = 0, score = 0, episodeBest = 0;
        bool out = false;  // out of the episode until the next one
        uint32_t color = 0, headColor = 0;
        std::string name;
        std::vector<int> body;  // its cells, head first (drawn again on top, so the player always sees it whole)
    };
    std::vector<Human> humans;
    int64_t turn = 0;
    int episode = 1, snakes = 0, tactics = 0, dqn = 0;
    int rivalsKillAt = 0;  // the score from which touching another snake kills (Rules::NEVER: never)
    int selfAt = 0, wallsAt = 0, warningTurns = 0;  // the own body's and the walls' rules, and the warning before each
    int left = 0;          // snakes on the board (all of them but those out of the episode)
    double turnsPerSecond = 0, tickMs = 0, decideMs = 0;
    std::string budget;
    int thermal = -1;
    std::vector<sbr::Standings::Row> standings;  // refreshed every 5 s and at each episode's end
    std::vector<uint32_t> colors;                // per snake
};

class Match {
public:
    enum class State { PREPARING, PLAYING, FAILED };

    // A match coming back from a save state: its board, its learning and its clocks.
    struct Resume {
        int64_t seed = 0, playMs = 0;
        std::string startedAt, episodes;   // episodes: their JSON
        std::vector<std::string> tactics;  // per snake: the model whose tactic it plays, "" for a player or a learner
        sbr::SavedArena arena;
        sbr::Brain::Learning brain;
        static bool read(sbr::StateReader& r, Resume& out, int version);
    };

    // `tactics` is the bundle to play; `fallback` the ROM's copy, played when that one will not load.
    Match(const gd_host* host, const Settings& settings, const TacticsSource& tactics, const TacticsSource& fallback,
          const std::string& saveDir, std::shared_ptr<const Resume> resume = nullptr);
    ~Match();
    Match(const Match&) = delete;

    // Once per frame while the match is on screen and not in its own menu: the play clock, the turns granted, the
    // holds counted down. `gap` = the console was away (resumed): the players' snakes are marked before moving.
    void frame(int fps, bool gap);

    // A move for a player (0-based): 0 up, 1 down, 2 left, 3 right.
    void steer(int player, int move);
    // The players want the next episode now.
    void goOn();
    // Stops the game thread and saves everything; returns the match's record (for the final report), added to
    // games.json unless `record` is false (a match a save state replaced: the restored one is recorded later).
    Json finish(bool record = true);
    // The match as a save state, between two turns. In the wait between two episodes (inside a turn) it is the copy
    // the game thread keeps every few seconds of play, a moment before that episode ended. False only while there is
    // no match to save yet (still preparing).
    bool writeState(sbr::StateWriter& w);

    State state() const { return state_; }
    std::string preparing() const;  // what the PREPARING screen says
    std::shared_ptr<const Snapshot> snapshot() const;
    std::vector<Message> messages() const { return watch_ ? watch_->current(playMs_) : std::vector<Message>{}; }
    // The next line to read aloud, or "".
    std::string nextToSpeak() { return watch_ ? watch_->nextToSpeak(playMs_) : std::string(); }

    // While > 0 the board holds: a 3-2-1 (countdown) or the players marked (after a pause).
    int holdFrames() const { return hold_; }
    bool countdown() const { return countdown_; }
    bool episodeEnded() const { return episodeEnd_; }
    int64_t episodeWaitLeftMs() const { return waitLeft_; }
    int64_t playMs() const { return playMs_; }
    int humans() const { return humans_; }
    const Settings& settings() const { return settings_; }
    const Budget& budget() const { return budget_; }  // read after finish()

private:
    void run();
    bool prepare();
    void step();
    void beforeNewEpisode();
    void save(bool episodeEnded);
    void publish(bool standings);
    std::string nameOf(const sbr::Snake& s) const;
    void note(const std::string& s);
    void writeMatch(sbr::StateWriter& w) const;

    const gd_host* host_;
    Settings settings_;
    std::shared_ptr<const Resume> resume_;
    std::timed_mutex playLock_;  // held by the game thread through each turn, by writeState while it reads
    std::mutex keptLock_;
    std::vector<uint8_t> kept_;  // the last copy of the match the game thread took between two turns
    int64_t keptAt_ = -1;        // the turn it was taken at
    TacticsSource source_, fallback_;
    std::string saveDir_;
    int humans_ = 0, fps_ = 60;
    int64_t msCarry_ = 0;  // frame thread: the play clock's milliseconds still to count

    std::unique_ptr<sbr::Bundle> bundle_;
    std::vector<std::unique_ptr<sbr::TacticEntry>> entries_;
    std::unique_ptr<sbr::Brain> brain_;
    std::unique_ptr<sbr::Arena> arena_;
    std::unique_ptr<Players> players_;
    std::unique_ptr<Watch> watch_;
    std::vector<Look> looks_;       // how each snake is drawn
    std::vector<uint32_t> colors_;  // each snake's main colour, for its name in text
    std::vector<sbr::GameEvent> events_;
    std::vector<long long> savedFoods_;
    Budget budget_;
    BudgetPlan plan_;
    int64_t seed_ = 0;
    std::string startedAt_;
    Json episodes_;  // per episode: its budget and turns

    std::thread thread_;
    std::atomic<State> state_{State::PREPARING};
    std::string note_;
    mutable std::mutex noteLock_;

    mutable std::mutex snapLock_;
    std::shared_ptr<const Snapshot> snap_;

    std::mutex lock_;  // the grants and holds below
    std::condition_variable cv_;
    double credits_ = 0;
    std::atomic<int> hold_{0};
    std::atomic<bool> countdown_{false}, episodeEnd_{false}, stopping_{false}, goOn_{false};
    std::atomic<int64_t> waitLeft_{0}, playMs_{0};

    // game thread only
    int lastEpisode_ = -1;
    int64_t windowStart_ = 0, windowTurns_ = 0, standingsAt_ = 0, savedAt_ = 0, refreshedAt_ = 0;
    // The score from which touching another snake kills, as JSON: a number, or null when it never does.
    std::string rivalsKillAtJson() const;
    int64_t waitedNanos_ = 0;  // the episode-end wait inside the turn being played: not the turn's own time
    int64_t tickNanos_ = 0, tickNanosMax_ = 0, ticks_ = 0;  // every turn played: its time, for the record
    double tps_ = 0;
    std::vector<sbr::Standings::Row> standings_;
};

}  // namespace game
