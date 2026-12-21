// The lightning bolt of the space battle (CombatEffect, 0x7c bytes) and its points, in
// the heap arena: the shots of weapon 0xc (seven bolts a shot, +0x8c on), and the bolt
// that jumps from its target to each ship (+0x244) and wing (+0x90) near by.
//   +0x08 a flare at the end   +0x0c, +0x14 factors: their product (+0x34) is how far
//   the points stray, +0x14 the width   +0x10 brightness   +0x18 curve pieces a segment
//   +0x1c, +0x20 the texture's repeats and slide a step   +0x24 percent dark
//   +0x28 the flare's size   +0x2c steps left (-1: no end)   +0x30 texture pair
//   +0x38 the texture's place   +0x3c the points' rest places   +0x40 their steps
//   +0x44 end - start   +0x54 start   +0x64 end   +0x74 count   +0x78 points (x, y, z,
//   colour)
#pragma once

#include "core/game_fwd.h"

#include <cstdint>

namespace ig2 {

struct BoltShape {
    int points;     // +0x74
    float width;    // +0x14
    float bright;   // +0x10
    float stray;    // +0x0c
    int curve;      // +0x18
    bool flare;     // +0x08
};

uint32_t bolt_create(Game& game, const BoltShape& shape, uint32_t start, uint32_t end); // the two places' addresses
void bolt_set_endpoints(Game& game, uint32_t bolt, uint32_t start, uint32_t end);
void bolt_update(Game& game, uint32_t bolt);
void bolt_scale(Game& game, uint32_t bolt, float f);
void bolt_free(Game& game, uint32_t bolt); // 0: nothing

} // namespace ig2
