// The spies screen: entering and leaving, the UI elements, the mouse, the keys and the
// tick (SpyUI_*, ProcessSpyUIAction). The scene and the drawing are spies_draw.cpp.
#include "ui/spies.h"

#include "ui/assets.h"
#include "ui/elements.h"
#include "ui/outbox.h"
#include "ui/spies_globals.h"

#include "core/ai_daily.h"
#include "core/designs.h"
#include "core/espionage.h"
#include "core/game.h"
#include "core/memory.h"
#include "core/trade.h"

#include <cstring>
#include <string>

namespace ig2::ui {

using namespace spies;

// ---- the helpers ----

int16_t Spies::state(int slot)
{
    Memory& m = game_.mem;
    return m.at<int16_t>(spy_rec(slot, m.at<int32_t>(kPlayer)) + kSpyState); // g_Spy_State
}

void Spies::reset_order(bool active, bool changed)
{
    // the order cleared and the lists closed, as the original writes it at each place
    Memory& m = game_.mem;
    m.at<uint8_t>(kIsActive) = active ? 1 : 0;
    m.at<int32_t>(kOMission) = 0;
    m.at<int32_t>(kOTarget) = 0;
    m.at<int32_t>(kOParam1) = 0;
    m.at<int32_t>(kOParam2) = 0;
    m.at<int32_t>(kODays) = -1;
    m.at<int32_t>(kOCost) = -1;
    m.at<int32_t>(kOEvade) = -1;
    m.at<int32_t>(kOSuccess) = -1;
    m.at<uint8_t>(kMissionListOpen) = 0;
    m.at<uint8_t>(kEmpireListOpen) = 0;
    m.at<int32_t>(kTargetListKind) = 0;
    m.at<int32_t>(kFireConfirmOpen) = 0;
    m.at<uint8_t>(kOrderChanged) = changed ? 1 : 0;
}

int Spies::rebuild_carousel()
{
    // g_SpyUI_CarouselSpies: the player's agents (state > 0) on the places in order,
    // the rest none (-1); with 12 or more the rest is left as it was. The index of the
    // selected agent's place, or -1.
    Memory& m = game_.mem;
    const int player = m.at<int32_t>(kPlayer);
    const int slots = m.at<int32_t>(kSlotCount + static_cast<uint32_t>(player) * 4);
    int n = 0;
    for (int s = 1; s <= slots; s++)
        if (0 < m.at<int16_t>(spy_rec(s, player) + kSpyState)) {
            if (n < kPlaces) // (the original writes past the 12 places; the port stops)
                m.at<int32_t>(kPlaceSpy + place(n)) = s;
            n++;
        }
    if (n < kPlaces)
        for (int k = n; k < kPlaces; k++)
            m.at<int32_t>(kPlaceSpy + place(k)) = -1;
    const int sel = m.at<int32_t>(kSelected);
    for (int k = 0; k < kPlaces; k++)
        if (m.at<int32_t>(kPlaceSpy + place(k)) == sel)
            return k;
    return -1;
}

void Spies::drop_report()
{
    // the first report off the queue: the others move up (a 0x30-byte record each)
    Memory& m = game_.mem;
    int32_t& count = m.at<int32_t>(kReportCount);
    if (0 < count) {
        count--;
        const uint32_t n = static_cast<uint32_t>(count) * 0x30;
        if (n)
            std::memmove(m.ptr(kReport1, n), m.ptr(kReport2, n), n);
    }
}

void Spies::show_report()
{
    // the first report shown, its agent selected (the slot kept to go back to)
    Memory& m = game_.mem;
    m.at<int32_t>(kShownReport) = m.at<int32_t>(kRType) & 0xff;
    m.at<int32_t>(kSavedSlot) = m.at<int32_t>(kSelected);
    m.at<int32_t>(kSelected) = m.at<int32_t>(kRSpy);
}

void Spies::skip_empty_slots()
{
    // up past empty slots (below the slot count), then down past them
    Memory& m = game_.mem;
    const int slots = m.at<int32_t>(kSlotCount + static_cast<uint32_t>(m.at<int32_t>(kPlayer)) * 4);
    int32_t& sel = m.at<int32_t>(kSelected);
    while (sel < slots && state(sel) == 0)
        sel++;
    while (0 < sel && state(sel) == 0)
        sel--;
}

float Spies::mission_cost(int mi, int level)
{
    // a mission's cost (training: the level's, g_SpyTraining_Cost) as a float, times the
    // player's race's factor (g_Race_SpyMissionCostMult)
    Memory& m = game_.mem;
    int c = m.at<int32_t>(kMCost + mission(mi));
    if (mi == 1)
        c = m.at<int32_t>(kTrainingCost + static_cast<uint32_t>(level) * 4);
    const int race = m.at<uint8_t>(kRace + static_cast<uint32_t>(m.at<int32_t>(kPlayer)));
    return static_cast<float>(c) * m.at<float>(kCostMult + static_cast<uint32_t>(race) * 4);
}

int Spies::hire_cost()
{
    // the price of the report's agent (0x596c40): rank x the agent's empire's race's
    // factor x 3000; none for race 14
    Memory& m = game_.mem;
    const int e = m.at<int32_t>(kRTargetEmpire);
    const uint32_t r = spy_rec(m.at<int32_t>(kRSpy), e);
    if (m.at<uint8_t>(r + kSpyRace) == 0xe)
        return 0;
    const float rank = static_cast<float>(m.at<uint8_t>(r + kSpyRank));
    const int race = m.at<uint8_t>(kRace + static_cast<uint32_t>(e));
    return ftol(rank * m.at<float>(kHireFactor + static_cast<uint32_t>(race) * 4) * 3000.0f);
}

bool Spies::reorder_offered()
{
    // the report's "again" button (Refresh, Draw and DrawInfo test it the same way): a
    // finished mission's report for the selected, idle agent whose target still holds
    Memory& m = game_.mem;
    const int sel = m.at<int32_t>(kSelected), te = m.at<int32_t>(kRTargetEmpire), mi = m.at<int32_t>(kRMission);
    const int target = m.at<int32_t>(kRTarget), p5 = m.at<int32_t>(kRParam5);
    if (m.at<int32_t>(kShownReport) != 1 || m.at<int32_t>(kRCode) <= 3 || sel < 1)
        return false;
    if (state(sel) != 1 || sel != m.at<int32_t>(kRSpy))
        return false;
    if (te != 0 && !m.at<uint8_t>(kActive + static_cast<uint32_t>(te)))
        return false;
    if (m.at<int32_t>(kMTargetKind + mission(mi)) == 1 && target != 0 &&
        m.at<uint8_t>(planet_rec(target) + kPlanetOwner) != te)
        return false;
    if (mi == 8 && target != 0 && m.at<uint8_t>(kRSuccess) != 0)
        return false;
    return m.at<uint8_t>(kMOffered + mission(mi)) != 0 && p5 != 999 && p5 != 0x3e5;
}

void Spies::set_status_message(const std::string& text)
{
    // SetStatusMessage: PlayClickSound(6) not ported (sound)
    Memory& m = game_.mem;
    m.at<int32_t>(0xa9dd24) = 0; // g_StatusMessage_Ticks
    std::memcpy(m.ptr(0xa9db8c, static_cast<uint32_t>(text.size() + 1)), text.c_str(), text.size() + 1);
}

std::string Spies::mission_name(int mi) { return game_.text.get(0x11, 2, mi + 0x14); } // g_SpyMissionNames
std::string Spies::empire_name(int e) { return game_.text.get(0x11, 1, e + 0x21); }   // g_Empire_RaceNames_Array

std::string Spies::training_level_text(int level)
{
    return 1 <= level && level <= 5 ? training_text_[level - 1] : std::string();
}

std::string Spies::target_kind_text(int kind)
{
    return 1 <= kind && kind <= 5 ? kind_text_[kind - 1] : std::string();
}

// ---- entering and leaving ----

void Spies::enter()
{
    // SpyUI_Enter (0x593c90)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    for (int k = 1; k <= 5; k++) {
        training_text_[k - 1] = game_.text.get(7, 6, k); // g_SpyUI_TrainingLevelText
        kind_text_[k - 1] = game_.text.get(7, 6, k + 5); // g_SpyUI_TargetKindText
    }
    B(kSceneDrawn) = 0;
    // PlayWavFile(screens/spy/screen08.wav): no sound yet
    F(kFaceFlipBase) = 0.0f;
    m.at<uint32_t>(0x99c694) = kSpriteTable; // g_CurrentScreen_SpriteTable
    I(0x96df68) = 1;                         // g_Screen_EnterValue_Unused
    I(kSpin) = 0;
    I(kNamePulse) = 0;
    B(kNamePulseRising) = 1;
    I(kShownSpy) = -1;
    I(kSelected) = 1;
    F(kFaceFlip) = 30.0f; // 0x41f00000
    reset_order(true, false);
    I(kSavedSlot) = 0;
    B(kOSent) = 0;
    I(kShownReport) = 0;
    if (I(kViewMode) == 7 && 0 < I(kReportCount)) {
        I(kShownReport) = I(kRType) & 0xff;
        I(kSavedSlot) = 1;
        I(kSelected) = I(kRSpy);
    }
    const int came = I(kSetUpViewMode);
    if (came == 10 || came == 1 || came == 0xd) {
        B(kPlayOpening) = 0;
    } else {
        m.at<double>(kAngle) = 1.255; // 0x3ff4147ae147ae14
        B(kPlayOpening) = B(kOpeningOption);
    }
    B(kOpened) = B(kPlayOpening) == 0;
    F(kLightTime) = 0.0f;
    B(kInitComplete) = !B(kOpened);
    F(kLoopFrame) = 0.0f;
    B(kClosing) = 0;
    F(kPanelSlide) = 0.0f;
    initialize_scene();
    // (PlaySoundEffectFile(screens/spy/screen08.wav) unless opened; the demo mode: not ported)
    built_ = true;
}

