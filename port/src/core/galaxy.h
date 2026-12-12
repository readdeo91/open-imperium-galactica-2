// The galaxy map of a new random game: planet positions (and later star systems).
#pragma once

#include "core/random.h"

#include <vector>

namespace ig2 {

struct PlanetPos {
    float x = 0;
    float y = 0;
};

// GeneratePlanetPositions (0x5b8b60), for planets 1..count (index 0 is unused, as
// in the original's planet records). Writes x, y (planet record +0x18, +0x1c).
//
// 1. The disc radius R is 100 (up to 30 planets), 160 (up to 50), 230 (up to 70)
//    or 300; points are drawn on stream 1 in the square of half-width R*260/300.
// 2. A point is drawn again while x²+y² > R² or it is closer than 20 to a planet
//    placed before it (d² < 400). The original computes both with x87 square
//    roots; with whole-number coordinates these are exact.
// 3. The planets are renumbered along a nearest-neighbour path from planet 1: each
//    next number goes to the planet closest to the last one (squared distance,
//    the first of equals wins).
void generate_planet_positions(RandomTable& rng, int count, std::vector<PlanetPos>& planets);

} // namespace ig2
