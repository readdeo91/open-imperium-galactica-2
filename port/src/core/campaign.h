// The story data every new game loads (InitCampaignSettings 0x5d2c90 and the
// story.cpp loaders): text\fleet.txt, values.txt, building.txt, designs.txt.
//
// The lines are parsed with MFC CString operations (Mid, Left) and atoi; "white
// space" between values is ' ', '\t' or ','. Kept: a fleet line's "HOSHAJO<n>" design
// becomes n - 8; a design colour line takes its id from g_Campaign_ColonyDefaultValue
// when the line's *first* char (not the first non-blank one) is not a digit.
#pragma once

#include "core/game_fwd.h"

#include <string>
#include <vector>

namespace ig2 {

// atoi as the original's C runtime: leading isspace chars, a sign, digits;
// overflow wraps.
int crt_atoi(const char* s);

// TextFile_Open + TextBuffer_ReadLine: the lines of a data file ("text\" is put in
// front of a name with no path). A line ends at '\r'; one '\n' after it is skipped.
std::vector<std::string> read_text_lines(Game& game, const std::string& name);

void init_campaign_settings(Game& game);

} // namespace ig2
