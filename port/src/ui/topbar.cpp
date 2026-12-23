#include "ui/topbar.h"

#include "core/game.h"
#include "core/grwar.h"
#include "core/memory.h"
#include "core/trade.h"
#include "core/designs.h"
#include "ui/elements.h"
#include "ui/outbox.h"
#include "ui/textedit.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace ig2::ui {

namespace {
int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

std::string number(int v)
{
    char b[32];
    std::snprintf(b, sizeof b, "%d", v); // g_Str_FmtD_6d1834
    return b;
}
} // namespace

void TopBar::sprite(int id, int frame)
{
    Memory& m = game_.mem;
    const uint32_t r = 0x6d2d08u + static_cast<uint32_t>(id - 1000) * 0x38; // g_SharedSpriteTable
    const auto f = [&](int k) { return m.at<int32_t>(r + static_cast<uint32_t>(k) * 4); };
    // ((frame - 1) % frames a row): a record of 0 frames a row would fault, as there;
    // frame 1 (Sprite_DrawFirstFrame) is the record's own place, without the division
    if (frame == 1) {
        draw_.tiled(f(9), f(0), f(1), f(2), f(3), f(4), f(5), true);
        return;
    }
    if (f(8) == 0)
        return;
    draw_.tiled(f(9), ((frame - 1) % f(8)) * f(6) + f(0), ((frame - 1) / f(8)) * f(7) + f(1), f(2), f(3), f(4), f(5), true);
}

bool TopBar::planet_occupied_by_player() const
{
    return grwar_get_winner(game_, game_.mem.at<int32_t>(0x982960)) == -1; // g_CurrentPlanetID
}

bool TopBar::story_msg_any_pending() const
{
    const Memory& m = game_.mem;
    const int n = m.at<int32_t>(0x9e09a8); // g_StoryMsg_Count
    for (int i = 0; i < n; i++)
        if (!m.at<uint8_t>(0x9dd46c + static_cast<uint32_t>(i) * 0x88)) // g_StoryMsg_Done
            return true;
    return false;
}

// The test written out again in each of these functions: on the battle screen (11)
// and on the colony screen (3) of a planet the player holds by force, and on the
// network screen (13) with a message queued or a planet invaded, only with the cheat;
// on the network screen otherwise always; else (and with the cheat) unless the
// messages screen (10) is still answering or animating.
bool TopBar::buttons_usable() const
{
    const Memory& m = game_.mem;
    const int view = m.at<int32_t>(0x99c008);
    const bool cheat = m.at<uint8_t>(0x99c68c) != 0;
    if (view == 0xb || (view == 3 && planet_occupied_by_player())) {
        if (!cheat)
            return false;
    } else if (view == 0xd) {
        if (!m.at<uint8_t>(0x96f28c) && !m.at<uint8_t>(0x96e464)) // g_Multiplayer_MessageQueueCount, g_Planet_IsUnderInvasion
            return true;
        if (!cheat)
            return false;
    }
    return view != 10 || (m.at<int32_t>(0x9f3af0) == 0 && m.at<uint8_t>(0x9e30c4) != 0); // g_MsgAnswer_Count, g_MessageUI_AnimationCompleteFlag
}

void TopBar::create_elements()
{
    Memory& m = game_.mem;
    m.at<int32_t>(0xa03b84) = 0; // g_UI_ElementCount
    // every element from id 0x96 down to 1 (the loop stops above 0xa03c0f)
    for (uint32_t a = 0xa03b98 + 0x96 * 0x80 + 0x78; a > 0xa03c0f; a -= 0x80)
        m.at<uint32_t>(a) = 0x40;
    const auto t = [&](int i) { return game_.text.get(0x12, 1, i).c_str(); };
    create_ui_element(game_, -0x1c, 0, 0, 0, 0xf, 0x12, t(1), 1, 1);     // pause
    create_ui_element(game_, -0x1b, 0, 0xf, 0, 0xf, 0x12, t(2), 1, 1);   // speed 1
    create_ui_element(game_, -0x1a, 0, 0x1e, 0, 0x14, 0x12, t(3), 1, 1); // speed 2
    create_ui_element(game_, -0x19, 0, 0x32, 0, 0x18, 0x12, t(4), 1, 1); // speed 3
    create_ui_element(game_, -0x18, 0, 0x26b, 0, 0x15, 0x14, t(5), 0, 1); // the screen list
    create_ui_element(game_, -0x17, 0, 0x10e, 0, 0x143, 0x12, t(6), 0, 1); // the messages
    create_ui_element(game_, -0x16, 0, 0x256, 0, 0x15, 0x14, t(7), 0, 1);  // research
    m.at<uint8_t>(0xa9d5f0) = 0; // g_TopBar_ScreenMenuOpen
    m.at<uint8_t>(0xa9d5d8) = 0; // g_TopBar_ResearchMenuOpen
    m.at<uint8_t>(0xa9d5d9) = 0; // g_TopBar_MessageListOpen
}

