// The info line texts (infostr.txt) and the game info texts (gameinfo.txt).
#pragma once

#include "core/game_fwd.h"

namespace ig2 {

// LoadInfoStrings (0x523ec0), once (while g_InfoStr_Count is 0). A line is
// "<number> II|NN <text>" (leading '-', blanks, tabs and digits before the flag):
// 12-byte records from 0x996c90: +0 id (short, atoi), +4 text (heap), +8 blinks
// (II). The first malformed line or the 1000th entry ends the loading.
void load_info_strings(Game& game);

// LoadGameInfoStrings (0x524c60): 100 (id, CString) pairs on the heap
// (g_GameInfo_Texts), one per line "<id> <text>"; lines without a blank skipped.
void load_game_info_strings(Game& game);

} // namespace ig2
