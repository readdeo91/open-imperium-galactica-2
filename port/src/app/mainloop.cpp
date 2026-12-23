#include "app/mainloop.h"

#include "ui/draw2d.h"

#include "core/console.h"
#include "core/tutorial.h"
#include "core/commands.h"
#include "core/endgame.h"
#include "ui/main_menu.h"
#include "ui/messages.h"
#include "core/game.h"
#include "core/memory.h"
#include "core/grwar.h"
#include "core/save.h"
#include "core/session.h"
#include "core/tick.h"
#include "core/designs.h"
#include "ui/device.h"
#include "ui/elements.h"
#include "ui/uibox.h"
#include "ui/options.h"
#include "ui/outbox.h"
#include "ui/text.h"
#include "ui/textedit.h"
#include "ui/topbar.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <exception>

namespace ig2::app {

namespace {

// the original's globals the loop works on
constexpr uint32_t kView = 0x99c008;          // g_CurrentViewMode
constexpr uint32_t kRequested = 0x98fd50;     // g_RequestedViewMode
constexpr uint32_t kSetUp = 0x96e328;         // g_SetUpViewMode
constexpr uint32_t kPending = 0x990a61;       // g_ViewSwitchPending
constexpr uint32_t kAnim = 0x96e40c;          // g_UI_AnimInProgress
constexpr uint32_t kHoverId = 0x993e68;       // g_UI_HoverElementID
constexpr uint32_t kHover = 0x990394;         // g_UI_HoverElement
constexpr uint32_t kPrevHover = 0x6d2c6c;     // g_UI_PrevHoverElementID
constexpr uint32_t kTooltip = 0x990c10;       // g_Tooltip_ElementID
constexpr uint32_t kHoverLocked = 0xa03b6c;   // g_UI_HoverLocked
constexpr uint32_t kPendingClick = 0x9a30b8;  // g_UI_PendingClickID
constexpr uint32_t kTargetPlanet = 0x96df64;  // g_Starmap_TargetPlanetID
constexpr uint32_t kCurrentPlanet = 0x982960; // g_CurrentPlanetID
constexpr uint32_t kTickCount = 0x99c550;     // g_CurrentTickCount
constexpr uint32_t kLastRender = 0x99c554;    // g_UI_LastRenderTick (the 50 ms game tick)
constexpr uint32_t kCurRender = 0x99c558;     // g_UI_CurrentRenderTick (the 10 ms UI tick)
constexpr uint32_t kTextEditActive = 0x96e31c;
constexpr uint32_t kTutorialEvent = 0xbc806c; // g_TutorialEventActive
constexpr uint32_t kOptionsReturn = 0x990b04; // g_OptionsUI_ReturnView
constexpr uint32_t kReadyView = 0xb82268;     // g_Starmap_ReadyView
constexpr uint32_t kQueuedView = 0xb82264;    // g_Starmap_QueuedView
// the mouse (the window procedure's raw state, its snapshot, and the frame's state)
constexpr uint32_t kMouseX = 0x6e175c, kMouseY = 0x6e1760;
constexpr uint32_t kLastMouseX = 0xa03b7c, kLastMouseY = 0xa03b78;
constexpr uint32_t kRawAny = 0xa03b68, kRawLeft = 0xa03b6d, kRawRight = 0xa03b75;
constexpr uint32_t kEventCount = 0xa03b80;
constexpr uint32_t kSnapAny = 0xa03b38, kSnapLeft = 0xa03b6b, kSnapRight = 0xa0891d, kSnapX = 0xa03b4c, kSnapY = 0xa03b48;
constexpr uint32_t kAnyDown = 0xa03b40, kLeftDown = 0xa03b6a, kRightDown = 0xa03b5d;
constexpr uint32_t kChanged = 0xa03b89;
constexpr uint32_t kInUpdate = 0xa03b74, kLastInUpdate = 0xa03b5c; // g_Mouse_InUpdateLoop, g_Mouse_LastInUpdateLoop
// the key queue (20 entries)
constexpr uint32_t kQueueWrite = 0x9a30a4, kQueueRead = 0x9a30a0, kQueueCodes = 0x9a2eb4, kQueueTypes = 0x9a2f0c;
constexpr uint32_t kKeyType = 0x9a2f20, kKeyCode = 0x9a2f08; // g_Input_KeyEventType, g_Input_KeyCode

// GetTickCount: the milliseconds since the machine started. The port counts from the
// program's start plus an hour, so the clock is never near 0 (the version text shows
// while the clock is within a second of g_Version_ShowTime, 0 at the start).
int32_t tick_count()
{
    return static_cast<int32_t>(SDL_GetTicks() + 3600000);
}

uint32_t element_type(uint32_t id)
{
    return 0xa03b98 + 0x74 + id * 0x80; // g_UIElementsByID_Type
}

// SDL's keys as the Windows virtual-key codes the original's handlers take
int virtual_key(SDL_Keycode k)
{
    if (k >= SDLK_A && k <= SDLK_Z)
        return 0x41 + static_cast<int>(k - SDLK_A);
    if (k >= SDLK_0 && k <= SDLK_9)
        return 0x30 + static_cast<int>(k - SDLK_0);
    if (k >= SDLK_F1 && k <= SDLK_F12)
        return 0x70 + static_cast<int>(k - SDLK_F1);
    if (k >= SDLK_KP_1 && k <= SDLK_KP_9)
        return 0x61 + static_cast<int>(k - SDLK_KP_1);
    switch (k) {
    case SDLK_BACKSPACE: return 0x08;
    case SDLK_TAB: return 0x09;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: return 0x0d;
    case SDLK_LSHIFT:
    case SDLK_RSHIFT: return 0x10;
    case SDLK_LCTRL:
    case SDLK_RCTRL: return 0x11;
    case SDLK_LALT:
    case SDLK_RALT: return 0x12;
    case SDLK_PAUSE: return 0x13;
    case SDLK_ESCAPE: return 0x1b;
    case SDLK_SPACE: return 0x20;
    case SDLK_PAGEUP: return 0x21;
    case SDLK_PAGEDOWN: return 0x22;
    case SDLK_END: return 0x23;
    case SDLK_HOME: return 0x24;
    case SDLK_LEFT: return 0x25;
    case SDLK_UP: return 0x26;
    case SDLK_RIGHT: return 0x27;
    case SDLK_DOWN: return 0x28;
    case SDLK_INSERT: return 0x2d;
    case SDLK_DELETE: return 0x2e;
    case SDLK_KP_0: return 0x60;
    case SDLK_KP_MULTIPLY: return 0x6a;
    case SDLK_KP_PLUS: return 0x6b;
    case SDLK_KP_MINUS: return 0x6d;
    case SDLK_KP_PERIOD: return 0x6e;
    case SDLK_KP_DIVIDE: return 0x6f;
    case SDLK_SEMICOLON: return 0xba;
    case SDLK_EQUALS: return 0xbb;
    case SDLK_COMMA: return 0xbc;
    case SDLK_MINUS: return 0xbd;
    case SDLK_PERIOD: return 0xbe;
    case SDLK_SLASH: return 0xbf;
    case SDLK_GRAVE: return 0xc0;
    default: return 0;
    }
}

// a UTF-8 character as the cp1250 byte a WM_CHAR would carry (0: none)
int cp1250(const char*& s)
{
    const auto c = static_cast<unsigned char>(*s);
    if (c < 0x80) {
        s++;
        return c;
    }
    uint32_t u = 0;
    int n = 0;
    if ((c & 0xe0) == 0xc0)
        u = c & 0x1f, n = 1;
    else if ((c & 0xf0) == 0xe0)
        u = c & 0x0f, n = 2;
    else if ((c & 0xf8) == 0xf0)
        u = c & 0x07, n = 3;
    s++;
    for (int i = 0; i < n && (static_cast<unsigned char>(*s) & 0xc0) == 0x80; i++)
        u = (u << 6) | (static_cast<unsigned char>(*s++) & 0x3f);
    static const struct {
        uint32_t u;
        int b;
    } table[] = {{0xc1, 0xc1}, {0xc9, 0xc9}, {0xcd, 0xcd}, {0xd3, 0xd3}, {0xd6, 0xd6}, {0x150, 0xd5}, {0xda, 0xda},
                 {0xdc, 0xdc}, {0x170, 0xdb}, {0xe1, 0xe1}, {0xe9, 0xe9}, {0xed, 0xed}, {0xf3, 0xf3}, {0xf6, 0xf6},
                 {0x151, 0xf5}, {0xfa, 0xfa}, {0xfc, 0xfc}, {0x171, 0xfb}, {0xe4, 0xe4}, {0xc4, 0xc4}, {0xdf, 0xdf}};
    for (const auto& t : table)
        if (t.u == u)
            return t.b;
    return 0;
}

} // namespace

MainLoop::MainLoop(Game& game, SDL_Window* window, ui::Device& dev, ui::TopBar& top_bar, ui::Text& text)
    : game_(game), window_(window), dev_(dev), top_bar_(top_bar), text_(text)
{
}

void MainLoop::report_stop()
{
    if (game_.save_dir.empty())
        return;
    try {
        std::filesystem::create_directories(game_.save_dir);
        if (std::FILE* f = std::fopen((game_.save_dir / "stopped.txt").string().c_str(), "w")) {
            std::fprintf(f, "the simulation stopped: %s\n", stopped_.c_str());
            std::fclose(f);
        }
        save_game(game_, game_.save_dir / "stopped.ig2save", "stopped");
        std::fprintf(stderr, "the state is in %s\n", (game_.save_dir / "stopped.ig2save").string().c_str());
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ig2: saving the stopped state: %s\n", e.what());
    }
}

void MainLoop::set_shot(const char* spec)
{
    if (!spec)
        return;
    const std::string s = spec;
    const auto colon = s.rfind(':');
    shot_file_ = s.substr(0, colon);
    shot_frame_ = colon == std::string::npos ? 60 : std::atoi(s.c_str() + colon + 1);
}

void MainLoop::set_input(const char* spec)
{
    if (!spec)
        return;
    std::string all = spec;
    std::size_t pos = 0;
    while (pos < all.size()) {
        std::size_t end = all.find(',', pos);
        if (end == std::string::npos)
            end = all.size();
        const std::string item = all.substr(pos, end - pos);
        pos = end + 1;
        std::vector<std::string> f;
        for (std::size_t p = 0;;) {
            const std::size_t c = item.find(':', p);
            f.push_back(item.substr(p, c == std::string::npos ? std::string::npos : c - p));
            if (c == std::string::npos)
                break;
            p = c + 1;
        }
        if (f.size() < 3)
            continue;
        Scripted sc{std::atoi(f[0].c_str()), f[1], f[2], 0, 0};
        if (f.size() >= 4) {
            sc.x = std::atoi(f[2].c_str());
            sc.y = std::atoi(f[3].c_str());
        }
        script_.push_back(sc);
        if (sc.what == "key") // let go a frame later
            script_.push_back({sc.frame + 1, "keyup", sc.a, 0, 0});
    }
}

ui::Screen* MainLoop::screen(int view)
{
    return view > 0 && view < 17 ? screens_[view] : nullptr;
}

// ---- the window procedure (0x4becf0) ----

void MainLoop::clip_mouse()
{
    // InitializeApplication's ClipCursor(&g_Mouse_ClipRect): the cursor stays in
    // (0, 0)..(637, 475) of the screen, so the edge scrolling of the starmap and the
    // colony works. In a window: that part of the letterboxed screen, while the window
    // has the mouse (SDL lets it go when the window loses the focus).
    int ww = 0, wh = 0, pw = 0, ph = 0;
    SDL_GetWindowSize(window_, &ww, &wh);
    SDL_GetWindowSizeInPixels(window_, &pw, &ph);
    if (ww <= 0 || wh <= 0 || pw <= 0 || ph <= 0 || dev_.width() <= 0 || dev_.height() <= 0)
        return;
    const float sx = static_cast<float>(ww) / static_cast<float>(pw), sy = static_cast<float>(wh) / static_cast<float>(ph);
    const float x0 = static_cast<float>((pw - dev_.width()) / 2) * sx, y0 = static_cast<float>((ph - dev_.height()) / 2) * sy;
    const float w = static_cast<float>(dev_.width()) * sx, h = static_cast<float>(dev_.height()) * sy;
    const SDL_Rect r{static_cast<int>(std::ceil(x0)), static_cast<int>(std::ceil(y0)),
                     std::max(1, static_cast<int>(w * 638.0f / 640.0f)), std::max(1, static_cast<int>(h * 476.0f / 480.0f))};
    if (r.x == clip_.x && r.y == clip_.y && r.w == clip_.w && r.h == clip_.h)
        return;
    clip_ = r;
    if (!SDL_SetWindowMouseRect(window_, &r))
        std::fprintf(stderr, "ig2: the cursor is not kept in the window: %s\n", SDL_GetError());
}

bool MainLoop::pump_messages()
{
    clip_mouse();
    for (const Scripted& sc : script_) {
        if (sc.frame != frames_)
            continue;
        if (sc.what == "key" || sc.what == "keyup") {
            const int vk = virtual_key(SDL_GetKeyFromName(sc.a.c_str()));
            key_message(sc.what == "key" ? 0x100 : 0x101, vk);
            if (sc.what == "key" && (vk == 0x08 || vk == 0x09 || vk == 0x0d || vk == 0x1b))
                char_message(vk);
        } else if (sc.what == "char")
            char_message(static_cast<unsigned char>(sc.a[0]));
        else if (sc.what == "win") {
            // debugging: Game_Win(1), as if scenario sc.a ("-": none) had started at tick 1
            Memory& m = game_.mem;
            if (sc.a != "-") {
                char* file = reinterpret_cast<char*>(m.ptr(0x996594, 0x1e)); // g_Scenario_FileName
                std::snprintf(file, 0x1e, "%s", sc.a.c_str());
                m.at<int32_t>(0x996608) = 1; // g_Scenario_StartTicks
            }
            game_win(game_, true);
        } else if (sc.what == "msgmap") {
            // debugging: the messages screen's map of number sc.a (decimal)
            if (auto* ms = dynamic_cast<ui::Messages*>(screen(10)))
                ms->debug_show_map(std::atoi(sc.a.c_str()));
        }
        else if (sc.what == "tutorial") {
            // debugging: the tutorial menu's part sc.a (1..5) started
            if (auto* mm = dynamic_cast<ui::MainMenu*>(screen(0xf)))
                mm->debug_start_tutorial(std::atoi(sc.a.c_str()));
        } else if (sc.what == "move")
            mouse_message(0x200, sc.x, sc.y);
        else if (sc.what == "down" || sc.what == "up" || sc.what == "rdown" || sc.what == "rup") {
            mouse_message(0x200, sc.x, sc.y);
            mouse_message(sc.what == "down" ? 0x201 : sc.what == "up" ? 0x202 : sc.what == "rdown" ? 0x204 : 0x205, sc.x, sc.y);
        }
    }
    // the scripted messages are played once a frame: mark this frame's as played
    if (!script_.empty())
        script_.erase(std::remove_if(script_.begin(), script_.end(), [&](const Scripted& sc) { return sc.frame == frames_ && sc.what != "shot"; }),
                      script_.end());
    SDL_Event e;
    while (SDL_PollEvent(&e))
        window_proc(e);
    return !exit_;
}

void MainLoop::window_proc(const SDL_Event& e)
{
    Memory& m = game_.mem;
    switch (e.type) {
    case SDL_EVENT_QUIT:
        // WM_DESTROY: Options_SaveToRegistry, the cursor freed; PostQuitMessage ends the
        // loop (g_GameExitRequested)
        ui::options_save_to_registry(game_);
        exit_ = true;
        break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
        // WM_ACTIVATE (active): the modifier keys and the raw buttons let go. The port
        // draws while not active too (the original stops drawing: g_Window_IsActive).
        m.at<uint8_t>(0x9961f4) = 1;
        m.at<uint8_t>(0x98fff4) = 0;
        m.at<uint8_t>(0x992c70) = 0;
        m.at<uint8_t>(0x982d2d) = 0;
        m.at<uint8_t>(kRawAny) = 0;
        m.at<uint8_t>(kRawLeft) = 0;
        m.at<uint8_t>(kRawRight) = 0;
        break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        // port-side: the original runs full screen, so its cursor never leaves it. In
        // a window the cursor counts as at the centre while outside (else the edge
        // scrolling would move the map).
        mouse_message(0x200, 320, 240);
        break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
        const int vk = virtual_key(e.key.key);
        if (vk == 0)
            break;
        const bool down = e.type == SDL_EVENT_KEY_DOWN;
        key_message(down ? 0x100 : 0x101, vk);
        // the WM_CHAR Windows sends for these keys (SDL's text input has none)
        if (down && (vk == 0x08 || vk == 0x09 || vk == 0x0d || vk == 0x1b))
            char_message(vk);
        break;
    }
    case SDL_EVENT_TEXT_INPUT:
        for (const char* s = e.text.text; s && *s;)
            if (const int ch = cp1250(s))
                char_message(ch);
        break;
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        float fx = 0, fy = 0;
        if (e.type == SDL_EVENT_MOUSE_MOTION)
            fx = e.motion.x, fy = e.motion.y;
        else
            fx = e.button.x, fy = e.button.y;
        // window points to the 640x480 units of the letterboxed screen
        int ww = 0, wh = 0, pw = 0, ph = 0;
        SDL_GetWindowSize(window_, &ww, &wh);
        SDL_GetWindowSizeInPixels(window_, &pw, &ph);
        const float px = fx * static_cast<float>(pw) / static_cast<float>(std::max(ww, 1));
        const float py = fy * static_cast<float>(ph) / static_cast<float>(std::max(wh, 1));
        const float x0 = static_cast<float>((pw - dev_.width()) / 2), y0 = static_cast<float>((ph - dev_.height()) / 2);
        const int ux = std::clamp(static_cast<int>((px - x0) * 640.0f / static_cast<float>(dev_.width())), 0, 639);
        const int uy = std::clamp(static_cast<int>((py - y0) * 480.0f / static_cast<float>(dev_.height())), 0, 479);
        // every button message carries the position too (WM_MOUSEMOVE comes first)
        mouse_message(0x200, ux, uy);
        if (e.type != SDL_EVENT_MOUSE_MOTION) {
            const bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            if (e.button.button == SDL_BUTTON_LEFT)
                mouse_message(down ? 0x201 : 0x202, ux, uy);
            else if (e.button.button == SDL_BUTTON_RIGHT)
                mouse_message(down ? 0x204 : 0x205, ux, uy);
        }
        break;
    }
    default: break;
    }
}

