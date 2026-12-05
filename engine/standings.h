// The standings, the same on the PC and the phone (as the Kotlin arena's Standings.kt): every snake by its place in
// this episode. line(): compact; detail(): the pause screen's, with deaths by cause and more.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "arena.h"

namespace sbr::Standings {

constexpr int REFRESH_MS = 5000;
constexpr int NAME = 22;

struct Row {
    int place, snake;
    std::string name;
    int now, episode, best;
    double ranking;
    int deaths;
    bool fell;
    int self, wall, rival, hunger;  // deaths by cause
    int average;                    // score at death
    int64_t foods;
    double ms;                      // per decision; negative: no code
    int game, reached300;
    int64_t to300;                  // median turns to 300; negative: never
    std::string killer;             // who kills it most; empty: none
};

struct Labels {
    std::string now = "now", episode = "ep", best = "best", ranking = "rank", self = "body", wall = "wall",
                rival = "rival", hunger = "hunger", average = "avg", foods = "foods", game = "game",
                reached300 = "300+%", to300 = "t300", killer = "killer";
};

// A tactic's file name without its provider ("Anthropic-Claude_Opus_5.5" is "Claude_Opus_5.5").
std::string shortName(const std::string& name);

std::vector<Row> of(const Arena& a, const std::function<std::string(const Snake&)>& name = nullptr);
std::string header(const Labels& l = Labels());
std::string line(const Row& r);
std::string detailHeader(const Labels& l = Labels());
std::string detail(const Row& r);

}  // namespace sbr::Standings
