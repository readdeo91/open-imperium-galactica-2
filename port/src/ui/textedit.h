// The text being edited (g_TextEdit_*): the buffer it writes into and Input_HandleKeys'
// (0x4bdc40) editing keys.
#pragma once

#include <cstdint>

namespace ig2 {
struct Game;
}

namespace ig2::ui {

// g_TextEdit_Buffer (0x996964) holds a pointer: an address of the original's memory
// (a planet's name, the console line) or, for a fleet's name, g_Fleets + fleet * 0x80.
// The port keeps the fleets in Game::fleets, so that one is written as
// kTextEditFleets + fleet * 0x80.
constexpr uint32_t kTextEditFleets = 0xf0000000u;

// the buffer g_TextEdit_Buffer points at (room for g_TextEdit_MaxLen + 2 bytes)
char* text_edit_buffer(Game& game);

// Input_HandleKeys' editing keys (a key down, type 1): Backspace (8), End (0x23),
// Home (0x24), Left (0x25), Right (0x27), Delete (0x2e). Enter and Escape are the
// caller's (what they do depends on the screen).
void text_edit_key(Game& game, int code);

// a typed character (type 0): above 0x1f and not 0x81; field 0x98 takes only
// letters, digits and '_' (Space becomes '_'). The first one replaces the text when
// g_TextEdit_ReplaceOnType is set. Inserted at the cursor while the cursor is below
// g_TextEdit_MaxLen; a text already MaxLen - 1 long loses its last character.
void text_edit_char(Game& game, int code);

} // namespace ig2::ui

namespace ig2::ui {
class Draw2D;
class Text;

// the edited text as Starmap_FleetCallback draws it (0x5bf057): with
// g_TextEdit_ReplaceOnType a box in colour 0x27 behind it (one pixel around the text's
// width); the text (g_TextEdit_X / Y, MaxLen, Font, Color); and, while g_UI_Blink200
// is on, the cursor: a 2-pixel bar in colour 1 under the character at the cursor
// (under the last place once the cursor reaches MaxLen).
void draw_text_edit(Game& game, Draw2D& draw, Text& text);
} // namespace ig2::ui
