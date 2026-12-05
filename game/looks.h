// How each snake is drawn on a crowded board: one solid colour per snake, in two tiers. The contestants (the players
// and the AI models) wear vivid colours as far apart as possible (CIELAB, never white food or the alert red); the
// learning snakes wear muted, darker tones that sit behind them, never in a player's colour family. A learner is
// known by the ranking and its name, not by its colour, so learners may share a tone.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "snake.h"

namespace game {

struct Look {
    uint32_t body = 0;   // 0xRRGGBB
    uint32_t head = 0;   // a lighter shade of the body, so the head reads at a glance
    bool vivid = false;  // a contestant's colour
};

// One look per snake, in the arena's order: the players (their own colours), the AI models, then the learners (vivid
// too when there are no AI models, while vivid colours last).
std::vector<Look> looksFor(const std::vector<std::unique_ptr<sbr::Snake>>& snakes);

// The learners' tones for a match whose players wear these colours (0xRRGGBB).
std::vector<uint32_t> mutedColors(const std::vector<uint32_t>& players);

// The hue of a colour, 0-360 (HSV).
double hueOf(uint32_t rgb);

}  // namespace game
