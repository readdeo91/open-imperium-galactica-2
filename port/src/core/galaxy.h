// The galaxy map of a new random game: planet positions (and later star systems).
#pragma once

#include "core/random.h"
#include "core/story.h"
#include "core/text.h"

#include <string>

#include <vector>

namespace ig2 {

struct Planet {
    std::string name; // record +0x00 (20 chars and a NUL in practice)
    float x = 0;      // record +0x18
    float y = 0;      // record +0x1c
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
void generate_planet_positions(RandomTable& rng, int count, std::vector<Planet>& planets);

// Galaxy_NameStarSystems (0x5b8e80): groups planets 1..count into star systems and
// names them (planets.size() must be count + 1).
// 1. Systems = count/7 (up to 50 planets), /9 (up to 100), /11 (up to 150), /13 (up
//    to 200), at most 15. Above 200 the original never sets the count and the cap
//    turns the leftover (a stack pointer) into 15.
// 2. System 1 starts at GetRandom(1, 1, count) (starmap.cpp line 5146). Each next
//    system starts at the free planet whose nearest system start is farthest
//    (squared distances; the first of equals wins).
// 3. The other planets join one per round. For each free planet and system the
//    code sums the *squared* distances to the system's members; the score of a
//    system with fewer than 20 members is
//      (smallest sum of the other systems / (sum of this one + 1)) * 100 / members
//    (integer divisions; 10,000,000 stands in when there is no other system). The
//    best score > 0 joins (first wins). The best planet and system are not reset
//    between rounds: a round with no score above 0 adds the last pick again.
// 4. Every planet is named "ERROR!!!", then each system's members in joining order
//    "<name> 1", "<name> 2", ... with the system names from keyed table 0x1d
//    (s_stname.txt 1..15), strncpy/strncat of 20 chars.
// 5. Per system one random member (GetRandom(1, 1, members), line 5268) becomes story
//    planet id 500 + system index (Story_AddPlanetID); then story variable 500 =
//    the system count (Story_SetVar).
void name_star_systems(RandomTable& rng, const KeyedStrings& keyed, int count, std::vector<Planet>& planets,
                       StoryState& story);

} // namespace ig2