void MainLoop::mouse_message(int msg, int x, int y)
{
    Memory& m = game_.mem;
    // every mouse message is taken only without a tutorial playing, or on options
    if (m.at<uint8_t>(kTutorialEvent) && m.at<int32_t>(kView) != 0xd)
        return;
    const auto snapshot = [&] {
        if (m.at<int32_t>(kEventCount) > 0) {
            m.at<uint8_t>(kSnapAny) = m.at<uint8_t>(kRawAny);
            m.at<uint8_t>(kSnapLeft) = m.at<uint8_t>(kRawLeft);
            m.at<uint8_t>(kSnapRight) = m.at<uint8_t>(kRawRight);
            m.at<int32_t>(kSnapX) = m.at<int32_t>(kMouseX);
            m.at<int32_t>(kSnapY) = m.at<int32_t>(kMouseY);
        }
    };
    switch (msg) {
    case 0x200: // WM_MOUSEMOVE (g_Mouse_OffsetMode_NeverSet is never set)
        m.at<int32_t>(kMouseX) = x;
        m.at<int32_t>(kMouseY) = y;
        break;
    case 0x201: // WM_LBUTTONDOWN
        snapshot();
        m.at<int32_t>(kEventCount)++;
        m.at<uint8_t>(kRawLeft) = 1;
        m.at<uint8_t>(kRawAny) = 1;
        m.at<uint8_t>(kInUpdate) = 0;
        m.at<int32_t>(0xa03b44) = m.at<int32_t>(kLastMouseX); // g_Mouse_LeftPressX
        m.at<int32_t>(0xa03b3c) = m.at<int32_t>(kLastMouseY); // g_Mouse_LeftPressY
        break;
    case 0x202: // WM_LBUTTONUP
        snapshot();
        m.at<uint8_t>(kRawLeft) = 0;
        m.at<int32_t>(kEventCount)++;
        m.at<uint8_t>(kRawAny) = m.at<uint8_t>(kRawRight) != 0;
        break;
    case 0x204: // WM_RBUTTONDOWN
        snapshot();
        m.at<int32_t>(kEventCount)++;
        m.at<uint8_t>(kRawRight) = 1;
        m.at<uint8_t>(kRawAny) = 1;
        m.at<uint8_t>(kInUpdate) = 0;
        m.at<int32_t>(0xa03b60) = m.at<int32_t>(kLastMouseX); // g_Mouse_RightPressX
        m.at<int32_t>(0xa03b64) = m.at<int32_t>(kLastMouseY); // g_Mouse_RightPressY
        break;
    case 0x205: // WM_RBUTTONUP (the snapshot copies right before left here)
        snapshot();
        m.at<uint8_t>(kRawRight) = 0;
        m.at<int32_t>(kEventCount)++;
        m.at<uint8_t>(kRawAny) = m.at<uint8_t>(kRawLeft) != 0;
        break;
    default: break;
    }
}

