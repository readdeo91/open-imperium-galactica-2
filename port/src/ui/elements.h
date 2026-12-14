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

class Assets;

// CreateUIElement (0x4e00a0)(number, mask, x, y, w, h, tooltip, type, flags)
void create_ui_element(Game& game, int number, int mask, int x, int y, int w, int h, const char* tooltip, uint8_t type,
                       uint32_t flags);
// SetUIElementText (0x4e0150): the tooltip
void set_ui_element_text(Game& game, int number, const char* text);
// UpdateUIElementPosition (0x4e0190)(number, x, y, w, h): w and h only when >= 0
void update_ui_element_position(Game& game, int number, int x, int y, int w, int h);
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

// UI_SetClickMask (0x496910)(image): the screen's click mask (g_UI_MaskPixels,
// 640 bytes a row, one a pixel) is that UI image's. The masks are .RAW images
// (UIImage_Load 0x496380: the file under screen\, its first 800 bytes skipped, then
// 640 x 480 bytes).
void set_click_mask(Game& game, Assets& assets, int image);

// UI_FindElementAtMouse (0x4dff00): the lowest id from 1 to g_UI_ElementCount + 0x1e
// that is enabled and holds the mouse (g_LastMouseX / Y): by its rectangle, or, with
// a mask value, where the screen's click mask has that value. 0 for none. Without a
// mask (g_UI_MaskResource 0, or none loaded) or with the mouse off the screen the
// original compares with whatever ecx held; the port takes 0, which no mask element
// has.
int find_ui_element_at_mouse(Game& game);

} // namespace ig2::ui
