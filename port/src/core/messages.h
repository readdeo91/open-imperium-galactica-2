// The message screen: the message index (uzenetek\uzenetek.txt) and the
// message animations.
#pragma once

#include "core/game_fwd.h"

namespace ig2 {

// ResetMessageSystem (0x4d45c0): the index of messages, 0x44-byte records from
// g_MsgIndex_Sender - 7 (0x9e3100): +0 id (atoi of the line's first 5 chars), +4..+6
// three "II" flags, +7 20 bytes, +0x1b 20 bytes, +0x2f the text after column 0x33 (up
// to 20 bytes kept). A line not starting with a digit is skipped.
void reset_message_system(Game& game);

// InitMessageAnimations (0x4d5af0): the message screen's state, the index, and
// the player's message animation file (text\uzenetanim<race>.txt for empires 1, 3,
// 5, else 1) read whole.
void init_message_animations(Game& game);

} // namespace ig2