void TopBar::update_buttons()
{
    Memory& m = game_.mem;
    disable_ui_element_range(game_, -0x1d, -0x15);
    const int view = m.at<int32_t>(0x99c008);
    const bool mp_queue = m.at<uint8_t>(0x96f28c) != 0;
    if (view == 0xd ? mp_queue : view > 0xd)
        return;
    hide_ui_element_range(game_, -0x1c, -0x19); // the time buttons take the mouse
    enable_ui_element(game_, -0x18, !mp_queue && buttons_usable());
    hide_ui_element(game_, -0x17);
    // the messages button's tooltip: s_text 0x12/1/8 when a story message waits, then 9
    std::string tip;
    if (view != 10 && story_msg_any_pending() && buttons_usable())
        tip = game_.text.get(0x12, 1, 8);
    tip += game_.text.get(0x12, 1, 9);
    set_ui_element_text(game_, -0x17, tip.c_str());
    // research: something the player can research (item status 3 or 4)
    const int player = m.at<int32_t>(0x6d2c68);
    int can = 0;
    for (int i = 0; i < 0xc0; i++) {
        const uint8_t s = m.at<uint8_t>(0x982e91 + static_cast<uint32_t>(player) + static_cast<uint32_t>(i) * 0x114);
        if (s == 3 || s == 4)
            can++;
    }
    enable_ui_element(game_, -0x16, can > 0 && buttons_usable());
    show_ui_element(game_, -0x15);
}

void TopBar::status_bar_tick()
{
    Memory& m = game_.mem;
    if (m.at<uint8_t>(0x96e31c) && m.at<int32_t>(0x99658c) == 1) // editing in the bar
        return;
    if (m.at<uint8_t>(0x990a61) || m.at<uint8_t>(0x96e40c)) // g_ViewSwitchPending, g_UI_AnimInProgress
        return;
    // a timed status message: shown for 300 ticks
    if (m.at<char>(0xa9db8c) != m.at<char>(0xa9dd3c)) {
        if (++m.at<int32_t>(0xa9dd24) < 0x12d) // g_StatusMessage_Ticks
            return;
        m.at<char>(0xa9db8c) = 0;
        return;
    }
    // no new notification while a story message waits where it is shown
    const int view = m.at<int32_t>(0x99c008);
    bool tanks_test = true;
    if (view == 0xb && !m.at<uint8_t>(0x99c582)) {
        tanks_test = false;
    } else if (view != 10 && view != 0xd) {
        if (story_msg_any_pending()) {
            bool to_tanks = false;
            if (view == 0xb || (view == 3 && planet_occupied_by_player()))
                to_tanks = !m.at<uint8_t>(0x99c68c);
            if (!to_tanks) {
                if (view != 10)
                    return;
                if (m.at<int32_t>(0x9f3af0) == 0 && m.at<uint8_t>(0x9e30c4) != 0)
                    return;
                tanks_test = false;
            }
        }
    }
    if (tanks_test && view == 3 && m.at<int32_t>(0xba144c) != 0)
        return;
    char* text = &m.at<char>(0xa9dc5c);        // g_StatusBar_Text
    float& pos = m.at<float>(0xa9dd30);        // g_StatusBar_ScrollPos
    float& speed = m.at<float>(0xa9dd2c);      // g_StatusBar_ScrollSpeed
    float& centre = m.at<float>(0xa9dd28);     // g_StatusBar_CentrePos
    // the line on show has scrolled past (or there is none): the next one
    if (!(pos < static_cast<float>(static_cast<int>(std::strlen(text)))) || text[0] == 0) {
        int32_t& count = m.at<int32_t>(0xa9dc54); // g_StatusBar_QueueCount
        if (count < 1) {
            text[0] = 0;
        } else {
            const uint32_t first = 0xa9d908; // g_StatusBar_Queue
            pos = -53.0f;
            std::strcpy(text, &m.at<char>(first));
            m.at<uint8_t>(0xa9db88) = m.at<uint8_t>(first + 0x3c); // g_StatusBar_TextUrgent
            const std::size_t len = std::strlen(text);
            speed = static_cast<float>(std::sqrt(static_cast<double>(len + 0x35) * 0.0146));
            centre = -static_cast<float>(static_cast<double>(static_cast<float>(0x35 - static_cast<uint32_t>(len))) / 2.0);
            // its spoken version, SOUNDS\SCROLL_HUMAN_%04d.WAV (SCROLL_BRUTAL_ for empire
            // 5), except messages 1, 0x14, 0x15 and 0x1a: no sound yet
            count--;
            for (int k = 0; k < count; k++)
                std::memmove(m.ptr(first + static_cast<uint32_t>(k) * 0x40, 0x40), m.ptr(first + static_cast<uint32_t>(k + 1) * 0x40, 0x40), 0x40);
        }
    }
    if (text[0] == 0)
        return;
    // in from the right, slowing to the centre (to at least 0.02), 400 ticks still,
    // then out to the left speeding up
    if (centre <= pos) {
        if (pos == centre) {
            speed = static_cast<float>(static_cast<double>(speed) - 1.0);
            if (speed == 0.0f) {
                speed = 0.2f;
                pos = static_cast<float>(static_cast<double>(pos) + 0.01);
                return;
            }
        } else {
            pos = speed + pos;
            speed = static_cast<float>(static_cast<double>(speed) + 0.0146);
        }
    } else {
        pos = speed + pos;
        speed = static_cast<float>(static_cast<double>(speed) - 0.0146);
        if (speed < 0.02f)
            speed = 0.02f;
        if (centre <= pos) {
            pos = centre;
            speed = 400.0f;
        }
    }
}

