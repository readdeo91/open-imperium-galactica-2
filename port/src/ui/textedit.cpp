#include "ui/textedit.h"

#include "core/game.h"
#include "core/memory.h"

#include <cstring>

namespace ig2::ui {

namespace {
constexpr uint32_t kReplace = 0x9828ec, kMaxLen = 0x990064, kCursor = 0x993a18, kField = 0x99658c,
                   kBuffer = 0x996964;
} // namespace

char* text_edit_buffer(Game& game)
{
    Memory& m = game.mem;
    const uint32_t p = m.at<uint32_t>(kBuffer);
    const std::size_t room = static_cast<std::size_t>(m.at<int32_t>(kMaxLen) > 0 ? m.at<int32_t>(kMaxLen) : 0) + 2;
    if (p >= kTextEditFleets)
        return reinterpret_cast<char*>(game.fleet(static_cast<int>((p - kTextEditFleets) / 0x80)));
    return reinterpret_cast<char*>(m.ptr(p, room));
}

void text_edit_key(Game& game, int code)
{
    Memory& m = game.mem;
    char* b = text_edit_buffer(game);
    int32_t& cur = m.at<int32_t>(kCursor);
    uint8_t& replace = m.at<uint8_t>(kReplace);
    const auto len = [&] { return static_cast<int>(std::strlen(b)); };
    // the character at the cursor out: the rest moved down one, the last one cleared
    const auto remove_at_cursor = [&] {
        for (int u = cur; u <= len() - 2; u++)
            b[u] = b[u + 1];
        b[len() - 1] = '\0';
    };
    switch (code) {
    case 0x08: // Backspace: everything when the text is to be replaced
        if (!replace) {
            if (cur > 0) {
                cur--;
                remove_at_cursor();
            }
        } else {
            cur = 0;
            replace = 0;
            b[0] = '\0';
        }
        break;
    case 0x23: // End
        replace = 0;
        cur = len();
        break;
    case 0x24: // Home
        replace = 0;
        cur = 0;
        break;
    case 0x25: // Left
        replace = 0;
        if (cur > 0)
            cur--;
        break;
    case 0x27: // Right
        replace = 0;
        if (cur < len())
            cur++;
        break;
    case 0x2e: // Delete (on a text to be replaced, all of it first)
        if (replace) {
            b[0] = '\0';
            cur = 0;
            replace = 0;
        }
        if (cur < len())
            remove_at_cursor();
        break;
    default: break;
    }
}

void text_edit_char(Game& game, int code)
{
    Memory& m = game.mem;
    if (code <= 0x1f || code == 0x81)
        return;
    if (m.at<int32_t>(kField) == 0x98) {
        if (code == 0x20)
            code = 0x5f;
        else if (!((code >= 0x61 && code <= 0x7a) || (code >= 0x41 && code <= 0x5a) || (code >= 0x30 && code <= 0x39) ||
                   code == 0x5f))
            return;
    }
    char* b = text_edit_buffer(game);
    int32_t& cur = m.at<int32_t>(kCursor);
    if (m.at<uint8_t>(kReplace)) {
        b[0] = '\0';
        cur = 0;
        m.at<uint8_t>(kReplace) = 0;
    }
    const int max = m.at<int32_t>(kMaxLen);
    if (cur >= max)
        return;
    int e = max - 1;
    if (static_cast<int>(std::strlen(b)) < e)
        e = static_cast<int>(std::strlen(b));
    const int end = e;
    for (int u = e; u - 1 >= cur; u--)
        b[u] = b[u - 1];
    b[end + 1] = '\0';
    b[cur] = static_cast<char>(code);
    cur++;
}

} // namespace ig2::ui

#include "ui/draw2d.h"
#include "ui/text.h"

namespace ig2::ui {

void draw_text_edit(Game& game, Draw2D& draw, Text& text)
{
    Memory& m = game.mem;
    const int font = m.at<int32_t>(0x993e64), x = m.at<int32_t>(0x992ce0), y = m.at<int32_t>(0x992ce4);
    const int cw = m.at<int32_t>(0x6d2c7c + static_cast<uint32_t>(font) * 4); // the font's character width
    const int ch = m.at<int32_t>(0x6d2c90 + static_cast<uint32_t>(font) * 4); // and height
    const char* b = text_edit_buffer(game);
    if (m.at<uint8_t>(kReplace))
        draw.colored_box(x - 1, y - 1, static_cast<int>(std::strlen(b)) * cw + 2, ch + 2, 0x27, false);
    const int max = m.at<int32_t>(kMaxLen);
    text.draw(b, x, y, max, font, 4, m.at<int32_t>(0x990c18));
    if (m.at<uint8_t>(0x99c55d)) { // g_UI_Blink200
        const int cur = m.at<int32_t>(kCursor);
        if (cur < max)
            draw.colored_box(cw * cur + x, ch + y, cw, 2, 1, false);
        else
            draw.colored_box((max - 1) * cw + x, ch + y, cw, 2, 1, false);
    }
}

} // namespace ig2::ui