void MainLoop::options_toggle(bool when_free)
{
    // the options screen opened, or (on it) closed back to g_OptionsUI_ReturnView; from
    // the space battle the way back is the starmap, which queues the battle
    Memory& m = game_.mem;
    if (m.at<uint8_t>(0xbc9699)) // g_UI_ScreenLocked_Options
        return;
    if (m.at<int32_t>(kOptionsReturn) == 0)
        m.at<int32_t>(kOptionsReturn) = 2;
    const int view = m.at<int32_t>(kView), back = m.at<int32_t>(kOptionsReturn);
    if (view >= 0xe || !(view != 0xd || back < 0xc || back == 0xf))
        return;
    if (when_free && (m.at<uint8_t>(kPending) || m.at<uint8_t>(kAnim) || m.at<int32_t>(kRequested) >= 1))
        return;
    if (view == 0xd) {
        m.at<int32_t>(kRequested) = back;
        if (back == 0xb) {
            m.at<int32_t>(kRequested) = 2;
            m.at<int32_t>(kReadyView) = 0;
            m.at<int32_t>(kQueuedView) = 0xb;
        }
    } else
        m.at<int32_t>(kRequested) = 0xd;
}

void MainLoop::escape_key()
{
    Memory& m = game_.mem;
    // a video playing is stopped (no videos yet)
    if (m.at<uint8_t>(kTextEditActive) || m.at<uint8_t>(kPending) || m.at<uint8_t>(kAnim) || m.at<int32_t>(kRequested) > 0)
        return;
    const int view = m.at<int32_t>(kView);
    if (view == 10) {
        if (m.at<int32_t>(0x9f3af0) == 0 && m.at<uint8_t>(0x9e30c4)) { // g_MsgAnswer_Count, g_MessageUI_AnimationCompleteFlag
            m.at<int32_t>(kPendingClick) = 0x25;
            ui::refresh_current_planet_ui(game_);
        }
        return;
    }
    if (view == 1) {
        m.at<int32_t>(kPendingClick) = 0x24;
        ui::refresh_current_planet_ui(game_);
        return;
    }
    if (view == 2) {
        // a panel open: its close button
        if (m.at<uint8_t>(0x9965bc) || m.at<uint8_t>(0x96f4f0) || m.at<uint8_t>(0xb821e8) || m.at<uint8_t>(0xad6b00) ||
            m.at<uint8_t>(0xb800a1)) { // build panel, transfer, fleet panel, close-up, tank info
            m.at<int32_t>(kPendingClick) = 0x27;
            ui::refresh_current_planet_ui(game_);
            return;
        }
        options_toggle(false);
    } else if (view == 3) {
        if (m.at<uint8_t>(0x808ef2)) { // g_ColonyUI_InfoPanelOpen
            m.at<int32_t>(kPendingClick) = 0x3d;
            ui::refresh_current_planet_ui(game_);
            return;
        }
        options_toggle(false);
    } else if (view == 0xf) {
        if (menu_go_back)
            menu_go_back(); // MainMenu_GoBack
    } else if (view == 0xe)
        m.at<int32_t>(kRequested) = 0xf;
    else if (view != 0x10) {
        // the design screen's edit is cancelled (DesignUI_CancelEdit: not ported)
        if (view != 5 || m.at<int32_t>(0x833a38) == 0)
            options_toggle(false);
    }
    if (m.at<int32_t>(kPendingClick) > 0)
        ui::refresh_current_planet_ui(game_);
}

void MainLoop::key_message(int msg, int vk)
{
    Memory& m = game_.mem;
    const auto queue = [&](int type) {
        // NetDialog_IsClosed: no network dialog in the port
        int32_t& w = m.at<int32_t>(kQueueWrite);
        const int next = (w + 1) % 0x14;
        if (m.at<int32_t>(kQueueRead) != next) {
            m.at<int32_t>(kQueueCodes + static_cast<uint32_t>(w) * 4) = vk;
            m.at<uint8_t>(kQueueTypes + static_cast<uint32_t>(w)) = static_cast<uint8_t>(type);
            w = next;
        }
    };
    const bool free_input = !m.at<uint8_t>(kTutorialEvent) || m.at<int32_t>(kView) == 0xd;
    if (msg == 0x100) { // WM_KEYDOWN (and WM_SYSKEYDOWN)
        queue(1);
        if (!m.at<uint8_t>(kTextEditActive)) {
            const bool tutorial = m.at<uint8_t>(kTutorialEvent) || m.at<uint8_t>(0xbc8198); // g_TutorialWaitClickFlag
            if (vk == 0x6a) { // numpad *: the tutorial ends in debug mode (no tutorial in the port)
                return;
            }
            if (vk == 0x54) { // T: the tutorial's pause
                if (tutorial)
                    m.at<uint8_t>(0x71a3e1) = m.at<uint8_t>(0x71a3e1) == 0; // g_Tutorial_ActiveFlag
                return;
            }
            if (vk == 0x52)
                return;
            if (vk == 0x4f) { // O: options, during a tutorial
                if (tutorial)
                    options_toggle(true);
                return;
            }
        }
        if (vk == 0x1b) {
            escape_key();
            return;
        }
        if (vk == 0x10 && free_input)
            m.at<uint8_t>(0x98fff4) = 1; // g_Key_ShiftDown
        else if (vk == 0x11 && free_input)
            m.at<uint8_t>(0x992c70) = 1; // g_Key_CtrlDown
        else if (vk == 0x12 && free_input)
            m.at<uint8_t>(0x982d2d) = 1; // g_Key_AltDown
        return;
    }
    if (msg == 0x101) { // WM_KEYUP
        if (vk == 0x10 && free_input)
            m.at<uint8_t>(0x98fff4) = 0;
        else if (vk == 0x11 && free_input)
            m.at<uint8_t>(0x992c70) = 0;
        else if (vk == 0x12 && free_input)
            m.at<uint8_t>(0x982d2d) = 0;
        queue(2);
    }
}

void MainLoop::char_message(int ch)
{
    // WM_CHAR: queued as type 0
    Memory& m = game_.mem;
    int32_t& w = m.at<int32_t>(kQueueWrite);
    const int next = (w + 1) % 0x14;
    if (m.at<int32_t>(kQueueRead) != next) {
        m.at<int32_t>(kQueueCodes + static_cast<uint32_t>(w) * 4) = ch;
        m.at<uint8_t>(kQueueTypes + static_cast<uint32_t>(w)) = 0;
        w = next;
    }
}

// ---- Mouse_UpdateState (0x4dfc50) ----

