// How each snake is drawn, so hundreds on one board never look alike. 24 colours as far apart as possible on a black
// board (CIELAB, never white food or the alert red): the players and the AI models get one colour each; the other
// snakes a pattern along the body (two colours alternating, then in a 2:1 rhythm, then three colours: looks.cpp).
// No two snakes share a look until past 13,000 snakes.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "snake.h"

namespace game {

struct Look {
    uint32_t c[3] = {0, 0, 0};  // 0xRRGGBB, the colours of the pattern in order
    int period = 1;             // 1 one colour, 2 or 3 the pattern's length
    // The colour of the body cell numbered seq (a count that stays with the cell as the snake moves on).
    uint32_t at(int64_t seq) const { return c[size_t(((seq % period) + period) % period)]; }
};

// One look per snake, in the arena's order: the players (their own colours), the tactics, then the rest.
std::vector<Look> looksFor(const std::vector<std::unique_ptr<sbr::Snake>>& snakes);

// The palette the looks are made of (24 colours, the players' four first).
const std::vector<uint32_t>& lookColors();

}  // namespace game