void TopBar::draw_status_icons()
{
    Memory& m = game_.mem;
    const int view = m.at<int32_t>(0x99c008);
    if (view == 0xd && m.at<uint8_t>(0x99c68e)) // g_DemoMode
        return;
    if (m.at<uint8_t>(0x99c580)) // g_UI_TransitionActive
        return;
    if (view == 0xd ? m.at<uint8_t>(0x96f28c) != 0 : view > 0xd)
        return;
    // the screen list button, lit or grey
    sprite(0x3eb, buttons_usable() ? 1 : 2);
    const int player = m.at<int32_t>(0x6d2c68);
    int can = 0;
    for (int i = 0; i < 0xc0; i++) {
        const uint8_t s = m.at<uint8_t>(0x982e91 + static_cast<uint32_t>(player) + static_cast<uint32_t>(i) * 0x114);
        if (s == 3 || s == 4)
            can++;
    }
    // the research button: 1 nothing being researched but something could be, 3
    // something being researched, else 2
    const int research = m.at<int32_t>(0x9930d0 + static_cast<uint32_t>(player) * 4); // g_EmpireActiveResearchID
    if (research == 0 && can > 0 && buttons_usable()) {
        sprite(0x3ed, 1);
        return;
    }
    if (research >= 1 && buttons_usable()) {
        sprite(0x3ed, 3);
        return;
    }
    sprite(0x3ed, 2);
}

void TopBar::draw_status_texts()
{
    Memory& m = game_.mem;
    const int view = m.at<int32_t>(0x99c008);
    if (view == 0xd && m.at<uint8_t>(0x99c68e))
        return;
    if (m.at<uint8_t>(0x99c580))
        return;
    if (view == 0xd ? m.at<uint8_t>(0x96f28c) != 0 : view > 0xd)
        return;
    if (m.at<uint8_t>(0xa9d5d9)) // g_TopBar_MessageListOpen
        draw_message_lines();
    draw_status_bar();
    draw();
    draw_menu_texts();
    int32_t& intensity = m.at<int32_t>(0x6ca1f0); // g_ColorIntensityMultiplier
    const auto blink = [&] {
        return ftol((std::sin(static_cast<double>(m.at<int32_t>(0x99c550)) / 100.0) + 1.0) * 50.0); // g_CurrentTickCount
    };
    // with no timed status message: the tanks message on the colony screen, or the
    // story message waiting, blinking where the status line is
    if (m.at<char>(0xa9db8c) == m.at<char>(0xa9d600)) { // g_StatusMessageBuffer's first byte
        bool shown = false;
        std::string s;
        bool story = true;
        if (view == 3) {
            if (m.at<int32_t>(0xba144c) != 0) { // g_Story_TanksTurnedMessage
                intensity = blink();
                s = game_.keyed.get(5, 0x215d); // StrTab_GetString(5, 0x215d)
                shown = true;
                story = false;
            }
        } else if (view == 10 || view == 0xd || (view == 0xb && !m.at<uint8_t>(0x99c582))) // g_IsNetworkGame
            story = false;
        if (story && story_msg_any_pending() && buttons_usable()) {
            intensity = blink();
            s = game_.text.get(0x12, 2, 1);
            shown = true;
        }
        if (shown) {
            text_.draw(s.c_str(), 0x10c, 7, 0x36, 2, 5, 6);
            intensity = 100;
        }
    }
    // an empire still in the game with no planet left: the warning and its days
    const int player = m.at<int32_t>(0x6d2c68);
    if (m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(player)) && m.at<int32_t>(0x99c5d4 + static_cast<uint32_t>(player) * 4) == 0) {
        text_.draw(game_.text.get(0x12, 2, 3).c_str(), 10, 0x1e, 0x28, 4, 4, 3);
        char b[200];
        std::snprintf(b, sizeof b, game_.text.get(0x12, 2, 2).c_str(), m.at<int32_t>(0x99c634 + static_cast<uint32_t>(player) * 4));
        text_.draw(b, 10, 0x32, 0x30, 4, 4, 3);
    }
}

void TopBar::draw()
{
    Memory& m = game_.mem;
    const int view = m.at<int32_t>(0x99c008);
    if (view == 0xd ? m.at<uint8_t>(0x96f28c) != 0 : view > 0xd)
        return;
    if (m.at<uint8_t>(0xad2bb0)) // g_Starmap_DrawingForCapture
        return;
    // the time buttons: pause, 1, 2, 3; the one in use (pause while paused) lit
    for (int i = 1; i <= 4; i++) {
        const int on = m.at<uint8_t>(0x990cf9) ? 1 : m.at<int32_t>(0x99bf40) + 1; // g_Game_Paused, g_GameSpeed_Setting
        sprite(0x3ef + i + (i != on ? 4 : 0), 1); // Sprite_DrawFirstFrame
    }
    draw_.tiled(0xe, 1, 1, 0x4a, 1, 0x20c, 0x12, true); // UIImage_Draw: the bar
    const int player = m.at<int32_t>(0x6d2c68);
    const std::string money = "$" + number(ftol(std::floor(get_empire_money(game_, player, 0) + 0.5)));
    text_.draw(money.c_str(), 0x4e, 4, 10, 3, 5, 0x21);
    if (m.at<uint8_t>(0x99c68c)) { // g_CheatMode: the budget pools 1..5 and their limits
        int y = 0x12;
        for (int i = 1; y < 0x3b; i++, y += 10) {
            const uint32_t k = static_cast<uint32_t>(i + player * 6) * 8;
            text_.draw(number(ftol(std::floor(m.at<double>(0x982990 + k)))).c_str(), 0x46, y, 10, 1, 6, 1);
            text_.draw(number(ftol(std::floor(m.at<double>(0x9932e0 + k)))).c_str(), 0x78, y, 10, 1, 6, 1);
        }
        // a network game's "mspeed: %d stock: %d": no network game yet
    }
    text_.draw(number(m.at<int32_t>(0x990458)).c_str(), 0xab, 4, 4, 3, 6, 0x21); // g_Game_CurrentYear
    text_.draw(":", 0xcd, 4, 1, 3, 6, 2);
    text_.draw(number(m.at<int32_t>(0x993284)).c_str(), 0xd7, 4, 2, 3, 6, 0x21); // g_Game_CurrentMonth
    text_.draw(":", 0xe9, 4, 1, 3, 6, 2);
    text_.draw(number(m.at<int32_t>(0x993f08)).c_str(), 0xf3, 4, 2, 3, 6, 0x21); // g_Game_CurrentDay
    // the text field being edited in the bar (g_TextEdit_Active, field 1: the console
    // line) and, while g_UI_Blink200 is on, its cursor: a 2-pixel bar in colour 1 under
    // the character at the cursor (the last place once it reaches MaxLen)
    if (m.at<uint8_t>(0x96e31c) && m.at<int32_t>(0x99658c) == 1) {
        const int font = m.at<int32_t>(0x993e64), x = m.at<int32_t>(0x992ce0), y = m.at<int32_t>(0x992ce4); // g_TextEdit_Font, X, Y
        const int max = m.at<int32_t>(0x990064);                                                          // g_TextEdit_MaxLen
        text_.draw(text_edit_buffer(game_), x, y, max, font, 4, m.at<int32_t>(0x990c18));                // g_TextEdit_Color
        if (m.at<uint8_t>(0x99c55d)) {
            const int cur = m.at<int32_t>(0x993a18); // g_TextEdit_Cursor
            const int cw = m.at<int32_t>(0x6d2c7c + static_cast<uint32_t>(font) * 4), ch = m.at<int32_t>(0x6d2c90 + static_cast<uint32_t>(font) * 4);
            draw_.colored_box(cw * (cur < max ? cur : max - 1) + x, ch + y, cw, 2, 1, false); // DrawColoredBox_Thunk
        }
    }
}