void Spies::leave()
{
    // SpyUI_Close (0x593ee0): with the opening animation on, the screen closes (drawn and
    // the game run until its frame is back at 0, seen twice) before the view changes to
    // anything but the messages (10), the help (1) or the options (13); for those the
    // screen is drawn once more and kept as their background
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    B(kPlayOpening) = B(kOpeningOption);
    B(kInitComplete) = 1;
    const int view = I(kViewMode);
    const bool kept = view == 10 || view == 1 || view == 0xd;
    if (B(kOpeningOption) && !kept) {
        I(kViewMode) = 7;
        B(kClosing) = 1;
        // Object_NoOp(background); PlaySoundEffectFile(screens/spy/scrn08ki.wav): no sound yet
        bool seen = false;
        for (;;) {
            if (m.at<float>(kOpenFrame) == 0.0f) {
                if (seen)
                    break;
                seen = true;
            }
            B(0x99c574) = 1; // g_DrawFrame_Forced
            if (draw_frame)
                draw_frame();
            if (update_game_logic)
                update_game_logic();
            B(0x99c574) = 0;
            if (!draw_frame || !update_game_logic)
                break;
        }
        I(kViewMode) = view;
    } else if (kept) {
        B(0x99c580) = 1; // g_UI_TransitionActive
        draw();
        assets_.capture_screen_to_image(2);
        B(0x99c580) = 0;
    }
    // (the demo mode's model: not ported; RegisterGameSound(screens/spy/screen08.wav))
    B(kInitComplete) = 0;
    // ShutdownAnimationPlayer: the face animation is not ported
    B(kOpened) = 0;
    // the port: the lights on the world object go (the original's go with the scene)
    remove_place_lights();
    const Handle top = scene_.world_object();
    for (int* l : {&ambient_light_, &white_light_, &orange_light_, &blue_light_}) {
        if (top && *l >= 0 && *l < static_cast<int>(top->lights.size()))
            top->lights[static_cast<std::size_t>(*l)].type = -1;
        *l = -1;
    }
    remove_overlay_objects(); // UI_CleanupGlobalObjects1 / 2
    built_ = false;
}

