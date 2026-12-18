#pragma once
// The tutorial's script player (Ig2\tutorial.cpp): Tutorial_StartScript (0x64fb00),
// ClearTutorialData (0x64fa20), ParseTutorialScript (0x64fec0, the script's tags),
// Tutorial_Update (0x6554f0, the waits, the text box's typing), Tutorial_CheckCountEvents,
// Tutorial_CountPlayerTanks, TutorialRec_LoadMouse and the replay of the recorded mouse
// and keys (Tutorial_RecordOrReplayInput, Input_PopKeyEvent's tutorial branch).
// The state is the original's globals in the memory image (0xbc8000..0xbca360); the
// script and the mouse recording are heap buffers in Game (tutorial_script,
// tutorial_mouse). The recorder (TutorialRec_StopAndSave) and the speech are not ported.

#include "core/game_fwd.h"
#include <string>

namespace ig2 {

// Tutorial_StartScript(name, chapter): tutorial/main/script/<name>.tut, played from
// <SEEKCHAPTER>'s "Chapter <chapter>"
void tutorial_start_script(Game& game, const std::string& name, int chapter);
// ClearTutorialData(duck_off): the tutorial ends (only while one plays or waits)
void clear_tutorial_data(Game& game, bool duck_off);
// Tutorial_Update: one 10 ms tick (the main loop's, after the screens' ticks)
void tutorial_update(Game& game);
// Tutorial_RecordOrReplayInput: one 10 ms tick (after Input_HandleKeys); the replay of
// a <PLAYMOUSE> recording into the mouse state
void tutorial_record_or_replay_input(Game& game);
// Input_PopKeyEvent's tutorial branch (a tutorial playing, not on the options): the
// recording's next key of this frame into g_Input_KeyEventType / g_Input_KeyCode
bool tutorial_pop_key_event(Game& game);
// Starmap_ReleaseCameraKeys, Input_ClearKeyQueue and ColonyCam_ReleaseKeys: what
// Tutorial_SignalEvent and the count events do when the player's wait ends
void tutorial_release_input(Game& game);
// Tutorial_CountPlayerTanks: the player's fleets' tank stacks and every planet's tanks
int tutorial_count_player_tanks(Game& game);
// UI_ShowNotice (0x5ae7a0): a line onto the notice board (the board scrolls)
void ui_show_notice(Game& game, const std::string& text, int colour);

} // namespace ig2