void TopBar::draw_status_bar()
{
    Memory& m = game_.mem;
    if (m.at<uint8_t>(0x96e31c) && m.at<int32_t>(0x99658c) == 1) // editing in the bar
        return;
    int32_t& left = m.at<int32_t>(0x993a30);
    int32_t& right = m.at<int32_t>(0x993a2c);
    int32_t& top = m.at<int32_t>(0x993a60);
    int32_t& bottom = m.at<int32_t>(0x993a5c);
    const int32_t l = left, r = right, t = top, b = bottom;
    const int sw = m.at<int32_t>(0x830794), sh = m.at<int32_t>(0x830790); // g_ScreenWidth / Height
    // the viewport around the status line: 270..593 x 5..16 in 640x480 units
    const auto clip = [&] {
        left = (sw * 0x10e - 0x10e) / 0x27f;
        right = (sw * 0x251 - 0x251) / 0x27f;
        top = (sh * 5 - 5) / 0x1df;
        bottom = (sh * 0x10 - 0x10) / 0x1df;
        m.at<int32_t>(0x993f2c) = right - left + 1; // g_Viewport_Width
        m.at<int32_t>(0x993f10) = bottom - top + 1; // g_Viewport_Height
    };
    const auto restore = [&] {
        left = l, right = r, top = t, bottom = b;
        m.at<int32_t>(0x993f2c) = r - l + 1;
        m.at<int32_t>(0x993f10) = b - t + 1;
    };
    if (m.at<char>(0xa9db8c) != m.at<char>(0xa9dd50)) {
        // a timed status message (g_StatusMessageBuffer), blinking every 20 ticks
        const int ticks = m.at<int32_t>(0xa9dd24); // g_StatusMessage_Ticks
        const int colour = (ticks / 0x14) % 2 == 0 ? 0 : 6;
        clip();
        if (ticks > 0)
            text_.draw(&m.at<char>(0xa9db8c), 0x10c, 7, 0x36, 2, 5, colour);
        restore();
        return;
    }
    // while a story message waits on a screen where UI_DrawStatusTexts shows it, no
    // notification scrolls
    const int view = m.at<int32_t>(0x99c008);
    bool check_tanks = true;
    if (view != 10) {
        bool story = true;
        if (view == 0xb) {
            if (!m.at<uint8_t>(0x99c582)) {
                story = false;
                check_tanks = false;
            }
        } else if (view == 0xd)
            story = false;
        if (story && story_msg_any_pending()) {
            const bool cheat = m.at<uint8_t>(0x99c68c) != 0;
            bool to_b542 = false;
            if (view == 0xb || (view == 3 && planet_occupied_by_player()))
                to_b542 = true;
            else if (view == 0xd) {
                if (!m.at<uint8_t>(0x96f28c) && !m.at<uint8_t>(0x96e464))
                    return;
                to_b542 = true;
            }
            if (to_b542 && !cheat) {
                // to the tanks test
            } else {
                if (view != 10)
                    return;
                if (m.at<int32_t>(0x9f3af0) == 0 && m.at<uint8_t>(0x9e30c4) != 0)
                    return;
                check_tanks = false;
            }
        }
    }
    if (check_tanks && view == 3 && m.at<int32_t>(0xba144c) != 0)
        return;
    // the notification (g_StatusBar_Text), scrolling in from the right behind 53 spaces
    if (m.at<char>(0xa9dc5c) == m.at<char>(0xa9dd54))
        return;
    const int pos = ftol(static_cast<double>((m.at<float>(0xa9dd30) + 53.0f) * 6.0f)); // g_StatusBar_ScrollPos
    char line[53 + 0xb4 + 1];
    std::memset(line, ' ', 53);
    line[53] = 0;
    std::strncat(line, &m.at<char>(0xa9dc5c), 0xb4);
    // strncpy(54) of what is left from pos / 6 - 1 on. The original's copy is not
    // ended when the line is longer, and pos / 6 - 1 is -1 at the start (a byte before
    // the spaces): the port ends the copy, and reads a space there.
    char shown[0x37] = {};
    const int from = pos / 6 - 1;
    for (int i = 0; i < 0x36; i++) {
        const int k = from + i;
        const char c = k < 0 ? ' ' : (k < static_cast<int>(sizeof line) ? line[k] : 0);
        shown[i] = c;
        if (!c)
            break;
    }
    int colour = 0x21;
    if (m.at<uint8_t>(0xa9db88)) { // g_StatusBar_TextUrgent: pulsing
        colour = 6;
        m.at<int32_t>(0x6ca1f0) = m.at<int32_t>(0x99314c); // g_UI_Pulse300
    }
    clip();
    text_.draw(shown, 0x10b - pos % 6, 7, 0x36, 2, 0xc, colour);
    m.at<int32_t>(0x6ca1f0) = 100;
    restore();
}

