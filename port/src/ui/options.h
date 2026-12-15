// The game program's options and the top bar's time buttons.
#pragma once

#include <cstdint>

namespace ig2 {
struct Game;
}

namespace ig2::ui {

// Options_SetDefaults (0x4ea8a0): the options of a fresh install (music and sound 100,
// gamma 50, save slot 1, Auto Save on, building names, shadows, roads, effects,
// weather on, building resolution 2, hi-res vectors, fog resolution 2, radar range on,
// graphics preset 2; the debug switches off), then InitializeScriptEngine's switch
// labels and Options_ReadSwitchValues. Not ported: the player name (empty), the IRC
// server file. The original then reads the registry (Options_LoadFromRegistry); the
// port has none, so these are the options, and what the options screen changes is not
// kept past the program's run. They are not game state: a save does not carry them, so
// the program sets them after loading one.
void options_set_defaults(Game& game);

// The options screen's switch table (g_OptionSwitches_*, 16 records of 0x22c bytes
// from 0x6e56a0: +0 the label, +0x100 the registry name, +0x200 enabled, +0x204 value,
// +0x208 its largest value, +0x20c the tab, +0x210 the option's id, +0x214 the switch
// it depends on (its id; negative: on while that one is off), +0x218 set by the
// graphics presets, +0x21c..+0x224 the low, medium and high presets' values, +0x228
// usable in a network game).
uint32_t option_switch(int n);
// InitializeScriptEngine (0x4e95a0): the labels, texts (0xd, 2, 1..16)
void options_init_switch_labels(Game& game);
// Options_UpdateSwitchEnabled (0x4e9a90): each switch's enabled flag from its
// dependency (off in a network game unless +0x228)
void options_update_switch_enabled(Game& game);
// Options_ReadSwitchValues (0x4e9b80): the switches' values from the options
void options_read_switch_values(Game& game);
// Options_SaveTableToRegistry (0x4ea190): the options from the switches' values (the
// registry writes are not ported), then Options_UpdateSwitchEnabled
void options_apply_switch_table(Game& game);

// The top bar's time buttons in single player (in InitializeApplication 0x4c17a0's
// input pass, g_UI_HoverElementID): element 2 toggles the pause, 3..5 set speed
// setting 1..3 and unpause, when the screen is below 13 and not 10 and the space
// battle has not locked the speed. A speed button does nothing when the game runs at
// that speed already.
void top_bar_time_button(Game& game, int element);

} // namespace ig2::ui