void MainLoop::mouse_update_state()
{
    Memory& m = game_.mem;
    const uint8_t right_was = m.at<uint8_t>(kRightDown);
    if (std::abs(m.at<int32_t>(kLastMouseX) - m.at<int32_t>(kMouseX)) > 1 ||
        std::abs(m.at<int32_t>(kLastMouseY) - m.at<int32_t>(kMouseY)) > 1)
        m.at<int32_t>(0x99661c) = m.at<int32_t>(kTickCount); // g_LastInputActivityTick
    uint8_t any = 0, left = 0;
    const bool recording = m.at<uint8_t>(0xbca324) && m.at<int32_t>(kView) != 0xd; // g_TutorialRec_Recording
    if (m.at<int32_t>(kEventCount) < 2 || (m.at<uint8_t>(kTutorialEvent) && m.at<int32_t>(kView) != 0xd) || recording) {
        m.at<uint8_t>(kRightDown) = m.at<uint8_t>(kRawRight);
        m.at<int32_t>(kLastMouseX) = m.at<int32_t>(kMouseX);
        m.at<int32_t>(kLastMouseY) = m.at<int32_t>(kMouseY);
        any = m.at<uint8_t>(kRawAny);
        left = m.at<uint8_t>(kRawLeft);
    } else {
        // two button messages in one frame: the state between them is taken, so a quick
        // click is not lost
        m.at<uint8_t>(kRightDown) = m.at<uint8_t>(kSnapRight);
        m.at<int32_t>(kLastMouseX) = m.at<int32_t>(kSnapX);
        m.at<int32_t>(kLastMouseY) = m.at<int32_t>(kSnapY);
        any = m.at<uint8_t>(kSnapAny);
        left = m.at<uint8_t>(kSnapLeft);
    }
    m.at<int32_t>(kEventCount) = 0;
    const uint8_t any_was = m.at<uint8_t>(kAnyDown), left_was = m.at<uint8_t>(kLeftDown);
    const uint8_t right = m.at<uint8_t>(kRightDown);
    m.at<uint8_t>(kChanged) = any_was != any;
    m.at<uint8_t>(0xa03b50) = any_was && !any;    // g_Mouse_AnyButtonReleased
    m.at<uint8_t>(0xa08924) = left_was && !left;  // g_Mouse_LeftButtonReleased
    m.at<uint8_t>(0xa03b69) = right_was && !right; // g_Mouse_RightButtonReleased
    m.at<uint8_t>(0xa03b3b) = !any_was && any;    // g_Mouse_AnyButtonPressed
    m.at<uint8_t>(0xa03b3a) = !left_was && left;  // g_Mouse_LeftButtonPressed
    m.at<uint8_t>(0xa03b88) = !right_was && right; // g_Mouse_RightButtonPressed
    m.at<uint8_t>(kAnyDown) = any;
    m.at<uint8_t>(kLeftDown) = left;
    if (!any)
        m.at<uint8_t>(0xa0891c) = 1; // g_Mouse_ButtonsUpLatch (g_Mouse_OffsetMode_NeverSet stays 0)
}

// ---- the key queue and Input_HandleKeys (0x4bdc40) ----

// TutorialUI_DrawText (0x655400): the tutorial's text box's characters (the
// highlighted ones pulse), its cursor, and the debug counter and command log
void MainLoop::tutorial_draw_text()
{
    Memory& m = game_.mem;
    if (m.at<int32_t>(kView) == 0xd)
        return;
    const bool playing = m.at<uint8_t>(kTutorialEvent) || m.at<uint8_t>(0xbc8198); // g_TutorialWaitClickFlag
    const int counter = m.at<int32_t>(0x98fff0) - m.at<int32_t>(0xbc8194); // g_GameTotalTick - g_Tutorial_StartTick
    if (!playing || m.at<uint8_t>(0xad2bb0) || m.at<uint8_t>(0x99c580)) { // capture, UI transition
        if (m.at<uint8_t>(0xbca324)) { // g_TutorialRec_Recording
            text_.draw("Tutorial Counter:", 0x118, 4, 0x12, 3, 4, 2);
            text_.draw(std::to_string(counter).c_str(), 0x1a4, 4, 10, 3, 4, 0x22);
            if (m.at<uint8_t>(0x99c55d)) // g_Blink
                text_.draw("RECORDING", 0x118, 0x16, 0x12, 3, 4, 6);
        }
        return;
    }
    const int cw = m.at<int32_t>(0x6d2c84), ch = m.at<int32_t>(0x6d2c98); // g_CharWidth2, g_CharHeight2
    const float bx = m.at<float>(0xbc8054), by = m.at<float>(0xbc8050);  // g_TutorialUI_BoxX/Y
    if (!m.at<uint8_t>(0xbc8048) && m.at<uint8_t>(0x71a3e1)) { // !g_Tutorial_SmallTextWindowOff && g_Tutorial_ActiveFlag
        for (int row = 0; row < 8; row++)
            for (int col = 0; col < 40; col++) {
                const uint32_t cell = 0xbc8354 + static_cast<uint32_t>(row * 0x50 + col * 2); // g_TutorialUI_ScrollBuffer
                const char c[2] = {m.at<char>(cell), 0};
                if (c[0] == ' ')
                    continue;
                int colour = m.at<uint8_t>(cell + 1);
                const int x = static_cast<int>(static_cast<float>(cw * col) + bx);
                const int y = static_cast<int>(static_cast<float>((ch + 3) * row) + by);
                if (colour >= 0x40) {
                    m.at<int32_t>(0x6ca1f0) = m.at<int32_t>(0xbc9664); // the intensity: g_TutorialUI_PulseLevel
                    text_.draw(c, x, y, 1, 2, 4, colour - 0x40);
                    m.at<int32_t>(0x6ca1f0) = 100;
                } else
                    text_.draw(c, x, y, 1, 2, 4, colour);
            }
        const int col = m.at<int8_t>(0xbc833c); // g_TutorialUI_ScrollPos
        const bool on = m.at<int32_t>(0xbc8188) == 0 ? m.at<uint8_t>(0x99c55d) != 0
                                                     : m.at<char>(0xbc8582 + static_cast<uint32_t>(col) * 2) != ' ';
        if (on && !m.at<uint8_t>(0xbc8198) && draw2d)
            draw2d->colored_box(static_cast<int>(static_cast<float>(col * cw) + bx),
                                static_cast<int>(static_cast<float>(7 * (ch + 3)) + by), cw, ch, 8, false);
    }
    if (m.at<uint8_t>(0xbc8064)) { // g_TutorialCounter
        text_.draw("Tutorial Counter:", 0x118, 4, 0x12, 3, 4, 2);
        text_.draw(std::to_string(counter).c_str(), 0x1a4, 4, 10, 3, 4, 0x22);
        text_.draw("Latest commands: ", 0x118, 0x16, 0x12, 3, 4, 2);
        for (int k = 0, y = 0x16; y < 0x70; k++, y += 0x12)
            text_.draw(mem_cstr(m, 0xbc8224 + static_cast<uint32_t>(k) * 0x32, 0x32).c_str(), 0x1a4, y, 0x28, 2, 4, 0x22);
    }
}

bool MainLoop::pop_key_event()
{
    // Input_PopKeyEvent (0x4bdae0): with no tutorial playing or recording, the next
    // queued key
    Memory& m = game_.mem;
    if (m.at<uint8_t>(kTutorialEvent) && m.at<int32_t>(kView) != 0xd)
        return tutorial_pop_key_event(game_); // the tutorial's recorded keys
    const int r = m.at<int32_t>(kQueueRead);
    if (r == m.at<int32_t>(kQueueWrite))
        return false;
    m.at<uint8_t>(kKeyType) = m.at<uint8_t>(kQueueTypes + static_cast<uint32_t>(r));
    m.at<int32_t>(kKeyCode) = m.at<int32_t>(kQueueCodes + static_cast<uint32_t>(r) * 4);
    m.at<int32_t>(kQueueRead) = (r + 1) % 0x14;
    return true;
}

// Input_HandleKeys (0x4be0a0), Enter (0x4be4f0) and ` (0x4bf0b0): the console line.
void MainLoop::open_console(uint32_t prefill)
{
    Memory& m = game_.mem;
    if ((!m.at<uint8_t>(0x99c68d) && !m.at<uint8_t>(0x99c582)) || m.at<int32_t>(kView) >= 0xd) // g_DebugMode, g_IsNetworkGame
        return;
    m.at<uint8_t>(kTextEditActive) = 1;
    const std::string pre = mem_cstr(m, prefill, 0x100);
    m.at<int32_t>(0x99658c) = 1;         // g_TextEdit_FieldID
    m.at<uint32_t>(0x996964) = 0x9a2f24; // g_TextEdit_Buffer: g_Console_Line
    std::memcpy(m.ptr(0x9a2f24, pre.size() + 1), pre.c_str(), pre.size() + 1);
    m.at<int32_t>(0x990064) = 0x34; // g_TextEdit_MaxLen
    m.at<int32_t>(0x993a18) = static_cast<int32_t>(pre.size()); // g_TextEdit_Cursor
    m.at<int32_t>(0x992ce0) = 0x112; // g_TextEdit_X
    m.at<int32_t>(0x992ce4) = 6;     // g_TextEdit_Y
    m.at<int32_t>(0x993e64) = 2;     // g_TextEdit_Font
    m.at<int32_t>(0x990c18) = 3;     // g_TextEdit_Color
    m.at<uint8_t>(0x9828ec) = 0;     // g_TextEdit_ReplaceOnType
}

