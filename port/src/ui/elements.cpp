#include "ui/elements.h"

#include "core/game.h"
#include "core/memory.h"

#include <cstring>

namespace ig2::ui {

namespace {
constexpr uint32_t kById = 0xa03b98; // g_UIElementsByID_X

uint32_t rec(int number)
{
    return kById + static_cast<uint32_t>(number + 0x1e) * 0x80;
}
} // namespace

void create_ui_element(Game& game, int number, int mask, int x, int y, int w, int h, const char* tooltip, uint8_t type,
                       uint32_t flags)
{
    Memory& m = game.mem;
    const uint32_t r = rec(number);
    m.at<int32_t>(r) = x;
    m.at<int32_t>(r + 4) = y;
    m.at<int32_t>(r + 8) = w;
    m.at<int32_t>(r + 0xc) = h;
    m.at<uint8_t>(r + 0x74) = type;
    m.at<uint32_t>(r + 0x78) = flags;
    m.at<int32_t>(r + 0x7c) = mask;
    // the original asserts strlen < 100 (MOUSESZOVEGHOSSZ) and copies it whole
    set_ui_element_text(game, number, tooltip);
}

void set_ui_element_text(Game& game, int number, const char* text)
{
    Memory& m = game.mem;
    const std::size_t n = std::strlen(text);
    for (std::size_t i = 0; i <= n; i++)
        m.at<char>(rec(number) + 0x10 + static_cast<uint32_t>(i)) = text[i];
}

void enable_ui_element(Game& game, int number, bool on)
{
    uint32_t& f = game.mem.at<uint32_t>(rec(number) + 0x78);
    f = on ? (f & 0xbf) : (f | 0x40);
}

void hide_ui_element(Game& game, int number)
{
    uint32_t& f = game.mem.at<uint32_t>(rec(number) + 0x78);
    f &= 0xbf;
}

void show_ui_element(Game& game, int number)
{
    game.mem.at<uint32_t>(rec(number) + 0x78) |= 0x40;
}

void hide_ui_element_range(Game& game, int first, int last)
{
    for (int n = first; n <= last; n++)
        game.mem.at<uint32_t>(rec(n) + 0x78) &= 0xbf;
}

void disable_ui_element_range(Game& game, int first, int last)
{
    for (int n = first; n <= last; n++)
        game.mem.at<uint32_t>(rec(n) + 0x78) |= 0x40;
}

int find_ui_element_at_mouse(Game& game)
{
    Memory& m = game.mem;
    const int mx = m.at<int32_t>(0xa03b7c), my = m.at<int32_t>(0xa03b78); // g_LastMouseX / Y
    const int32_t mask = 0; // the click mask's byte under the mouse: no masks yet
    int found = 0;
    for (int id = m.at<int32_t>(0xa03b84) + 0x1e; id > 0; id--) { // g_UI_ElementCount
        const uint32_t r = kById + static_cast<uint32_t>(id) * 0x80;
        const int32_t flags = m.at<int32_t>(r + 0x78);
        if (flags >= 0x40)
            continue;
        if (m.at<int32_t>(r + 0x7c) == 0) {
            const int x = m.at<int32_t>(r), y = m.at<int32_t>(r + 4);
            if (x <= mx && mx <= x - 1 + m.at<int32_t>(r + 8) && y <= my && my <= y - 1 + m.at<int32_t>(r + 0xc))
                found = id;
        } else if (m.at<int32_t>(r + 0x7c) == mask)
            found = id;
    }
    return found;
}

} // namespace ig2::ui
