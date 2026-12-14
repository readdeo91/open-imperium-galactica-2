// The game program's options and the top bar's time buttons.
#pragma once

namespace ig2 {
struct Game;
}

namespace ig2::ui {

// Options_SetDefaults (0x4ea8a0): the options of a fresh install (music and sound 100,
// gamma 50, save slot 1, Auto Save on, building names, shadows, roads, effects,
// weather on, building resolution 2, hi-res vectors, fog resolution 2, radar range on,
// graphics preset 2; the debug switches off). Not ported: the player name (empty), the
// IRC server file, Options_ReadSwitchValues (the options screen's switches). The
// original then reads the registry (Options_LoadFromRegistry); the port has none, so
// these are the options. They are not game state: a save does not carry them, so the
// program sets them after loading one.
void options_set_defaults(Game& game);

// The top bar's time buttons in single player (in InitializeApplication 0x4c17a0's
// input pass, g_UI_HoverElementID): element 2 toggles the pause, 3..5 set speed
// setting 1..3 and unpause, when the screen is below 13 and not 10 and the space
// battle has not locked the speed. A speed button does nothing when the game runs at
// that speed already.
void top_bar_time_button(Game& game, int element);

} // namespace ig2::ui
