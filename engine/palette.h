// Snake colours that stay apart on a black board (as the Kotlin arena's Palette.kt): each new colour is, of all the
// candidates, the one farthest (in CIELAB) from every colour already taken. White (food), the alert red and the
// human players' colours are taken first, so no snake looks like them.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "snake.h"

namespace sbr::Palette {

// The human players' colours (ARGB): green, gold, pink and sky blue.
constexpr uint32_t HUMANS[4] = {0xFF00C846u, 0xFFFFC400u, 0xFFFF4FD8u, 0xFF4FC3FFu};

// A colour per snake (ARGB): the players theirs, every other snake its own.
std::vector<uint32_t> forSnakes(const std::vector<std::unique_ptr<Snake>>& snakes);

// n colours (ARGB), as distinct from each other and from taken (and white and alert red) as possible.
std::vector<uint32_t> colors(int n, const std::vector<uint32_t>& taken = {});

// sRGB (ARGB) to CIELAB, D65 white.
void lab(uint32_t argb, double out[3]);

}  // namespace sbr::Palette