namespace {
constexpr uint32_t kItem = 0x982d38; // g_Item_Name: the items' records, 0x114 bytes each
uint32_t item_rec(int i) { return kItem + static_cast<uint32_t>(i) * 0x114; }
// g_TopBar_ResearchColumnOfGroup (0x6ef68c): the research list's column of each group
// of 16 items; i / 16 truncated towards zero, so -1 is group 0
int column_of(const Memory& m, int i) { return m.at<int32_t>(0x6ef68c + static_cast<uint32_t>(i / 16) * 4); }
std::string mem_text(const Memory& m, uint32_t a, std::size_t max)
{
    std::string s;
    for (std::size_t k = 0; k < max && m.at<char>(a + static_cast<uint32_t>(k)); k++)
        s += m.at<char>(a + static_cast<uint32_t>(k));
    return s;
}
} // namespace

bool TopBar::labs_enough(int item) const
{
    const Memory& m = game_.mem;
    if (m.at<int32_t>(0x9a3054) != 0) // g_Debug_ScenarioEdit
        return true;
    const uint32_t r = item_rec(item), l = 0x6da9a0 + static_cast<uint32_t>(m.at<int32_t>(0x6d2c68)) * 0x10; // g_Empire_LabCounts
    return m.at<uint8_t>(r + 0x31) <= m.at<int32_t>(l) && m.at<uint8_t>(r + 0x32) <= m.at<int32_t>(l + 4) &&
           m.at<uint8_t>(r + 0x33) <= m.at<int32_t>(l + 8);
}

int TopBar::research_money(int item) const
{
    const Memory& m = game_.mem;
    const int player = m.at<int32_t>(0x6d2c68);
    const uint32_t r = item_rec(item), race = static_cast<uint32_t>(m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(player))) * 4;
    const float pts = static_cast<float>(static_cast<float>(m.at<int32_t>(r + 0x38)) * m.at<float>(0x6bd09c + race)); // g_Race_ResearchPointsMult
    const float done = static_cast<float>(m.at<int32_t>(r + 0x58 + static_cast<uint32_t>(player) * 4)); // g_ResearchProgressArray
    int v = ftol(static_cast<double>(static_cast<long double>(pts - done) * m.at<float>(0x6bd060 + race) * // g_Race_ResearchCostMult
                                     static_cast<float>(m.at<int32_t>(r + 0x34)) / pts));
    if (m.at<uint8_t>(0x99c0a8 + static_cast<uint32_t>(player))) // g_ResearchProjectStatuses: double research
        v *= 2;
    return v;
}

