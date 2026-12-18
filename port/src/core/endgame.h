// The end of a game: the win (Game_Win), the way back to the main menu
// (Net_ExitToMainScreen) and the scenarios' high scores, which the original keeps in
// its registry key ("<scenario>point00".."09", "<scenario>name00".."09" and
// "<scenario>crc"), with text\fabscr.txt's scores as the defaults.
#pragma once

#include "core/game_fwd.h"

#include <string>

namespace ig2 {

// Net_ExitToMainScreen (0x4e8fa0): the session ends. A single game only clears the
// session's flags (the info socket is never opened); the network game's sockets are
// not ported.
void net_exit_to_main_screen(Game& game);

// Game_Win (0x522160)(videos): with a game on, the session ends, the race's win
// videos play (with `videos`; not ported), the main menu is asked for (view 0xf) and a
// .dsc scenario's time, when it makes the high scores, waits for the player's name
// (g_HighScore_Pending, g_HighScore_Time).
void game_win(Game& game, bool videos);

// The player's empire is gone (HandleEmpireDefeat's player path): the session ends,
// the lose videos play (not ported) and the main menu is asked for.
void game_lose(Game& game);

// A scenario's ten high scores (ticks, lower is better; 0 an empty place) and names,
// as a g_ScenarioList entry holds them at +0x40 and +0x68.
struct HighScores {
    int scores[10] = {};
    std::string names[10];
};

// Scenario_LoadHighScores (0x52aa44)(name, entry): the registry's scores when all ten
// are there and their crc matches; otherwise fabscr.txt's ("scenario/name:score" lines,
// the score x 50).
void load_high_scores(Game& game, const std::string& scenario, HighScores& out);

// Scenario_SaveHighScores (0x52a7be)(name, entry): the ten scores and names and their crc.
void save_high_scores(Game& game, const std::string& scenario, const HighScores& in);

// HighScore_Qualifies (0x52b188)(name, ticks): a place is empty or holds a longer time.
bool high_score_qualifies(Game& game, const std::string& scenario, int ticks);

// HighScore_Add (0x52b329)(name, player, ticks): the time goes in before the first longer
// one (or in the first empty place), the rest move down, and the scores are saved.
void high_score_add(Game& game, const std::string& scenario, const std::string& player, int ticks);

} // namespace ig2