void MainLoop::global_handle_input(int vk, int ch, bool down)
{
    if (ui::Screen* s = screen(game_.mem.at<int32_t>(kView)))
        s->key(vk, ch, down);
}

void MainLoop::input_handle_keys()
{
    Memory& m = game_.mem;
    while (pop_key_event()) {
        const int type = m.at<uint8_t>(kKeyType);
        const int code = m.at<int32_t>(kKeyCode);
        const int view = m.at<int32_t>(kView);
        const bool cheat = m.at<uint8_t>(0x99c68c) != 0;
        const bool msg_answered = m.at<int32_t>(0x9f3af0) == 0 && m.at<uint8_t>(0x9e30c4); // g_MsgAnswer_Count, ...AnimationCompleteFlag
        const bool net = m.at<uint8_t>(0x99c582) != 0;
        const auto time_keys_allowed = [&] {
            return view != 10 && view < 0xd && m.at<int32_t>(0x99c690) == 0; // g_SpaceBattle_SpeedLocked
        };
        if (type == 1) {
            if (code >= 0x70 && code < 0x7b) {
                // F1..F11: the screen of that number, when no switch is under way
                if (!m.at<uint8_t>(kAnim) && !m.at<uint8_t>(kPending) && m.at<int32_t>(kRequested) < 1) {
                    bool locked_screen = false; // the space battle, a taken colony, options over a battle or invasion
                    if (view == 0xb)
                        locked_screen = true;
                    else if (view == 3 && grwar_get_winner(game_, m.at<int32_t>(kCurrentPlanet)) == -1)
                        locked_screen = true;
                    else if (view == 0xd && (m.at<uint8_t>(0x96f28c) || m.at<uint8_t>(0x96e464)))
                        locked_screen = true;
                    bool go = false;
                    if (!locked_screen || cheat) {
                        if (view == 10)
                            go = msg_answered;
                        else if (view == 0xd)
                            go = locked_screen || !m.at<uint8_t>(0x96f28c); // g_Multiplayer_MessageQueueCount
                        else
                            go = view < 0xe;
                    }
                    if (go && view != code - 0x6f && (!m.at<uint8_t>(0xbc961d + static_cast<uint32_t>(code)) || cheat)) {
                        // (g_UI_ScreenLocked by the screen's number; F11 only while a
                        // space battle is waiting; the tutorial's R step: no tutorial)
                        bool any_battle = true;
                        if (code == 0x7a) {
                            any_battle = false;
                            for (uint32_t a = 0xaa0646; a < 0xabd17e; a += 0x2dec) // g_SpaceBattleSlot_StatusFlag
                                if (m.at<uint8_t>(a))
                                    any_battle = true;
                        }
                        if (any_battle)
                            m.at<int32_t>(kRequested) = code - 0x6f;
                    }
                }
            } else if (code == 0x7b) {
                // F12: the cheat mode in debug mode; Shift+F12 a screenshot (grabNNN.bmp:
                // not written by the port); Ctrl+F12 a debug break
                if (!m.at<uint8_t>(0x992c70) && !m.at<uint8_t>(0x98fff4) && m.at<uint8_t>(0x99c68d)) {
                    m.at<int32_t>(0xa9ab90)++;                       // g_CheatToggleCount
                    m.at<uint8_t>(0x99c68c) = m.at<uint8_t>(0x99c68c) == 0; // g_CheatMode (SyncMultiplayerState 0x3fd: network)
                }
            }
            if (!m.at<uint8_t>(kTextEditActive)) {
                switch (code) {
                case 0x0d:
                    if (view == 0xf && m.at<uint8_t>(0x9d36b8)) // g_MainMenu_NetErrorShown
                        m.at<uint8_t>(0x9d36b8) = 0;
                    // the console line opens (debug mode or a network game), with
                    // g_Console_Prefill; then the key goes to the screen like any other
                    open_console(0x9a30cc);
                    global_handle_input(code, 0, true);
                    break;
                case 0x20: // Space: the pause
                case 0x13:
                    if (code == 0x13) {
                        global_handle_input(code, 0, true);
                        break;
                    }
                    if (!net && time_keys_allowed())
                        set_game_paused(game_, m.at<uint8_t>(0x990cf9) == 0, false);
                    break;
                case 0x30: // 0: the profiler's counters cleared, measuring on
                    m.at<int32_t>(0x9a3040) = 1; // g_Debug_Measure
                    break;
                case 0x31:
                case 0x32:
                case 0x33: // 1..3: the speed (PlayClickSound(10): no sound yet)
                    if (!net && time_keys_allowed()) {
                        set_game_speed(game_, code - 0x30, false);
                        set_game_paused(game_, false, false);
                    }
                    break;
                default: global_handle_input(code, 0, true); break;
                }
            } else if (code == 0x0d) {
                // Enter: the console's line run (field 1); the save name, the lobby's
                // chat, the main menu's and IRC's fields are their screens' (not ported),
                // the design name ends with DesignUI_EndNameEdit; on the starmap the planet's (0x15) and fleet's
                // (0x16) names signal the tutorial (3, 4) and the edit ends, as on the
                // colony screen
                m.at<uint8_t>(0x9828ec) = 0; // g_TextEdit_ReplaceOnType
                const int field = m.at<int32_t>(0x99658c);
                if (field == 1) {
                    m.at<uint8_t>(kTextEditActive) = 0;
                    if (m.at<uint8_t>(0x9a2f24) != 0) // g_Console_Line
                        console_process_command(game_, mem_cstr(m, 0x9a2f24, 0x100));
                } else {
                    if (view == 0xd && options_save_named)
                        options_save_named(); // OptionsUI_SaveNamedGame
                    if (view == 0xf && menu_confirm_edit)
                        menu_confirm_edit(); // MainMenu_ConfirmTextEdit
                    if (view == 0xe || view == 0x10)
                        game_.not_ported("Input_HandleKeys: Enter in the text edit of view " + std::to_string(view));
                    if (view == 5 && design_end_name_edit)
                        design_end_name_edit(); // DesignUI_EndNameEdit
                    if (view == 2) {
                        if (field == 0x16)
                            tutorial_signal_event(game_, 4);
                        if (field == 0x15)
                            tutorial_signal_event(game_, 3);
                        m.at<uint8_t>(kTextEditActive) = 0;
                    }
                    if (view == 3)
                        m.at<uint8_t>(kTextEditActive) = 0;
                }
            } else if (code == 0x1b) {
                // Escape, when no screen switch is under way: the console closed; the
                // lobby back to the main menu; on the starmap the text saved when the
                // edit began (0x990b18) put back; the main menu's MainMenu_CancelTextEdit;
                // elsewhere (not the options or the IRC screen, not ported; the design
                // screen's DesignUI_CancelEdit) the edit ends
                m.at<uint8_t>(0x9828ec) = 0;
                if (!m.at<uint8_t>(kPending) && !m.at<uint8_t>(kAnim) && m.at<int32_t>(kRequested) < 1) {
                    if (m.at<int32_t>(0x99658c) == 1)
                        m.at<uint8_t>(kTextEditActive) = 0;
                    else if (view == 5) {
                        if (design_cancel_edit)
                            design_cancel_edit(); // DesignUI_CancelEdit
                    } else if (view == 0xd) {
                        if (options_cancel_save_name)
                            options_cancel_save_name(); // OptionsUI_CancelSaveName
                    } else if (view == 0xf) {
                        if (menu_cancel_edit)
                            menu_cancel_edit(); // MainMenu_CancelTextEdit
                    }
                    else if (view == 0xe)
                        m.at<int32_t>(kRequested) = 0xf;
                    else if (view != 0x10) {
                        if (view == 2) {
                            const std::string saved = mem_cstr(m, 0x990b18, 200);
                            m.at<uint8_t>(kTextEditActive) = 0;
                            std::memcpy(ui::text_edit_buffer(game_), saved.c_str(), saved.size() + 1);
                        } else
                            m.at<uint8_t>(kTextEditActive) = 0;
                    }
                }
            } else
                ui::text_edit_key(game_, code);
        } else if (type == 0) {
            if (!m.at<uint8_t>(kTextEditActive)) {
                if (code == 0x6f || code == 0x4f) { // o: options
                    if ((view != 10 || msg_answered))
                        options_toggle(true);
                } else if (code == 0x76 || code == 0x56) { // v: the version shown for a second
                    m.at<int32_t>(0x9a309c) = m.at<int32_t>(kTickCount); // g_Version_ShowTime
                } else if (code == 0x70 || code == 0x50) { // p: the pause
                    if (!net && time_keys_allowed())
                        set_game_paused(game_, m.at<uint8_t>(0x990cf9) == 0, false);
                } else {
                    bool done = false;
                    if ((code == 0x6d || code == 0x4d) && view != 10 && view < 0xe) { // m: the messages
                        bool locked_screen = view == 0xb || (view == 3 && grwar_get_winner(game_, m.at<int32_t>(kCurrentPlanet)) == -1) ||
                                             (view == 0xd && (m.at<uint8_t>(0x96f28c) || m.at<uint8_t>(0x96e464)));
                        if (!locked_screen || cheat) {
                            if (m.at<int32_t>(kRequested) < 1) {
                                if (!m.at<uint8_t>(0xbc9696)) // g_UI_ScreenLocked_Messages
                                    m.at<int32_t>(kRequested) = 10;
                                done = true;
                            }
                        }
                    }
                    if (!done && code == 0x60 && view < 0xe) {
                        open_console(0x9a30d4); // g_Console_PrefillBacktick
                        done = true;
                    }
                    if (!done)
                        global_handle_input(0, code, true);
                }
            } else
                ui::text_edit_char(game_, code);
        } else if (type == 2)
            global_handle_input(code, 0, false);
    }
}