// ---- the UI elements ----

void Spies::enter2()
{
    // SpyUI_CreateElements (0x595940)
    Memory& m = game_.mem;
    m.at<int32_t>(kElementCount) = 0x25;
    m.at<int32_t>(kMaskResource) = 0;
    const auto t = [&](int c) { return game_.text.get(7, 1, c); };
    const char* bug = "Ha ezt latod az bug!!! (Es szolj TSC-nek!!)"; // s_Ha_ezt_latod_az_bug
    create_ui_element(game_, 1, 0, 6, 0x61, 0x2b, 0x51, t(1).c_str(), 1, 1);
    create_ui_element(game_, 2, 0, 6, 0xd3, 0x2b, 0x51, t(2).c_str(), 1, 1);
    create_ui_element(game_, 3, 0, 0x1db, 0x1a8, 0x3c, 0x19, t(3).c_str(), 0, 1);
    create_ui_element(game_, 4, 0, 0x1db, 0x1a8, 0x3c, 0x19, t(4).c_str(), 1, 1);
    create_ui_element(game_, 5, 0, 0x255, 0x76, 0x1d, 0xac, bug, 0, 1);
    show_ui_element(game_, 5);
    create_ui_element(game_, 6, 0, 0x255, 0x76, 0x1d, 0xac, bug, 0, 1);
    show_ui_element(game_, 6);
    create_ui_element(game_, 0xe, 0, 0x235, 0x1a8, 0x3c, 0x19, t(5).c_str(), 1, 1);
    create_ui_element(game_, 0xf, 0, 0x1db, 0x1a8, 0x3c, 0x19, t(6).c_str(), 1, 1);
    create_ui_element(game_, 0x10, 0, 0x1d6, 0x10d, 0xaa, 0x10, t(7).c_str(), 0, 1);
    create_ui_element(game_, 0x11, 0, 0x1d6, 0x12f, 0xaa, 0x10, t(8).c_str(), 0, 1);
    create_ui_element(game_, 0x12, 0, 0x20a, 0x140, 0x76, 0x10, t(9).c_str(), 0, 1);
    create_ui_element(game_, 0x13, 0, 0x20a, 0x151, 0x76, 0x10, t(10).c_str(), 0, 1);
    create_ui_element(game_, 0x14, 0, 0x1db, 0x12a, 0x96, 0x19, t(0xb).c_str(), 1, 1);
    create_ui_element(game_, 0x15, 0, 0x1db, 0x14c, 0x96, 0x19, t(0xc).c_str(), 1, 1);
    create_ui_element(game_, 0x16, 0, 0x1db, 0x16e, 0x96, 0x19, t(0xd).c_str(), 1, 1);
    create_ui_element(game_, 0x17, 0, 0x1db, 400, 0x96, 0x19, t(0xe).c_str(), 1, 1);
    create_ui_element(game_, 0x18, 0, 0x235, 0x1a8, 0x3c, 0x19, t(0xf).c_str(), 1, 1);
    for (int i = 0; i < 4; i++) // the skills' "+"
        create_ui_element(game_, 0x19 + i, 0, 0x70, 0x142 + i * 0x10, 0x18, 10, t(0x10).c_str(), 1, 1);
    create_ui_element(game_, 0x1e, 0, 0x1db, 0x12a, 0x96, 0x19, t(0x11).c_str(), 1, 1);
    create_ui_element(game_, 0x1f, 0, 0x1db, 0x14c, 0x96, 0x19, t(0x12).c_str(), 1, 1);
    create_ui_element(game_, 0x20, 0, 0x1db, 0x16e, 0x96, 0x19, t(0x13).c_str(), 1, 1);
    create_ui_element(game_, 0x21, 0, 0x1db, 0x1a8, 0x3c, 0x19, t(0x14).c_str(), 1, 1);
    create_ui_element(game_, 0x22, 0, 0xc, 0x140, 0x56, 0xf, t(0x15).c_str(), 1, 1);
    create_ui_element(game_, 0x23, 0, 0xc, 0x150, 0x56, 0xf, t(0x16).c_str(), 1, 1);
    create_ui_element(game_, 0x24, 0, 0xc, 0x160, 0x56, 0xf, t(0x17).c_str(), 1, 1);
    create_ui_element(game_, 0x25, 0, 0xc, 0x170, 0x56, 0xf, t(0x18).c_str(), 1, 1);
}

