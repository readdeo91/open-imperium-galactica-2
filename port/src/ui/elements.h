// The mouse UI elements (mouse.cpp in the original): the rectangles and click-mask
// values a screen hit-tests the mouse against. The table is the original's, in the
// game's memory image: 0x80-byte records by id (element number + 0x1e) from
// g_UIElementsByID_X 0xa03b98: +0 x, +4 y, +8 width, +0xc height, +0x10 tooltip (99
// characters at most), +0x74 type (nonzero: a held button), +0x78 flags (0x40:
// disabled), +0x7c mask value (0: hit by its rectangle).
#pragma once

#include <cstdint>

namespace ig2 {
struct Game;
}

namespace ig2::ui {

// CreateUIElement (0x4e00a0)(number, mask, x, y, w, h, tooltip, type, flags)
void create_ui_element(Game& game, int number, int mask, int x, int y, int w, int h, const char* tooltip, uint8_t type,
                       uint32_t flags);
// SetUIElementText (0x4e0150): the tooltip
void set_ui_element_text(Game& game, int number, const char* text);
// EnableUIElement (0x4e02a0): on clears flag 0x40, off sets it
void enable_ui_element(Game& game, int number, bool on);
// HideUIElement (0x4e0210) clears flag 0x40 and ShowUIElement (0x4e01f0) sets it: the
// names say the opposite of what they do, as in the original's naming
void hide_ui_element(Game& game, int number);
void show_ui_element(Game& game, int number);
// HideUIElementRange (0x4e0230) clears flag 0x40 of elements first..last;
// UI_DisableElementRange (0x4e0270) sets it
void hide_ui_element_range(Game& game, int first, int last);
void disable_ui_element_range(Game& game, int first, int last);

// UI_FindElementAtMouse (0x4dff00): the lowest id from 1 to g_UI_ElementCount + 0x1e
// that is enabled and holds the mouse (g_LastMouseX / Y): by its rectangle, or, with
// a mask value, where the screen's click mask has that value. 0 for none. The port
// has no click masks yet: the original then compares with whatever ecx held, here 0,
// which no mask element has.
int find_ui_element_at_mouse(Game& game);

} // namespace ig2::ui
