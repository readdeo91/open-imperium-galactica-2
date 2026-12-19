#pragma once

#include <string>

namespace ig2 {

struct Game;

// Console_ProcessCommand (0x4ba740): the cheat console's line, typed after Enter in
// cheat mode (g_CheatMode 0x99c68c or g_DebugMode 0x99c68d). The commands are tried in
// the original's order with its compares: _strcmpi for whole words, strnicmp with the
// length the original pushes for prefixes (so "kil" kills, "des" is dest, and "destroy"
// and "desynch" never get past it). The ones that need what the port does not have
// (the story scripts, the editors, the memory manager, the tutorial recorder, the
// network) go to not_ported.
void console_process_command(Game& game, const std::string& line);

} // namespace ig2