void Spies::enter3()
{
    // SpyUI_Refresh (0x596050), each frame and after the reports' buttons: which of the
    // elements are on (HideUIElement clears the off flag, ShowUIElement sets it)
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const int player = I(kPlayer), sel = I(kSelected);
    disable_ui_element_range(game_, 1, 0xd);
    disable_ui_element_range(game_, 0x19, 0x1d);
    {
        const uint32_t r = spy_rec(sel, player);
        const int16_t st = m.at<int16_t>(r + kSpyState);
        if (sel < 1 || m.at<int32_t>(r + kSpySkillPoints) < 1 || (st != 1 && st != 2 && st != 3))
            disable_ui_element_range(game_, 0x19, 0x1c);
        else
            hide_ui_element_range(game_, 0x19, 0x1c);
    }
    if (!B(kOpened) || sel < 1)
        disable_ui_element_range(game_, 0x22, 0x26);
    else
        hide_ui_element_range(game_, 0x22, 0x26);
    const int mi = I(kOMission);
    if (I(kShownReport) == 0) {
        if (!B(kIsActive)) {
            if (state(sel) == 3)
                hide_ui_element(game_, 4);
            else
                show_ui_element(game_, 4);
            disable_ui_element_range(game_, 0xe, 0x13);
        } else {
            enable_ui_element(game_, 0xf, 0 < mi);
            hide_ui_element(game_, 0x10);
            const bool can_send = !(mi < 1 || (I(kOTarget) < 1 && B(kMHasEnemy + mission(mi))) ||
                                    get_empire_money(game_, player, 0) < static_cast<double>(I(kOCost)));
            enable_ui_element(game_, 0xe, can_send);
            enable_ui_element(game_, 0x11, 0 < mi && B(kMHasEnemy + mission(mi)));
            enable_ui_element(game_, 0x12, !(mi < 1 || I(kMTargetKind + mission(mi)) < 1 || (I(kOTarget) < 1 && mi != 1)));
            enable_ui_element(game_, 0x13, !(mi < 1 || I(kMTargetKind2 + mission(mi)) < 1 || I(kOTarget) < 1));
            if (mi < 1) {
                const int16_t st = state(sel);
                if (st < 1 || st == 3 || st == 4)
                    show_ui_element(game_, 3);
                else
                    hide_ui_element(game_, 3);
            } else {
                show_ui_element(game_, 3);
                show_ui_element(game_, 4);
            }
        }
        disable_ui_element_range(game_, 0x14, 0x18);
        disable_ui_element_range(game_, 0x1e, 0x20);
        show_ui_element(game_, 0x21);
        return;
    }
    disable_ui_element_range(game_, 1, 0x13);
    const int type = I(kShownReport);
    enable_ui_element(game_, 0x18, !(type == 2 || type == 3));
    enable_ui_element(game_, 0x21, reorder_offered());
    if (type == 2) {
        const int cost = hire_cost();
        const bool ok = ((static_cast<double>(cost) <= get_empire_money(game_, player, 0) || cost == 0) &&
                         I(kSpiesHired + static_cast<uint32_t>(player) * 4) < I(kSpyLimit + static_cast<uint32_t>(player) * 4)) ||
                        (!B(kNetwork) && I(kForcedSpyResult) == 3);
        enable_ui_element(game_, 0x1e, ok);
        hide_ui_element_range(game_, 0x1f, 0x20);
    } else {
        disable_ui_element_range(game_, 0x1e, 0x20);
    }
    if (type != 3) {
        disable_ui_element_range(game_, 0x14, 0x17);
        return;
    }
    hide_ui_element_range(game_, 0x14, 0x17);
}

// ---- the mouse ----

