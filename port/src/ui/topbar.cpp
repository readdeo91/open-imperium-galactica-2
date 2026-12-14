#include "ui/topbar.h"

#include "core/game.h"
#include "core/grwar.h"
#include "core/memory.h"
#include "core/trade.h"
#include "ui/elements.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace ig2::ui {

namespace {
int ftol(double v) { return static_cast<int>(v); } // __ftol: truncation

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
    // ((frame - 1) % frames a row): a record of 0 frames a row would fault, as there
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
    if (m.at<uint8_t>(0xa9d5d9)) {
        // MessageList_DrawLines (0x55aec0): not yet (the list never opens yet)
    }
    draw_status_bar();
    draw();
    // TopBar_DrawMenuTexts (0x558de0) draws only the open drop-down lists: none open yet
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
    // the text field being edited in the bar (g_TextEdit_Active, field 1) and its
    // cursor: no text editing yet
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

} // namespace ig2::ui
