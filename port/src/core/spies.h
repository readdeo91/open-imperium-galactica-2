// Spies: each empire has up to 12 spy slots (13 records of 0x4c bytes from
// g_Spy_Records 0x993f30 + empire * 0x3dc, slot 0 unused).
//
// A spy record (0x4c bytes): +0x00 name, +0x10 short state (> 0 = hired),
// +0x12 race, +0x16 short (a hired spy counts for the rank only while 0),
// +0x31..+0x34 skill bytes 1-4 (+0x34 is also g_Spy_Loyalty), +0x3c experience,
// +0x40 rank.
#pragma once

#include "core/game_fwd.h"

namespace ig2 {

// CreateNewSpy (0x5966d0): a new spy candidate for `empire` in the first free slot
// (or a new one, up to 12; else -1). Stream 4 draws: race 1..14 except 5 and 9-12
// (spy.cpp lines 0x4c3, 0x4c4), a name of 37 not used by the empire's hired spies
// (0x4df), rank 1..best rank+1 (at least 3) (0x4f8), +2 with chance 1/20 (0x4fa),
// +2 for a human's first spy on difficulty 1 outside network games, at most 20;
// experience in the rank's range (0x502); loyalty +2 for the empire's own race;
// (rank - 1) * the race's skill points random skill increases (0x509).
// Returns the slot.
int create_new_spy(Game& game, int empire);

} // namespace ig2