// TopBar_HandleMenus (0x5594f0):
// - element 6, the screens: a right press goes to the starmap (not locked); a left
//   press opens the list at the mouse - 0x81, 0x14 and holds the hover, the item under
//   the mouse lit (16 a row, items 11 and 12 left out); let go on an item, its screen
//   is asked for (not the one on show, not a locked one). In the tutorial's wait 0x1c
//   the request is made only when the current planet's name differs from the
//   target's, after Tutorial_SignalEvent(0x1c).
// - element 7, the messages: a right press holds the message list open; a left press
//   (not on the messages screen) with story messages waiting asks for the messages
//   screen, except in the space battle, on a colony the player holds or in a
//   network message or invasion, unless the cheat is on (and then not on the
//   messages screen with answers open or its animation running).
// - element 8, research: held, the list of the researchable items (status 3), in
//   the three columns of their groups (102 apart from 0x140, 16 a row, as tall as the
//   longest column, moved up to fit the screen), the item under the mouse lit; let go
//   on an item with nothing being researched and the labs enough, the research
//   screen turns to it (ResearchUI_GoToTech) and command 0x2a starts it (on the
//   research screen with that item selected, its start button is pressed); let go on
//   the stop button under the list while researching, command 0x29 stops it.
// No button down: the research list shuts.
void TopBar::handle_menus()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const int hover_id = I(0x993e68), view = I(0x99c008), player = I(0x6d2c68);
    const int mx = I(0xa03b7c), my = I(0xa03b78);
    const bool left = B(0xa03b6a), pressed = B(0xa03b3b), released = B(0xa03b50);
    uint8_t& screen_open = B(0xa9d5f0);
    uint8_t& research_open = B(0xa9d5d8);
    uint8_t& list_open = B(0xa9d5d9);
    int32_t& item = I(0x992940); // g_TopBar_MenuHoverItem
    int32_t& menu_x = I(0x6d3168);
    int32_t& menu_y = I(0x6d316c);
    const int count = I(0x6ef580); // g_TopBar_ScreenMenuCount
    bool lock = false;
    const auto end = [&] {
        if (lock)
            B(0xa03b6c) = 1; // g_UI_HoverLocked
        if (!B(0xa03b40))    // g_Mouse_AnyButtonDown
            research_open = 0;
    };
    bool closed_screen_list = false;
    if (hover_id == 6) {
        if (!screen_open) {
            if (!left) {
                if (pressed && view != 2 && !B(0xbc968e)) // g_UI_ScreenLocked_Starmap
                    I(0x98fd50) = 2;                      // g_RequestedViewMode
                return end();
            }
            if (!pressed)
                return end();
        }
        if (released) {
            if (item > 0 && view != item && !B(0xbc968c + static_cast<uint32_t>(item))) { // g_UI_ScreenLocked
                bool ask = true;
                if (I(0xbca2b8) == 0x1c) { // g_Tutorial_WaitEvent
                    const std::string here = mem_text(m, 0x96f520 + static_cast<uint32_t>(I(0x982960)) * 0x188, 0x40);
                    if (here == mem_text(m, 0xbca2c0, 0x40)) // g_Tutorial_TargetNameBuffer
                        ask = false;
                    else
                        tutorial_signal_event(game_, 0x1c);
                }
                if (ask)
                    I(0x98fd50) = item;
            }
            screen_open = 0;
            closed_screen_list = true;
        } else {
            if (!screen_open) {
                menu_x = mx - 0x81;
                menu_y = 0x14;
            }
            item = -1;
            int y = menu_y;
            for (int i = 1; i <= count; i++) {
                if (i == 0xb || i == 0xc)
                    continue;
                if (menu_x <= mx && mx <= menu_x + 0x7e && y <= my && my < y + 0x10)
                    item = i;
                y += 0x10;
            }
            screen_open = 1;
            lock = true;
            return end();
        }
    }
    if (!closed_screen_list && hover_id == 7) {
        if (!left || list_open) {
            if (!pressed && !list_open)
                return end();
            if (released) {
                list_open = 0;
                return end();
            }
            list_open = 1;
            lock = true;
            return end();
        }
        if (view == 10)
            return end();
        if (story_msg_any_pending()) {
            bool go;
            const auto cheat_part = [&] {
                if (!B(0x99c68c))
                    return false;
                return !(view == 10 && (I(0x9f3af0) != 0 || !B(0x9e30c4))); // g_MsgAnswer_Count, g_MessageUI_AnimationCompleteFlag
            };
            if (view == 0xb || (view == 3 && planet_occupied_by_player()))
                go = cheat_part();
            else if (view != 0xd)
                go = !(view == 10 && (I(0x9f3af0) != 0 || !B(0x9e30c4)));
            else if (B(0x96f28c) || B(0x96e464)) // g_Multiplayer_MessageQueueCount, g_Planet_IsUnderInvasion
                go = cheat_part();
            else
                go = true;
            if (go) {
                I(0x98fd50) = 10;
                I(0xa03b74) = 1; // g_Mouse_InUpdateLoop
            }
        }
    }
    if (hover_id != 8 || (!research_open && !pressed))
        return end();
    const int active = I(0x9930d0 + static_cast<uint32_t>(player) * 4); // g_EmpireActiveResearchID
    if (released) {
        if (item < 1) {
            if (active > 0) {
                const int bx = menu_x - 0x3f + I(0x6d3170) * 0x66, by = menu_y + I(0x6d3174) * 0x10 + 0x10;
                if (bx <= mx && mx <= bx + 0x37 && by <= my && my <= by + 0x19)
                    ui::sync_multiplayer_state(game_, 0x29, player, {active});
            }
        } else if (active == 0 && m.at<uint8_t>(item_rec(item) + 0x45 + static_cast<uint32_t>(player)) == 3 && labs_enough(item)) {
            if (go_to_tech) // ResearchUI_GoToTech: the research screen's page and wheel
                go_to_tech(item);
            ui::sync_multiplayer_state(game_, 0x2a, player, {item});
            if (view == 4 && I(0x992c68) == item) { // g_Research_SelectedTechIndex
                I(0x6e8a48) = 0xcc;                 // g_ResearchUI_PressedButton
                B(0xa2d655) = 1;                    // g_ResearchUI_PressStart
                I(0xa2d5c4) = 1;                    // g_PlayerActiveResearchID
                research_open = 0;
                return end();
            }
        }
        research_open = 0;
        return end();
    }
    I(0x6d3178) = 0x10; // g_TopBar_ResearchMenuValue_NeverRead
    int rows = 0, run = 0;
    for (int i = 0; i < 192; i++) {
        if (column_of(m, i) != column_of(m, i - 1))
            run = 0;
        if (m.at<uint8_t>(item_rec(i + 1) + 0x45 + static_cast<uint32_t>(player)) == 3)
            run++;
        if (rows < run)
            rows = run;
    }
    I(0x6d3170) = 3;
    menu_x = 0x140;
    menu_y = 0x14;
    if (0x1e0 < rows * 0x10 + 0x16)
        menu_y = 0x1de - rows * 0x10;
    research_open = rows != 0;
    item = -1;
    run = 0;
    for (int i = 1; i < 0xc1; i++) {
        if (column_of(m, i - 1) != column_of(m, i - 2))
            run = 0;
        if (m.at<uint8_t>(item_rec(i) + 0x45 + static_cast<uint32_t>(player)) == 3) {
            const int cx = column_of(m, i - 1) * 0x66;
            const int y = (run % rows) * 0x10 + menu_y;
            if (cx + 0x140 <= mx && mx <= cx + 0x1a0 && y + 0xe <= my && my < y + 0x1e)
                item = i;
            run++;
        }
        I(0x6d3174) = rows; // g_TopBar_ResearchMenuRows
    }
    lock = true;
    end();
}