// ---- MainGameLoop_Update (0x4c1140) ----

void MainLoop::starmap_process_pending_screen_switch()
{
    Memory& m = game_.mem;
    if (m.at<int32_t>(kView) != 2)
        return;
    if (m.at<uint8_t>(0xb8226e)) { // g_Starmap_OverlayFlag
        m.at<int32_t>(kRequested) = 0xb;
        m.at<int32_t>(kReadyView) = 0;
        m.at<int32_t>(kQueuedView) = 0;
        return;
    }
    if (m.at<int32_t>(kReadyView) != 0) {
        m.at<int32_t>(kRequested) = m.at<int32_t>(kReadyView);
        m.at<int32_t>(kReadyView) = 0;
    }
    if (m.at<int32_t>(kQueuedView) != 0 && !m.at<uint8_t>(0xb821e9) && !m.at<uint8_t>(0xb821e8) && !m.at<uint8_t>(0x96f4f0) &&
        !m.at<uint8_t>(0x9965bc) && !m.at<uint8_t>(0xb821d8)) { // gliding, fleet panel, transfer, build panel, its animation
        m.at<int32_t>(kReadyView) = m.at<int32_t>(kQueuedView);
        m.at<int32_t>(kQueuedView) = 0;
    }
}

void MainLoop::update_game_logic()
{
    Memory& m = game_.mem;
    if (m.at<int32_t>(0x9a30c0) == 0) { // g_InUpdateLoopFlag
        m.at<int32_t>(0x9a30c0) = 1;
        main_game_loop_update();
        m.at<int32_t>(0x9a30c0) = 0;
    }
}

void MainLoop::main_game_loop_update()
{
    Memory& m = game_.mem;
    // Socket_PollAll, Multiplayer_ProcessPackets, Lobby_Update, NetworkSystem_Update,
    // MainMenu_ShowPendingNetError: the network (not ported); InputSystem_Handle is
    // empty
    starmap_process_pending_screen_switch();
    const int32_t now = tick_count();
    m.at<int32_t>(kTickCount) = now;
    if (m.at<int32_t>(kLastRender) < now - 500)
        m.at<int32_t>(kLastRender) = now - 500;
    if (m.at<int32_t>(kCurRender) < now - 500)
        m.at<int32_t>(kCurRender) = now - 500;
    // the screens the top bar's list cannot open: diplomacy without diplomatic events,
    // and for race 5 (or with the feature off) diplomacy, spies and trade
    if (!m.at<uint8_t>(0xbc968e)) // g_UI_ScreenLocked_Starmap
        m.at<uint8_t>(0xbc9692) = m.at<int32_t>(0x834504) == 0; // Diplomacy_GetEventCount
    if (m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(m.at<int32_t>(0x6d2c68))) == 5) { // g_Empire_Race of the player
        m.at<uint8_t>(0xbc9692) = 1;
        m.at<uint8_t>(0xbc9693) = 1;
        m.at<uint8_t>(0xbc9694) = 1;
    }
    if (!m.at<uint8_t>(0x9965b3)) // g_Feature_DiplomacyEnabled
        m.at<uint8_t>(0xbc9692) = 1;
    if (!m.at<uint8_t>(0x9965b2)) // g_Feature_EspionageEnabled
        m.at<uint8_t>(0xbc9693) = 1;
    if (!m.at<uint8_t>(0x98fd60)) // g_Feature_TradeEnabled
        m.at<uint8_t>(0xbc9694) = 1;

    // the 10 ms UI tick
    while (now - m.at<int32_t>(kCurRender) > 10) {
        m.at<int32_t>(0x9a30c4)++; // g_UpdateCounter (GameYield every 10th)
        m.at<int32_t>(kCurRender) += 10;
        input_handle_keys();
        tutorial_record_or_replay_input(game_);
        if (m.at<int32_t>(kView) < 0xe) {
            // ResearchUI_Tick, DesignUI_Tick, HelpUI_Tick, MessagesUI_Tick,
            // DiplomacyUI_Tick, SpyUI_Tick, TradeUI_Tick, InfoUI_Tick, Starmap_Tick,
            // SpaceBattleUI_TickIfShown, Colony_UpdateSelectionKind and
            // ColonyView_Tick, StatusBar_Tick
            for (int v : {4, 5, 1, 10, 6, 7, 8, 9, 2, 0xb, 3})
                if (ui::Screen* s = screen(v))
                    s->tick();
            top_bar_.status_bar_tick();
        }
        // Lobby_CountDownNotReadyBlink: not ported
        tutorial_update(game_);
        if (!m.at<uint8_t>(0xbc8198)) // g_TutorialWaitClickFlag
            m.at<int32_t>(0xbca2b0)++; // g_Tutorial_Tick
        if (ui::Screen* s = screen(0xf))
            s->tick(); // MenuScreens_Update
        // ServiceSoundSystem: not ported
        ui::ui_box_tick(game_);
        if (ui::Screen* s = screen(0xd))
            s->tick(); // OptionsUI_Tick
        if (camera_keys)
            camera_keys();
        if (!m.at<uint8_t>(kPending) && !m.at<uint8_t>(kAnim)) {
            if (edge_scroll)
                edge_scroll();
            // SpaceBattle_EdgeScroll, Colony_HandleMouseClick: not ported
        }
        m.at<int32_t>(0x9a30b0)++; // g_Mouse_CursorAnimCounter
    }

    // the 50 ms game tick
    if (m.at<uint8_t>(0xa08c34)) // g_Multiplayer_StatusFlags: the network (not ported)
        return;
    while (now - m.at<int32_t>(kLastRender) > 0x32) {
        m.at<int32_t>(kLastRender) += 0x32;
        tick_pass(game_); // g_GameTotalTickCount
        if (!m.at<uint8_t>(0x99c581)) // g_Multiplayer_GameActiveFlag
            continue;
        if (!stopped_.empty())
            continue;
        try {
            const bool net = m.at<uint8_t>(0x99c582) != 0;
            if (!m.at<uint8_t>(0x990cf9) && ((!m.at<uint8_t>(0x9903b4) && !m.at<uint8_t>(kAnim)) || net))
                sim_tick(game_);
            else
                paused_tick(game_, m.at<int32_t>(kView));
            // the host's pings (network); Desync_HostTimedCheck; Net_AdvanceStep's
            // command processors (no commands from this program yet)
            int32_t& last_check = m.at<int32_t>(0x70bcc8); // g_Desync_LastCheckTicks
            const int32_t clock = m.at<int32_t>(0x993a14);  // g_Game_Clock
            if (clock < last_check)
                last_check = clock;
            if (last_check + 3000 < clock) {
                last_check = clock;
                m.at<int32_t>(0xb822a4) = 0; // g_Desync_BattleStepCount
            }
            StepCommands commands;
            ui::take_outbox(commands); // the player's commands of the last step
            net_step_commands(game_, commands);
        } catch (const std::exception& ex) {
            stopped_ = ex.what();
            std::fprintf(stderr, "the simulation stopped: %s\n", ex.what());
            report_stop();
        }
        after_frame();
    }
}

// ---- Game_DrawFrame (0x4b9f20) ----