void Spies::frame()
{
    // ProcessSpyUIAction (0x594090): the hovered element's action (g_UI_HoverElement is
    // the element number); the pop-up lists open on a press and take the row under the
    // mouse on the release
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    const int start = I(kSelected);
    const int el = I(kHover);
    const bool pressed = B(kPressed) != 0, released = B(kReleased) != 0;
    const bool cheat_local = B(kCheatMode) && !B(kNetwork);
    const int mx = I(kMouseX), my = I(kMouseY);
    if (pressed)
        B(kMousePressedNeverRead) = 0;
    auto player = [&] { return I(kPlayer); };
    auto money = [&] { return get_empire_money(game_, player(), 0); };
    auto rank = [&] { return static_cast<int>(m.at<uint8_t>(spy_rec(I(kSelected), player()) + kSpyRank)); };
    auto listed_empire = [&](int e) {
        return B(kActive + static_cast<uint32_t>(e)) &&
               (B(kDiscovery + static_cast<uint32_t>(e + player() * 0x13)) || cheat_local) && e != player();
    };
    // after a report's button: the next report shown if the order is not being given
    auto next_report = [&](bool check_list) {
        I(kShownReport) = 0;
        if (I(kViewMode) == 7 && (!B(kIsActive) || I(kOMission) < 1) && (!check_list || !B(kMissionListOpen)) &&
            0 < I(kReportCount))
            show_report();
    };
    // ---- the buttons ----
    if (el == 1) { // a new order
        reset_order(true, true);
    } else {
        if (el == 2) // fire (no confirmation)
            sync_multiplayer_state(game_, 0x47, player(), {CommandArg(I(kSelected))});
        if (el == 4) // call back
            sync_multiplayer_state(game_, 0x48, player(), {CommandArg(I(kSelected))});
        if (el == 0xe) { // send
            // (PlayClickSound(0) on a press: no sound yet)
            if (I(kOMission) == 2) {
                if (I(kOTarget) == 7) {
                    tutorial_signal_event(game_, 0xf);
                    if (I(kOMission) == 0xd)
                        tutorial_signal_event(game_, 0x10);
                }
            } else if (I(kOMission) == 0xd) {
                tutorial_signal_event(game_, 0x10);
            }
            sync_multiplayer_state(game_, 0x49, player(),
                                   {CommandArg(I(kSelected)), CommandArg(I(kOMission)), CommandArg(I(kOTarget)),
                                    CommandArg(I(kOParam1)), CommandArg(I(kOParam2)), CommandArg(I(kODays))});
            B(kOSent) = 1;
            reset_order(false, false);
            I(kShownReport) = 0;
            if (I(kViewMode) == 7 && 0 < I(kReportCount))
                show_report();
        }
        if (el == 0xf) { // cancel the order
            I(kOMission) = 0;
            I(kOTarget) = 0;
            I(kShownReport) = 0;
            if (I(kViewMode) == 7 && !B(kMissionListOpen) && 0 < I(kReportCount))
                show_report();
        }
        // ---- the mission list ----
        if (el == 0x10) {
            if (!B(kMissionListOpen) && !pressed)
                goto end;
            if (!released) {
                I(kWidthChars) = 0x16;
                const auto offered = [&](int mi) {
                    return B(kMOffered + mission(mi)) && (B(kMMinRank + mission(mi)) <= rank() || cheat_local);
                };
                int n = 0;
                for (int mi = 1; mi <= 0x1a; mi++)
                    if (offered(mi))
                        n++;
                if (!B(kMissionListOpen)) {
                    I(kMenuX) = mx - 0x8c;
                    I(kMenuY) = my - (n * 0xd) / 2;
                }
                if (I(kMenuX) - 6 < 0)
                    I(kMenuX) = 6;
                if (I(kMenuY) - 2 < 0)
                    I(kMenuY) = 2;
                if (0x280 < I(kMenuX) + 0x88)
                    I(kMenuX) = 0x1f8;
                if (0x1e0 < n * 0xd + 2 + I(kMenuY))
                    I(kMenuY) = n * -0xd + 0x1de;
                I(kSelectedAction) = -1;
                int y = I(kMenuY);
                for (int mi = 1; mi <= 0x1a; mi++) {
                    if (!offered(mi))
                        continue;
                    if (I(kMenuX) <= mx && mx <= I(kMenuX) + 0x84 && y <= my && my < y + 0xd)
                        I(kSelectedAction) = mi;
                    y += 0xd;
                }
                B(kMissionListOpen) = 1;
                I(kHoverLocked) = 1;
            } else {
                int32_t& sel = I(kSelectedAction);
                if (0 < sel) {
                    const float cost = 0 < sel ? static_cast<float>(sel == 1 ? I(kTrainingLevelCost) : I(kMCost + mission(sel))) *
                                                     m.at<float>(kCostMult + static_cast<uint32_t>(B(kRace + static_cast<uint32_t>(player()))) * 4)
                                               : 0.0f;
                    if (I(kOnlySpyMission) < 1 || sel == I(kOnlySpyMission)) {
                        if (money() < static_cast<double>(cost)) {
                            sel = -1;
                            set_status_message(game_.text.get(7, 2, 1));
                        }
                        if (0 < sel) {
                            I(kOMission) = sel;
                            I(kOParam1) = 0;
                            I(kOParam2) = 0;
                            if (sel == 1)
                                I(kOParam1) = sel;
                            B(kOrderChanged) = 1;
                        }
                    } else {
                        sel = -1;
                    }
                }
                B(kMissionListOpen) = 0;
                if (sel < 1) {
                    I(kShownReport) = 0;
                    if (I(kViewMode) == 7 && (!B(kIsActive) || I(kOMission) < 1) && 0 < I(kReportCount))
                        show_report();
                }
            }
        }
        // ---- the fire confirmation ----
        if (el == 3) {
            if (B(kTutorialWait))
                goto end;
            if (!I(kFireConfirmOpen) && !pressed)
                goto end;
            if (!released) {
                if (!I(kFireConfirmOpen)) {
                    uint32_t w = 0;
                    for (int r = 0; r <= I(kFireLastRow); r++) {
                        const uint32_t len = static_cast<uint32_t>(game_.text.get(0x11, 6, r + 0x2b).size()); // g_Str_SpyFireConfirm
                        if (w <= len)
                            w = len;
                    }
                    I(kWidthChars) = static_cast<int32_t>(w);
                    I(kMenuX) = mx + (I(kWidthChars) * 3 + 6) * -2;
                    I(kMenuY) = my - 0xd;
                    I(kFireLastRow) = 2;
                }
                if (I(kMenuX) - 6 < 0)
                    I(kMenuX) = 6;
                if (I(kMenuY) - 2 < 0)
                    I(kMenuY) = 2;
                if (0x280 < I(kWidthChars) * 6 + 4 + I(kMenuX))
                    I(kMenuX) = (0x6a - I(kWidthChars)) * 6;
                if (0x1e0 < I(kFireLastRow) * 0xd + 2 + I(kMenuY))
                    I(kMenuY) = I(kFireLastRow) * -0xd + 0x1de;
                int hit = -1, y = I(kMenuY);
                for (int r = 1; r < 3; r++, y += 0xd)
                    if (I(kMenuX) <= mx && mx <= I(kMenuX) + I(kWidthChars) * 6 && y + 0xd <= my && my < y + 0x1a)
                        hit = r;
                I(kFireConfirmOpen) = 1;
                I(kHoverLocked) = 1;
                I(kSelectedAction) = hit;
            } else {
                if (I(kSelectedAction) == 1)
                    sync_multiplayer_state(game_, 0x47, player(), {CommandArg(I(kSelected))});
                I(kFireConfirmOpen) = 0;
            }
        }
        // ---- the empire list ----
        if (el == 0x11) {
            if (!B(kEmpireListOpen) && !pressed)
                goto end;
            if (!released) {
                I(kWidthChars) = 0x18;
                int n = 0;
                for (int e = 1; e < 9; e++)
                    if (listed_empire(e))
                        n++;
                if (!B(kEmpireListOpen)) {
                    I(kMenuX) = mx - 0x98;
                    I(kMenuY) = my - (n * 0xd) / 2;
                }
                if (I(kMenuX) - 6 < 0)
                    I(kMenuX) = 6;
                if (I(kMenuY) - 2 < 0)
                    I(kMenuY) = 2;
                if (0x280 < I(kMenuX) + 0x94)
                    I(kMenuX) = 0x1ec;
                if (0x1e0 < n * 0xd + 2 + I(kMenuY))
                    I(kMenuY) = n * -0xd + 0x1de;
                int hit = -1, y = I(kMenuY);
                for (int e = 1; e < 9; e++) {
                    if (!listed_empire(e))
                        continue;
                    if (I(kMenuX) <= mx && mx <= I(kMenuX) + 0x90 && y <= my && my < y + 0xd)
                        hit = e;
                    y += 0xd;
                }
                B(kEmpireListOpen) = 1;
                I(kHoverLocked) = 1;
                I(kSelectedAction) = hit;
            } else {
                const int sel = I(kSelectedAction);
                if (0 < sel && B(kRace + static_cast<uint32_t>(sel)) != 5) {
                    if (I(kMTargetKind + mission(I(kOMission))) == 1)
                        I(kOParam1) = 0;
                    B(kOrderChanged) = 1;
                    I(kOTarget) = sel;
                }
                B(kEmpireListOpen) = 0;
            }
        }
        // ---- the target lists ----
        if (el == 0x12 || el == 0x13) {
            if (I(kTargetListKind) < 1 && !pressed)
                goto reports;
            if (!released) {
                const int prev = I(kTargetListKind);
                int kind = I(kMTargetKind + mission(I(kOMission)));
                int n = 0;
                if (el == 0x13) {
                    kind = 2;
                    n = 0xc0;
                } else if (kind == 1) {
                    n = I(kMaxPlanets);
                } else if (kind == 2 || kind == 4) {
                    n = 0xc0;
                } else if (kind == 3) {
                    n = 0x18;
                } else if (kind == 5) {
                    n = 5;
                }
                I(kTargetListKind) = kind;
                I(kWidthChars) = 0x12;
                const int target = I(kOTarget);
                // an entry i of the list (0: none)
                const auto listed = [&](int i) {
                    switch (kind) {
                    case 1:
                        return m.at<uint8_t>(planet_rec(i) + kPlanetOwner) == target &&
                               (0 < m.at<int16_t>(planet_knowledge(i, player())) || cheat_local);
                    case 2:
                        return (B(research_knowledge(i, player(), target)) || cheat_local) && 0x50 < i && i < 0x91;
                    case 3: {
                        const int hull = m.at<int32_t>(chassis_hull(i));
                        return (B(research_knowledge(hull, player(), target)) || cheat_local) && m.at<int16_t>(chassis_kind(i)) == 1 &&
                               m.at<uint8_t>(chassis_small(i)) == 0;
                    }
                    case 4:
                        return (B(research_knowledge(i, player(), target)) || cheat_local) && B(item_status(i, player())) < 5;
                    case 5:
                        return true;
                    }
                    return false;
                };
                int count = 1;
                for (int i = 1; i <= n; i++)
                    if (listed(i))
                        count++;
                I(kMenuColumns) = (count + 0x1f) / 32;
                if (I(kMenuColumns) < 2)
                    I(kMenuColumns) = 1;
                I(kMenuRows) = (I(kMenuColumns) - 1 + count) / I(kMenuColumns);
                if (kind == 5)
                    I(kMenuRows)--;
                if (prev == 0) {
                    I(kMenuX) = mx + I(kMenuColumns) * -0x72 - 3;
                    I(kMenuY) = my - (I(kMenuRows) * 0xd) / 2;
                }
                if (I(kMenuX) - 6 < 0)
                    I(kMenuX) = 6;
                if (I(kMenuY) - 2 < 0)
                    I(kMenuY) = 2;
                if (0x280 < I(kMenuColumns) * 0x72 - 3 + I(kMenuX))
                    I(kMenuX) = I(kMenuColumns) * -0x72 + 0x283;
                if (0x1e0 < I(kMenuRows) * 0xd + 2 + I(kMenuY))
                    I(kMenuY) = I(kMenuRows) * -0xd + 0x1de;
                I(kSelectedAction) = -1;
                int pos = 0;
                const int rows = I(kMenuRows); // (0 rows: the original divides by zero)
                for (int i = 0; i <= n && rows != 0; i++) {
                    if (!((i == 0 && kind != 5) || (i != 0 && listed(i))))
                        continue;
                    const int cx = I(kMenuX) + (pos / rows) * 0x72, cy = I(kMenuY) + (pos % rows) * 0xd;
                    if (cx <= mx && mx <= I(kMenuX) + ((pos / rows) * 0x39 + 0x36) * 2 && cy <= my && my < cy + 0xd)
                        I(kSelectedAction) = i + 1;
                    pos++;
                }
                if (kind == 5)
                    I(kSelectedAction)--;
                I(kHoverLocked) = 1;
            } else {
                const int sel = I(kSelectedAction);
                const int kind = I(kTargetListKind);
                const int mi = I(kOMission);
                int c = I(kMCost + mission(mi));
                if (mi == 1)
                    c = I(kTrainingCost + static_cast<uint32_t>(sel) * 4);
                const int cost = ftol(static_cast<float>(c) *
                                      m.at<float>(kCostMult + static_cast<uint32_t>(B(kRace + static_cast<uint32_t>(player()))) * 4));
                if (kind != 5 || static_cast<double>(cost) <= money()) {
                    if (0 < sel) {
                        if (kind == 2) {
                            I(kOParam2) = sel - 1;
                        } else {
                            I(kOParam1) = sel - 1;
                            if (kind == 5)
                                I(kOParam1) = sel;
                        }
                        B(kOrderChanged) = 1;
                    }
                }
                I(kTargetListKind) = 0;
            }
        }
    reports:
        // ---- the reports' buttons ----
        if (0x13 < el && el < 0x19) {
            // (PlayClickSound(0) on a press: no sound yet)
            bool sent = false;
            if (el < 0x18) {
                // an enemy agent caught (report 3): 1 let go, 2 turn, 3 interrogate, 4 execute
                int k = el - 0x13;
                const int te = I(kRTargetEmpire), tg = I(kRTarget);
                if (k == 2 || k == 3) {
                    const int loyalty = m.at<uint8_t>(spy_rec(tg, te) + kSpyLoyalty);
                    const int r = game_.rng.draw(0, 1, loyalty + 3); // GetRandom (spy.cpp 0x30b)
                    if (r < 6 && m.at<uint8_t>(spy_rec(tg, te) + kSpyDoubleAgent) == 0) {
                        m.at<uint8_t>(kRType) = k == 2 ? 8 : 9;
                    } else if (game_.rng.draw(0, 1, 2) == 1) { // spy.cpp 0x310
                        k = 5;
                        m.at<uint8_t>(kRType) = 10;
                    } else {
                        k = 6;
                        m.at<uint8_t>(kRType) = 0xb;
                    }
                } else if (k == 1) {
                    m.at<uint8_t>(kRType) = 0xd;
                } else if (k == 4) {
                    m.at<uint8_t>(kRType) = 0xe;
                }
                I(kShownReport) = I(kRType) & 0xff;
                sent = true;
                sync_multiplayer_state(game_, 0x4a, player(), {CommandArg(k), CommandArg(te), CommandArg(tg)});
            }
            if (el >= 0x18 && I(kShownReport) != 3 && !sent) { // ok
                drop_report();
                next_report(true);
                enter3(); // SpyUI_Refresh
                B(kInUpdateLoop) = 1;
            }
            if (I(kShownReport) == 0)
                I(kSelected) = I(kSavedSlot);
        }
        if (0x18 < el && el < 0x1d) { // a skill raised
            // (PlayClickSound(2) on a press: no sound yet)
            sync_multiplayer_state(game_, 0x4c, player(), {CommandArg(I(kSelected)), CommandArg(el - 0x18)});
        }
        if (0x1d < el && el < 0x21) { // an agent for hire (report 2): 1 hire, 2 and 3 not
            sync_multiplayer_state(game_, 0x4b, player(), {CommandArg(el - 0x1d), CommandArg(I(kRSpy))});
            drop_report();
            next_report(true);
            enter3();
            B(kInUpdateLoop) = 1;
            if (I(kShownReport) == 0)
                I(kSelected) = I(kSavedSlot);
        }
        if (el == 0x21) { // the mission again
            const int mi = I(kRMission);
            int c = I(kMCost + mission(mi));
            if (mi == 1)
                c = I(kTrainingCost + static_cast<uint32_t>(I(kRTarget)) * 4);
            const int cost = ftol(static_cast<float>(c) *
                                  m.at<float>(kCostMult + static_cast<uint32_t>(B(kRace + static_cast<uint32_t>(player()))) * 4));
            if (money() < static_cast<double>(cost)) {
                set_status_message(game_.text.get(7, 2, 2));
            } else {
                int days = I(kMDays + mission(mi));
                if (mi == 1)
                    days = I(kTrainingDays + static_cast<uint32_t>(I(kRTarget)) * 4);
                sync_multiplayer_state(game_, 0x49, player(),
                                       {CommandArg(I(kSelected)), CommandArg(mi), CommandArg(I(kRTargetEmpire)),
                                        CommandArg(I(kRTarget)), CommandArg(I(kRTarget2)), CommandArg(days)});
                B(kOSent) = 1;
            }
            drop_report();
            next_report(true);
            enter3();
            B(kInUpdateLoop) = 1;
            if (I(kShownReport) == 0)
                I(kSelected) = I(kSavedSlot);
        }
    }
end:
    {
        // the selected agent kept on a slot with an agent; the order's days, cost and
        // chances worked out again when it changed
        const int slots = I(kSlotCount + static_cast<uint32_t>(player()) * 4);
        if (slots < I(kSelected))
            I(kSelected) = slots;
        if (I(kSelected) < 1)
            I(kSelected) = 1;
        if (state(I(kSelected)) == 0)
            reset_order(false, false);
        const int mi = I(kOMission);
        skip_empty_slots();
        const int sel = I(kSelected);
        bool worked_out = false;
        if (!B(kIsActive) || state(sel) == 1) {
            if (!B(kOrderChanged)) {
                worked_out = true;
            } else if (0 < I(kOMission) && (0 < I(kOTarget) || !B(kMHasEnemy + mission(I(kOMission))))) {
                I(kODays) = I(kMDays + mission(I(kOMission)));
                if (I(kOMission) == 1)
                    I(kODays) = I(kTrainingDays + static_cast<uint32_t>(I(kOParam1)) * 4);
                I(kOCost) = ftol(mission_cost(I(kOMission), I(kOParam1)));
                I(kOEvade) = estimate_spy_evade_chance(game_, player(), sel, mi, I(kOTarget), 1000, 0);
                I(kOSuccess) = get_spy_mission_chance(game_, player(), I(kSelected), I(kOMission), I(kOTarget));
                B(kOrderChanged) = 0;
                worked_out = true;
            }
        } else {
            B(kIsActive) = 0;
            I(kOMission) = 0;
            I(kOTarget) = 0;
            I(kOParam1) = 0;
            I(kOParam2) = 0;
            B(kMissionListOpen) = 0;
            B(kEmpireListOpen) = 0;
            I(kTargetListKind) = 0;
            I(kFireConfirmOpen) = 0;
        }
        if (!worked_out) {
            I(kOCost) = -1;
            I(kODays) = -1;
            I(kOEvade) = -1;
            I(kOSuccess) = -1;
            B(kOrderChanged) = 0;
        }
        if (I(kSelected) != start)
            enter3(); // SpyUI_Refresh
        const int now = I(kSelected);
        if (I(kViewMode) == 7 && (!B(kIsActive) || I(kOMission) < 1) && I(kShownReport) < 1 && !B(kMissionListOpen) &&
            I(kShownReport) == 0 && 0 < I(kReportCount)) {
            I(kShownReport) = I(kRType) & 0xff;
            I(kSelected) = I(kRSpy);
            I(kSavedSlot) = now;
        }
    }
}