// TopBar_DrawMenuTexts (0x558de0): the open lists' texts.
// - the screens: each item's key (g_TopBar_ScreenMenuKeys, font 1) and name (the
//   texts 0x12/6/n, font 3), colour 0x21, 6 under the mouse, 1 when locked;
// - research: the three column titles (texts 0x11/3/0x27..), each researchable item's
//   name in its column (colour 3, 6 under the mouse, 0x21 while something is being
//   researched, 1 without the labs); under them, while researching, "<0x12/3/1>:  <name>
//   <percent>%", the stop button (0x12/3/2, lit under the mouse) and "<0x12/3/3>   <money>";
//   else, for the item under the mouse with the labs, "<0x12/3/4>:   <money>".
void TopBar::draw_menu_texts()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const int mx = I(0x6d3168), my = I(0x6d316c), hover = I(0x992940);
    if (m.at<uint8_t>(0xa9d5f0) && 0 < I(0x6ef580)) {
        int y = 0;
        for (int i = 1; i <= I(0x6ef580); i++) {
            if (i == 0xb || i == 0xc)
                continue;
            int col = i == hover ? 6 : 0x21;
            if (m.at<uint8_t>(0xbc968c + static_cast<uint32_t>(i)))
                col = 1;
            const std::string key = mem_text(m, m.at<uint32_t>(0x6ef588 + static_cast<uint32_t>(i - 1) * 4), 16);
            text_.draw(key.c_str(), mx, y + 6 + my, 0xd, 1, 4, col);
            text_.draw(game_.text.get(0x12, 6, i).c_str(), mx + 0x13, y + 3 + my, 0xd, 3, 4, col); // g_TopBar_ScreenMenuNames
            y += 0x10;
        }
    }
    if (!m.at<uint8_t>(0xa9d5d8))
        return;
    for (int c = 0; c < 3; c++) // g_TopBar_ResearchColumnTitles
        text_.draw(game_.text.get(0x11, 3, 0x27 + c).c_str(), c * 0x66 + mx, my + 4, 0x10, 2, 5, 6);
    const int player = I(0x6d2c68);
    int row = 0;
    for (int i = 1; i < 0xc1; i++) {
        if (column_of(m, i - 1) != column_of(m, i - 2))
            row = 0;
        if (m.at<uint8_t>(item_rec(i) + 0x45 + static_cast<uint32_t>(player)) != 3)
            continue;
        int col = i == hover ? 6 : 3;
        if (0 < I(0x9930d0 + static_cast<uint32_t>(player) * 4))
            col = 0x21;
        if (!labs_enough(i))
            col = 1;
        text_.draw(mem_text(m, item_rec(i), 0x30).c_str(), mx + column_of(m, i - 1) * 0x66, row * 0x10 + 0x11 + my, 0x10, 2, 4, col);
        row++;
    }
    const int active = I(0x9930d0 + static_cast<uint32_t>(player) * 4);
    const int rows16 = I(0x6d3174) * 0x10;
    std::string line;
    int y;
    if (active < 1) {
        if (hover < 1 || !labs_enough(hover))
            return;
        char b[64];
        std::snprintf(b, sizeof b, ":   %d", research_money(hover));
        line = game_.text.get(0x12, 3, 4) + b;
        y = my + rows16 + 0x19;
    } else {
        const int base = rows16 + 0x30;
        int col = 3;
        const int bx = mx - 0x3f + I(0x6d3170) * 0x66, by = my - 0x20 + base;
        if (bx <= I(0xa03b7c) && I(0xa03b7c) <= bx + 0x37 && by <= I(0xa03b78) && I(0xa03b78) <= by + 0x19)
            col = 6;
        const uint32_t r = item_rec(active);
        const uint32_t race = static_cast<uint32_t>(m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(player))) * 4;
        const float done100 = static_cast<float>(m.at<int32_t>(r + 0x58 + static_cast<uint32_t>(player) * 4) * 100);
        const float pts = static_cast<float>(m.at<int32_t>(r + 0x38));
        const int pct = ftol(static_cast<double>(done100 / (static_cast<long double>(pts) * m.at<float>(0x6bd09c + race)) + 0.5L));
        const std::string t = game_.text.get(0x12, 3, 1) + ":  " + mem_text(m, r, 0x30) + "  " + number(pct) + "%";
        text_.draw(t.c_str(), mx + 9, my - 0x17 + base, 0x28, 2, 4, 3);
        text_.draw(game_.text.get(0x12, 3, 2).c_str(), mx - 0x22 + I(0x6d3170) * 0x66, my - 0x17 + base, 10, 2, 7, col);
        char b[64];
        std::snprintf(b, sizeof b, "   %d", research_money(active));
        line = game_.text.get(0x12, 3, 3) + b;
        y = my + rows16 + 0x37;
    }
    text_.draw(line.c_str(), mx + 9, y, static_cast<int>(line.size()), 2, 4, 3);
}

// MessageList_DrawLines (0x55aec0): the message list's lines (g_MessageList_Lines, 0x40
// bytes each, from the second), 10 apart from 0x10c, 0x1a, colour 0x21.
void TopBar::draw_message_lines()
{
    Memory& m = game_.mem;
    const int n = m.at<int32_t>(0xa9dc58); // g_MessageList_Count
    for (int i = 1, y = 0x1a; i <= n; i++, y += 10) {
        const std::string s = mem_text(m, 0xa9d608 + static_cast<uint32_t>(i) * 0x40, 0x40);
        text_.draw(s.c_str(), 0x10c, y, 0x36, 2, 5, 0x21);
    }
}