void MainLoop::game_draw_frame()
{
    Memory& m = game_.mem;
    if ((m.at<uint8_t>(kPending) || m.at<uint8_t>(kAnim)) && m.at<int32_t>(0x99c574) == 0) // g_DrawFrame_Forced
        return;
    // the music and the race's start speech: no sound yet
    const int32_t now = m.at<int32_t>(kTickCount);
    const auto blink = [](int32_t t, int div) {
        // (t / div) % 2 == 0, as the original computes it for negative counts too
        const int32_t q = t / div;
        return static_cast<uint8_t>((q % 2) == 0);
    };
    m.at<uint8_t>(0x99c55c) = blink(now, 100); // g_UI_Blink100
    m.at<uint8_t>(0x99c55d) = blink(now, 200); // g_UI_Blink200
    m.at<uint8_t>(0x99c55e) = blink(now, 300); // g_UI_Blink300
    const auto pulse = [&](double div) {
        return static_cast<int32_t>((std::sin(static_cast<double>(now) * 3.1415 / div) + 1.0) * 50.0);
    };
    m.at<int32_t>(0x993164) = pulse(100.0); // g_UI_Pulse100
    m.at<int32_t>(0x982d28) = pulse(200.0); // g_UI_Pulse200_Unused
    m.at<int32_t>(0x99314c) = pulse(300.0); // g_UI_Pulse300
    // NetDialog_DrawText: network

    // the tooltip: shown once the mouse has stood on an element 400 ms, not while a
    // button is held (on the starmap's open radial menu, its command's tooltip)
    int32_t& tip = m.at<int32_t>(kTooltip);
    const bool menu_tip = m.at<int32_t>(kView) == 2 && m.at<int32_t>(0xb82204) > 0 && m.at<uint8_t>(0xb47540);
    if (tip < 1 || (((now <= m.at<int32_t>(0x99661c) + 400 && tip != m.at<int32_t>(0x9828e8)) || m.at<uint8_t>(kRawAny)) && !menu_tip)) {
        tip = 0;
        if (m.at<uint8_t>(kRawAny))
            m.at<int32_t>(0x99661c) = now; // g_LastInputActivityTick
    } else {
        m.at<int32_t>(0xa03b8c) = m.at<int32_t>(kLastMouseY); // g_Tooltip_Y
        const std::string text = mem_cstr(m, 0xa03b98 + 0x10 + static_cast<uint32_t>(tip) * 0x80, 100);
        m.at<int32_t>(0xa03b90) = m.at<int32_t>(kLastMouseX); // g_Tooltip_X
        int w = (static_cast<int>(text.size()) + 1 + 3) * 6;
        if (menu_tip) {
            // g_Starmap_CommandTooltips (0x993234 + command * 4): LoadGameTextFiles points
            // them at the texts 0x11/6/1.., read here from the text tables
            w = (static_cast<int>(game_.text.get(0x11, 6, m.at<int32_t>(0xb82204)).size()) + 1 + 3) * 6;
        }
        if (m.at<int32_t>(kLastMouseX) + w > 0x280)
            m.at<int32_t>(0xa03b90) = 0x280 - w;
    }
    // the sprites' clip (the right edge from the height, as the original has it)
    const int sh = m.at<int32_t>(0x830790);
    m.at<int32_t>(0x990a58) = 0;
    m.at<int32_t>(0x990a50) = 0;
    m.at<int32_t>(0x990a54) = (sh * 0x27f - 0x27f) / 0x1df;
    m.at<int32_t>(0x990a4c) = (sh * 0x1df - 0x1df) / 0x1df;
    m.at<int32_t>(0x9828e8) = tip; // g_Tooltip_LastElementID

    dev_.begin_frame();
    // the display mode's g_ScreenWidth / g_ScreenHeight (port-side: the window can be
    // resized, so they follow it)
    m.at<int32_t>(0x830794) = dev_.width();
    m.at<int32_t>(0x830790) = dev_.height();
    top_bar_.update_buttons(); // TopBar_UpdateButtons
    const int view = m.at<int32_t>(kView);
    ui::Screen* s = screen(view);
    if (s) {
        s->enter3();
        s->draw();
    }
    tutorial_draw_text(); // TutorialUI_DrawText
    // UpdateSystemMemoryStatus_PerFrame, NetDialog_DrawText
    if (static_cast<uint32_t>(now - m.at<int32_t>(0x9a309c)) < 1000 || m.at<uint8_t>(0x99c68d)) // g_Version_ShowTime, g_DebugMode
        text_.draw("Version 1.14 NT", 10, 0x1d6, 0x3c, 2, 4, 3);
    if (tip > 0 && view < 0xe) {
        std::string t;
        if (menu_tip)
            t = game_.text.get(0x11, 6, m.at<int32_t>(0xb82204)); // g_Starmap_CommandTooltips
        else
            t = mem_cstr(m, 0xa03b98 + 0x10 + static_cast<uint32_t>(tip) * 0x80, 100);
        // DrawText(text, x + 0x15, y + 2, length 0x63, font 0x1a, flags 0xc, colour 2)
        text_.draw(t.c_str(), m.at<int32_t>(0xa03b90) + 0x15, m.at<int32_t>(0xa03b8c) + 2, 0x63, 0x1a, 0xc, 2);
    }
    // the mouse cursor. With no shape set by a screen this frame, the flags of the
    // element under the mouse (g_Mouse_CursorElement), 0 when not 0..9. MOUSE.BMP
    // (UI image 0x5b) is a grid of 20 x 20 cells: the column the shape, the row the
    // frame (g_Mouse_CursorAnimCounter / 5 % 40). Shapes 0 and 1 hang from the mouse,
    // the others are centred on it (the original's table of 12 offsets: 0, 0, then
    // 10s). Drawn with the black keyed out.
    m.at<int32_t>(0x9a2fec) = m.at<int32_t>(0x9a3068); // g_Mouse_PrevCursorDrawY_Unused
    m.at<int32_t>(0x9a2ff0) = m.at<int32_t>(0x9a3090); // g_Mouse_PrevCursorDrawX_Unused
    m.at<int32_t>(0x9a3090) = m.at<int32_t>(kMouseX);  // g_Mouse_CursorDrawX
    m.at<int32_t>(0x9a3068) = m.at<int32_t>(kMouseY);  // g_Mouse_CursorDrawY
    int32_t& shape = m.at<int32_t>(0xa08920);          // g_Mouse_CursorShape
    if (shape == -1) {
        const int el = ui::find_ui_element_at_mouse(game_);
        m.at<int32_t>(0xa08918) = el; // g_Mouse_CursorElement
        shape = m.at<int32_t>(0xa03c10 + static_cast<uint32_t>(el) * 0x80); // g_UIElementsByID_Flags
        if (9 < shape || shape < 0)
            shape = 0;
    }
    if (-1 < shape && draw2d) {
        static constexpr int kOffset[12] = {0, 0, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10};
        const int frame = (m.at<int32_t>(0x9a30b0) / 5) % 0x28; // g_Mouse_CursorAnimCounter
        draw2d->tiled(0x5b, shape * 0x14, frame * 0x14, m.at<int32_t>(0x9a3090) - kOffset[shape],
                      m.at<int32_t>(0x9a3068) - kOffset[shape], 0x14, 0x14, true, 0xffffffff); // DrawTiledBackground
    }
    shape = -1;
    // Debug_DrawProfilerGrid (0x657ef0), in cheat mode with g_Debug_Measure: four
    // columns 50 apart of 20 rows (y 0x14..0x190) over g_Debug_ProfilerCounters
    // (0x99006c): the number 1..80 (2 characters, right-aligned) and, when above 0, the
    // counter's per mille of counter 0 rounded to tenths of it ((c * 1000 / c0 + 5) /
    // 10, 4 characters at x + 0x14), font 2, colour 3. Counter 0 becomes 1 when it is 0.
    // Over 4000 in counter 0, all 100 are halved. Nothing in the exe counts into them
    // (the profiling was compiled out), so the grid shows 1..80 and a 100 at 1.
    if (m.at<uint8_t>(0x99c68c) && m.at<int32_t>(0x9a3040)) {
        int32_t& c0 = m.at<int32_t>(0x99006c);
        for (int col = 0; col < 4; col++)
            for (int row = 0; row < 20; row++) {
                if (c0 == 0)
                    c0 = 1;
                const int c = m.at<int32_t>(0x99006c + static_cast<uint32_t>(col * 20 + row) * 4);
                const int v = (c * 1000 / c0 + 5) / 10;
                const int x = col * 50, y = 0x14 + row * 0x14;
                text_.draw(std::to_string(row + 1 + col * 20).c_str(), x, y, 2, 2, 2, 3); // DrawInt
                if (v > 0)
                    text_.draw(std::to_string(v).c_str(), x + 0x14, y, 4, 2, 2, 3);
            }
        if (c0 > 4000)
            for (uint32_t i = 0; i < 100; i++)
                m.at<int32_t>(0x99006c + i * 4) /= 2;
    }

    // IG2_INPUT's shots
    for (const Scripted& sc : script_)
        if (sc.what == "shot" && sc.frame == frames_) {
            ui::Image im = dev_.read_pixels();
            for (std::size_t i = 3; i < im.rgba.size(); i += 4)
                im.rgba[i] = 0xff;
            if (SDL_Surface* sf = SDL_CreateSurfaceFrom(im.w, im.h, SDL_PIXELFORMAT_ABGR8888, im.rgba.data(), im.w * 4)) {
                SDL_SaveBMP(sf, sc.a.c_str());
                SDL_DestroySurface(sf);
            }
        }
    // IG2_SHOT: the Nth frame written to a file, and the program ends
    if (!shot_file_.empty() && frames_ + 1 >= shot_frame_) {
        ui::Image im = dev_.read_pixels();
        for (std::size_t i = 3; i < im.rgba.size(); i += 4)
            im.rgba[i] = 0xff; // the screen's alpha is no part of the picture
        if (SDL_Surface* sf = SDL_CreateSurfaceFrom(im.w, im.h, SDL_PIXELFORMAT_ABGR8888, im.rgba.data(), im.w * 4)) {
            SDL_SaveBMP(sf, shot_file_.c_str());
            SDL_DestroySurface(sf);
        }
        exit_ = true;
    }
    dev_.end_frame(); // Screen_Flip
    frames_++;
    after_frame();
}

void MainLoop::after_frame()
{
    for (const auto& w : game_.missing)
        if (std::find(missing_seen_.begin(), missing_seen_.end(), w) == missing_seen_.end()) {
            missing_seen_.push_back(w);
            std::fprintf(stderr, "not ported: %s\n", w.c_str());
        }
    game_.missing.clear();
    Memory& m = game_.mem;
    char buf[256];
    std::snprintf(buf, sizeof buf, "Imperium Galactica II - %d.%02d.%02d - speed %d%s%s", m.at<int32_t>(0x990458),
                  m.at<int32_t>(0x993284), m.at<int32_t>(0x993f08), m.at<int32_t>(0x99bf40),
                  m.at<uint8_t>(0x990cf9) ? " - paused" : "", stopped_.empty() ? "" : (" - stopped: " + stopped_).c_str());
    if (title_ != buf) {
        title_ = buf;
        SDL_SetWindowTitle(window_, buf);
    }
}