// ---- the keys ----

void Spies::key(int vk, int, bool down)
{
    // SpyUI_HandleArrowKeys (0x593b40): right (0x27) the agent before, left (0x25) the
    // one after, while no report is shown; then off empty slots, up then down
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!built_)
        return;
    const int slots = I(kSlotCount + static_cast<uint32_t>(I(kPlayer)) * 4);
    int32_t& sel = I(kSelected);
    if (vk == 0x27) {
        if (down && 1 < sel && I(kShownReport) == 0) {
            int s = sel - 1;
            while (state(s) == 0 && 1 < s)
                s--;
            if (state(s) != 0)
                sel = s;
        }
    } else if (vk == 0x25 && down && sel < slots && I(kShownReport) == 0) {
        int s = sel + 1;
        while (state(s) == 0 && s <= slots)
            s++;
        if (state(s) != 0)
            sel = s;
    }
    skip_empty_slots();
}

// ---- the tick ----

void Spies::tick()
{
    // SpyUI_Tick (0x59ef80), every UI tick: the names' pulse, the panels' slide, the
    // lights' clock, the opening and closing, the face flip, the carousel's turning at
    // the screen's edges; then, whatever the view, the order's checks
    Memory& m = game_.mem;
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    double& angle = m.at<double>(kAngle);
    const bool opened = B(kOpened) != 0;
    const int player = I(kPlayer);
    if (I(kViewMode) == 7) {
        if (!B(kNamePulseRising)) {
            if (--I(kNamePulse) < 1) {
                B(kNamePulseRising) = 1;
                I(kNamePulse) = 0;
            }
        } else if (99 < ++I(kNamePulse)) {
            B(kNamePulseRising) = 0;
            I(kNamePulse) = 100;
        }
        if (B(kOpened) && F(kPanelSlide) < 100.0f)
            F(kPanelSlide) += 1.0f;
        F(kLightTime) = static_cast<float>(static_cast<double>(F(kLightTime)) + 0.0006);
        while (angle < 6.283)
            angle += 1.2566000000000002;
        while (12.566 <= angle)
            angle -= 1.2566000000000002;
        bool flip = true;
        if (B(kPlayOpening)) {
            float& of = F(kOpenFrame);
            if (!B(kClosing)) {
                if (!B(kOpened) && B(kSceneDrawn)) {
                    of += 0.33333334f;
                    if (50.0f < of)
                        of = 50.0f;
                }
            } else {
                of = static_cast<float>(static_cast<double>(of) - 0.6);
                if (of < 0.0f) {
                    of = 0.0f;
                    flip = false;
                }
            }
        }
        if (flip && 25.0f <= F(kOpenFrame) && ftol(F(kFaceFlip)) != 0x1e) {
            F(kFaceFlip) = static_cast<float>(static_cast<double>(F(kFaceFlip)) + 0.2);
            if (0x1d < ftol(F(kFaceFlip)))
                F(kFaceFlipBase) = F(kFaceFlipBase) == 0.0f ? static_cast<float>(3.1415) : 0.0f;
        }
        if (opened) {
            const int mx = I(kMouseX), my = I(kMouseY);
            float& speed = F(kSpeed);
            if (0x32 < my && my < 0xf0) {
                if (mx < 5 && -0.1f < speed)
                    speed = static_cast<float>(static_cast<double>(speed) - 0.006);
                if (0x27b < mx && static_cast<double>(speed) < 0.1)
                    speed = static_cast<float>(static_cast<double>(speed) + 0.006);
            }
            angle = static_cast<double>(speed / 5.0f + static_cast<float>(angle));
            if ((mx < 5 || 0x27b < mx) && 0x31 < my && my < 0xf1)
                I(kCentred) = rebuild_carousel();
            else
                speed = static_cast<float>(static_cast<double>(speed) * 0.92);
            while (angle < 6.283)
                angle += 6.283;
            while (12.566 <= angle)
                angle -= 6.283;
        }
    }
    // the order's checks
    if (state(I(kSelected)) == 0)
        reset_order(false, false);
    skip_empty_slots();
    const int sel = I(kSelected);
    if (!B(kIsActive)) {
        if (I(kShownReport) != 0 || I(kReportCount) != 0 || sel < 1 || state(sel) != 1 || B(kOSent))
            return;
        reset_order(true, true);
    }
    if (sel != 0 && state(sel) == 1) {
        if (B(kIsActive) && 0 < I(kOMission)) {
            const int t = I(kOTarget);
            if (0 < t && !B(kActive + static_cast<uint32_t>(t)))
                I(kOTarget) = 0;
            if (0 < I(kOMission) && 0 < I(kOTarget) && I(kMTargetKind + mission(I(kOMission))) == 1 &&
                m.at<uint8_t>(planet_rec(I(kOParam1)) + kPlanetOwner) != I(kOTarget))
                I(kOParam1) = 0;
        }
        return;
    }
    (void)player;
    reset_order(false, false);
}

} // namespace ig2::ui