// UI_DrawOverlayPanels (0x55a0f0). Not in the demo's view 13, during a transition, or
// while the starmap is drawn for a capture. The tooltip's box (layer 3); then, below
// view 14 (on 13 only without network messages), the open lists' boxes (layer 2): the
// screens (0x88 wide, 16 a row); research (the columns, with room below for the lines:
// the stop button's box while researching); the three boxes behind the bar's texts;
// the tutorial's text box (not ported); the message list's box.
void TopBar::draw_overlay_panels(UIPrims& prims)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    int32_t& layer = I(0x6d1718); // g_UIPrim_Layer
    const int view = I(0x99c008);
    if (view == 0xd && m.at<uint8_t>(0x99c68e)) // g_DemoMode
        return;
    if (m.at<uint8_t>(0x99c580) || m.at<uint8_t>(0xad2bb0)) // g_UI_TransitionActive, g_Starmap_DrawingForCapture
        return;
    // NetDialog_DrawPanels: network
    const int tip = I(0x990c10); // g_Tooltip_ElementID
    if (0 < tip) {
        std::string t;
        if (view == 2 && 0 < I(0xb82204) && m.at<uint8_t>(0xb47540)) // g_Starmap_MenuHoverCommand, g_Starmap_MenuOpen
            t = game_.text.get(0x11, 6, I(0xb82204));               // g_Starmap_CommandTooltips
        else
            t = mem_text(m, 0xa03b98 + 0x10 + static_cast<uint32_t>(tip) * 0x80, 0x80); // g_UIElementsByID_Tooltip
        if (!t.empty()) {
            layer = 3;
            prims.panel(I(0xa03b90) + 0xf, I(0xa03b8c) - 1, static_cast<int>(t.size()) * 6 + 10, 0xd, 0, 10, 0x1e, 0x1e, 0, 0xd, 0x1f,
                        0xf, false);
            layer = 1;
        }
    }
    if (view == 0xd) {
        if (m.at<uint8_t>(0x96f28c))
            return;
    } else if (0xd < view)
        return;
    const int mx = I(0x6d3168), my = I(0x6d316c);
    if (m.at<uint8_t>(0xa9d5f0)) {
        int n = 0;
        for (int i = 1; i <= I(0x6ef580); i++)
            if (i != 0xb && i != 0xc)
                n++;
        layer = 2;
        prims.panel(mx - 6, my - 2, 0x88, n * 0x10 + 4, 0, 10, 0, 0x3c, 0, 5, 0, 0x1e, false);
        layer = 1;
    }
    if (m.at<uint8_t>(0xa9d5d8)) {
        const int player = I(0x6d2c68), hover = I(0x992940);
        const bool lit = 0 < hover && labs_enough(hover);
        const int cols = I(0x6d3170);
        const int rows16 = I(0x6d3174) * 0x10;
        const bool active = 0 < I(0x9930d0 + static_cast<uint32_t>(player) * 4);
        int h = rows16 + 0x12;
        if (!active) {
            if (lit)
                h = rows16 + 0x30;
        } else
            h = rows16 + 0x4e;
        layer = 2;
        prims.panel(mx - 6, my - 2, cols * 0x66 + 3, h, 0, 10, 0, 0x3c, 0, 5, 0, 0x1e, false);
        layer = 1;
        bool line = true;
        int w = 0;
        if (!active) {
            if (lit) {
                layer = 2;
                w = cols * 0x66 - 7;
            } else
                line = false;
        } else {
            layer = 2;
            prims.panel(mx - 1, my - 0x3e + h, cols * 0x66 - 0x43, 0x19, 0, 10, 0, 0x3c, 0, 5, 0, 0x1e, false);
            prims.panel(mx - 0x3f + cols * 0x66, my - 0x3e + h, 0x37, 0x19, 0, 10, 0, 0x3c, 0, 5, 0, 0x1e, false);
            w = cols * 0x66 - 0x43;
        }
        if (line) {
            prims.panel(mx - 1, my - 0x20 + h, w, 0x19, 0, 10, 0, 0x3c, 0, 5, 0, 0x1e, false);
            layer = 1;
        }
    }
    prims.add(0x50, 4, 0x4e, 0xc, 0, 0x1e, 0x3c, 100, false);
    prims.add(0xa9, 4, 0x5c, 0xc, 0, 0x1e, 0x3c, 100, false);
    prims.add(0x110, 4, 0x143, 0xc, 0, 0x1e, 0x3c, 100, false);
    layer = 3;
    // TutorialUI_DrawTextBox: the tutorial's text box (not on the options screen)
    if (I(0x99c008) != 0xd && !m.at<uint8_t>(0xbc8048) && m.at<uint8_t>(0x71a3e1) && // g_Tutorial_SmallTextWindowOff, _ActiveFlag
        (m.at<uint8_t>(0xbc806c) || m.at<uint8_t>(0xbc8198))) {
        const int x = static_cast<int>(m.at<float>(0xbc8054) - 5.0f), y = static_cast<int>(m.at<float>(0xbc8050) - 5.0f);
        int w = I(0x6d2c84) * 0x28 + 10;
        if (w + x > 0x27f)
            w = 0x27f - x;
        prims.panel(x, y, w, I(0x6d2c98) * 8 + 0x22, 0, 0x36, 0x5a, 0x1e, 0, 0x5a, 0x82, 0, false);
    }
    if (m.at<uint8_t>(0xa9d5d9)) {
        layer = 2;
        prims.panel(0x10c, 0x16, 0x146, I(0xa9dc58) * 10 + 5, 0, 10, 0, 0x3c, 0, 5, 0, 0x1e, false);
    }
    layer = 1;
}

} // namespace ig2::ui