// ---- WinMain's loop (InitializeApplication 0x4c17a0, from LAB_004c1f10) ----

void MainLoop::run(int start_view, bool loaded)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    SDL_StartTextInput(window_);

    // the start: g_UI_LastRenderTick = g_UI_CurrentRenderTick = GetTickCount() / 50 x 50
    I(kTickCount) = tick_count();
    I(kLastRender) = (I(kTickCount) / 0x32) * 0x32;
    I(kCurRender) = I(kLastRender);
    I(0x9a30c0) = 0;   // g_InUpdateLoopFlag: 0 in a new process (a checker's save can hold its 1)
    if (loaded) {
        // the command line's "load" path: SingleStartGame, SetGameSpeed(1, 1), the save
        // loaded (by the program before this), SetGameSpeed(1, 1), the start screen with
        // its animation flag set
        B(0x99c582) = 0;   // g_IsNetworkGame
        B(0xa08c34) = 0;   // g_Multiplayer_StatusFlags
        I(0x99c54c) = 1;   // g_Net_StepInterval
        B(0x6d2c78) = 1;   // g_IsServer
        B(0x99c581) = 1;   // g_Multiplayer_GameActiveFlag
        B(0x99c583) = 1;   // g_Net_SessionOpen
        set_game_speed(game_, 1, true);
        B(0x999f58) = 1;   // g_IsGameSimulationPaused
        I(kLastRender) = (I(kTickCount) / 0x32) * 0x32;
        I(kCurRender) = I(kLastRender);
        set_game_speed(game_, 1, true);
        B(0x96f28c) = 0;   // g_Multiplayer_MessageQueueCount
    }
    I(kView) = start_view;
    B(kAnim) = 1;
    uint8_t u12 = 1; // uVar12's low byte: g_UI_AnimInProgress as last read
    I(kRequested) = 0;
    I(kTargetPlanet) = 0;

    bool first = true; // bVar1
L1f10:
    if (exit_)
        return;
    if (I(kView) < 0)
        I(kView) = -I(kView);
    first = true;
    if (u12 == 0) {
        if (B(kInUpdate) == 0) {
        L1f3d:
            if (!first) {
                // a mouse event: let go over the element the button went down on, or a
                // press on an element (at once on a held button)
                if (u12 != 0)
                    goto L20ef;
                if (B(kAnyDown) == 0) {
                    if (I(kHoverId) == I(kPrevHover) && B(element_type(static_cast<uint32_t>(I(kHoverId)))) == 0)
                        goto Ljoined;
                } else if (I(kHoverId) != 0) {
                    if (B(element_type(static_cast<uint32_t>(I(kHoverId)))) == 0)
                        goto L210a;
                Ljoined:
                    if (B(kChanged))
                        goto L210a;
                }
            }
            if (!pump_messages())
                return;
            I(kPrevHover) = I(kHoverId);
            update_game_logic();
            // Game_ProcessTick: the network dialog (single player: returns at once)
            game_draw_frame();
            mouse_update_state();
            if (!B(kHoverLocked))
                I(kHoverId) = ui::find_ui_element_at_mouse(game_);
            if (I(kPendingClick) > 0) {
                I(kHoverId) = I(kPendingClick);
                B(kAnyDown) = 1;
                B(kChanged) = 1;
            }
            I(kHover) = I(kHoverId) - 0x1e;
            I(kPendingClick) = 0;
            if (!B(kAnyDown))
                B(kHoverLocked) = 0;
            {
                const int32_t req = I(kRequested);
                u12 = B(kAnim);
                I(kTooltip) = I(kHoverId);
                first = false;
                if (req > 0 && B(kAnim) == 0 && B(kPending) == 0) {
                    u12 = 1;
                    B(kAnim) = 1;
                    I(kRequested) = 0;
                    if (I(kTargetPlanet) > 0)
                        I(kCurrentPlanet) = I(kTargetPlanet);
                    I(kTargetPlanet) = 0;
                    I(kView) = req;
                }
            }
            goto L1f3d;
        }
    } else {
    L20ef:
        I(kHoverId) = 0;
        I(kHover) = -0x1e;
        B(kPending) = 1;
    }
L210a: {
    const uint8_t was_in_update = B(kInUpdate);
    B(kLastInUpdate) = B(kInUpdate);
    if (I(kHoverId) < 1 || u12 != 0 || B(element_type(static_cast<uint32_t>(I(kHoverId)))) == 0)
        B(kInUpdate) = 0;
    else
        B(kInUpdate) = 1;
    if (was_in_update == 0)
        goto L227c;
    // a held button: frames while it is held
    while ((first || (B(kAnyDown) && u12 == 0)) && B(kPending) == 0 && I(kRequested) < 1) {
        if (!pump_messages())
            return;
        update_game_logic();
        game_draw_frame();
        mouse_update_state();
        u12 = B(kAnim);
        I(kPendingClick) = 0;
        first = false;
    }
    I(kHoverId) = 0;
    I(kHover) = -0x1e;
    I(kPrevHover) = -1;
    I(kTooltip) = ui::find_ui_element_at_mouse(game_);
    u12 = B(kAnim);
    if (I(kRequested) > 0) {
        if (B(kAnim) == 0) {
            u12 = B(kPending);
            if (B(kPending))
                goto L22c5;
            I(kView) = I(kRequested);
            u12 = 1;
            B(kAnim) = 1;
            I(kRequested) = 0;
            if (I(kTargetPlanet) > 0)
                I(kCurrentPlanet) = I(kTargetPlanet);
        }
        goto L2280;
    }
}
L227c:
    if (u12)
        goto L2280;
    if (B(kPending))
        goto L22c5;
    goto L22cf;
L2280:
    I(kHoverId) = 0;
    I(kHover) = -0x1e;
    B(kPending) = 1;
    I(kTooltip) = 0;
    B(0xa9d5f0) = 0; // g_TopBar_ScreenMenuOpen
    B(0xa9d5d8) = 0; // g_TopBar_ResearchMenuOpen
    B(0xa9d5d9) = 0; // g_TopBar_MessageListOpen
    if (u12 == 0)
        goto L22c5;
    goto L2444;
L22c5:
    I(kCurRender) = I(kTickCount);
L22cf:
    B(kPending) = 0;
    // the top bar's time buttons (pause, speeds 1..3)
    if (I(kHoverId) >= 2 && I(kHoverId) <= 5)
        ui::top_bar_time_button(game_, I(kHoverId));
L2444:
    top_bar_.handle_menus(); // TopBar_HandleMenus
    if (B(kPending)) {
        I(0xa03b84) = 0; // g_UI_ElementCount
        I(0xa03b70) = 0; // g_UI_MaskResource
        I(kHoverId) = 0;
        // View_UnloadUIImages(g_SetUpViewMode): the port keeps its UI images
        B(kTextEditActive) = 0;
    }
    {
        // the leave hooks of the screen set up, when the view changes (the colony's
        // CleanupPlanet runs even when the colony screen comes again)
        const int view = I(kView), set_up = I(kSetUp);
        const bool pending = B(kPending) != 0;
        const auto leave = [&](int v) {
            if (ui::Screen* s = screen(v))
                s->leave();
        };
        if (view != 1 && set_up == 1 && pending)
            leave(1);
        if (view != 2 && set_up == 2 && pending)
            leave(2);
        if (set_up == 3 && pending)
            leave(3);
        for (int v : {4, 5, 6, 7, 8, 9, 10, 0xb, 0xd, 0xe, 0xf, 0x10})
            if (view != v && set_up == v && pending)
                leave(v);
    }
    if (I(kView) < 0)
        I(kView) = -I(kView);
    if (B(kLastInUpdate) == 0) {
        if (B(kPending))
            goto L2a40;
    L26e6:
        u12 = B(kAnim);
    } else {
        if (!B(kPending)) {
            // the event was a held button's: no screen takes it (the view is negative
            // until the loop's top)
            I(kView) = -I(kView);
            goto L26e6;
        }
    L2a40:
        // View_LoadUIImages(view): the port loads UI images when first drawn
        I(0x96df68) = 0; // g_Screen_EnterValue_Unused
        if (B(0x99c581) && !B(0x99c582) && (B(0x9903b4) || B(kAnim))) {
            I(kTickCount) = tick_count();
            if (I(kLastRender) < I(kTickCount) - 500)
                I(kLastRender) = I(kTickCount) - 500;
            for (int32_t d = I(kTickCount) - I(kLastRender); d > 0x32; d -= 0x32)
                I(kLastRender) += 0x32;
        }
        I(kCurRender) = I(kTickCount);
        u12 = 0;
        I(kHoverId) = 0;
        B(kAnim) = 0;
    }
    // the screen's enter steps (once a switch is pending) and its frame handler
    for (int v : {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0xb, 0xe, 0xf, 0x10, 0xd}) {
        if (I(kView) != v)
            continue;
        if (u12 != 0)
            goto L2a0e;
        if (ui::Screen* s = screen(v)) {
            if (B(kPending)) {
                s->enter();
                s->enter2();
                s->enter3();
            }
            s->frame();
        }
        u12 = B(kAnim);
    }
L2a0e:
    if (B(kPending)) {
        I(kSetUp) = I(kView);
        I(kCurRender) = I(kTickCount);
        B(kPending) = 0;
    }
    goto L1f10;
}

} // namespace ig2::app
