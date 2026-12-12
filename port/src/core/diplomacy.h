// Diplomacy: the special negotiations text (diplomac\special.eng) and the
// message system's start state.
#pragma once

#include "core/game_fwd.h"

#include <string>
#include <vector>

namespace ig2 {

// One special negotiation (0x48-byte records from g_DiploSpecial_Id 0x8a78c0):
// +0 id, +4 title (char array), +0x38 and +0x3c two CStrings, +0x40 / +0x44 arrays
// of n CStrings (the lines and their answers).
struct DiploSpecial {
    std::string text38, text3c;
    std::vector<std::string> lines1, lines2;
};

// Diplomacy_LoadSpecials (0x490090): once per run (g_DiploSpecial_Loaded). Lines
// starting with ';' and empty ones are skipped; trailing chars <= 0x1f (signed:
// bytes >= 0x80 too) are cut. A record is "#id/n" (n 1..5), then "- " lines: the
// title, two texts, then n pairs of lines.
void diplomacy_load_specials(Game& game);

// InitMessageSystem (0x489490): the specials, the 23 diplomatic event slots, and
// per empire birthday month and emperor age (and three unused numbers) from the C
// runtime's rand() after srand(time(0)): they differ in every game.
void init_message_system(Game& game);

} // namespace ig2
