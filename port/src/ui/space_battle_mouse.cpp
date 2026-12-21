// The space battle screen's mouse: its UI elements (SpaceBattle_CreateUIElements), the
// clicks on them (SpaceBattleUI_HandleClicks) and the mouse in the battle's view
// (SpaceBattle_HandleMouse with SpaceBattle_UpdateHoverAndBox, SpaceBattle_ClickSelect,
// SpaceBattle_OrderAtCursor, SpaceBattle_StartHeightDrag, SpaceBattle_ToggleFocusCamera).
// The selection lives in the battle record (each object's +0x181, each defence's
// +0x89, the counts +0x15ac..+0x15c0), written by the screen as in the original; the
// orders go to the simulation as commands (SyncMultiplayerState). The click sounds
// (PlayClickSound) and the race's spoken answers (PlayRaceSpeech): no sound yet.
#include "ui/space_battle.h"

#include "ui/elements.h"
#include "ui/outbox.h"
#include "ui/device.h"
#include "ui/scene.h"
#include "ui/starmap.h"
#include "ui/text.h"
#include "ui/uiprim.h"

#include "core/buildings.h"
#include "core/designs.h"
#include "core/notify.h"
#include "core/game.h"
#include "core/memory.h"
#include "core/session.h"
#include "core/spacewar.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace ig2::ui {

namespace {

inline int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); } // __ftol: truncation

constexpr uint32_t kHoverId = 0x993e68;     // g_UI_HoverElementID
constexpr uint32_t kHoverLocked = 0xa03b6c; // g_UI_HoverLocked
constexpr uint32_t kMouseX = 0xa03b7c;      // g_LastMouseX
constexpr uint32_t kMouseY = 0xa03b78;      // g_LastMouseY
constexpr uint32_t kLeftPressed = 0xa03b3a;   // g_Mouse_LeftButtonPressed
constexpr uint32_t kRightPressed = 0xa03b88;  // g_Mouse_RightButtonPressed
constexpr uint32_t kLeftReleased = 0xa08924;  // g_Mouse_LeftButtonReleased
constexpr uint32_t kRightReleased = 0xa03b69; // g_Mouse_RightButtonReleased
constexpr uint32_t kAnyPressed = 0xa03b3b;    // g_Mouse_AnyButtonPressed
constexpr uint32_t kAnyReleased = 0xa03b50;   // g_Mouse_AnyButtonReleased
constexpr uint32_t kLeftDown = 0xa03b6a;      // g_Mouse_LeftButtonDown
constexpr uint32_t kRightDown = 0xa03b5d;     // g_Mouse_RightButtonDown
constexpr uint32_t kCursorMode = 0xa9a510;    // g_SpaceBattle_CursorMode
constexpr uint32_t kShift = 0x98fff4;         // g_Key_ShiftDown
constexpr uint32_t kCtrl = 0x992c70;          // g_Key_CtrlDown
constexpr uint32_t kPlayer = 0x6d2c68;        // g_Player_EmpireID
constexpr uint32_t kBattleIndex = 0xabb210;   // g_CurrentSpaceBattleIndex
constexpr uint32_t kCurrentBattle = 0x6f1490; // g_pCurrentSpaceBattleData
constexpr uint32_t kTypeMask = 0x704ea0;      // g_SpaceBattle_WeaponButton_TypeMask (0x24 apart)
constexpr uint32_t kPanelFade = 0x707e44;     // g_SpaceBattle_PanelFade
constexpr uint32_t kEditorMode = 0xad2564;    // g_SpaceBattle_EditorMode
constexpr float kHalfPi = 1.57075f;           // 0x3fc90e56

float bits_float(uint32_t u)
{
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

} // namespace

// SpaceBattle_CreateUIElements (0x56a440): 0x2e elements over the click mask 0x1f;
// elements 2..0x23 start disabled (ShowUIElement sets flag 0x40).
void SpaceBattle::enter2()
{
    Memory& m = game_.mem;
    m.at<int32_t>(0xa03b84) = 0x2e; // g_UI_ElementCount
    m.at<int32_t>(0xa03b70) = 0x1f; // g_UI_MaskResource
    const auto T = [&](int n) { return game_.text.get(0xb, 2, n); };
    const auto S = [&](uint32_t a) { return mem_cstr(m, a, 0x40); };
    create_ui_element(game_, 1, 0, 0x112, 0x184, 0x5e, 0x43, T(1).c_str(), 0, 1);
    create_ui_element(game_, 2, 0, 4, 0x18, 0x97, 0x3f, T(2).c_str(), 1, 1);
    for (int i = 0; i < 10; i++) // the weapon buttons (s_Lasers 0x704e80, 0x24 apart)
        create_ui_element(game_, 3 + i, 0, 0, 0, 0x28, 0x28, S(0x704e80 + static_cast<uint32_t>(i) * 0x24).c_str(), 1, 1);
    create_ui_element(game_, 0xd, 0, 0, 0, 0, 0, S(0xabb230).c_str(), 0, 1);
    create_ui_element(game_, 0xe, 0, 0, 0, 0x50, 0x20, S(0x6fb63c).c_str(), 1, 1); // View ship
    const uint32_t names[] = {0x6fb648, 0x6fb650, 0x6fb65c, 0x6fb664, 0x6fb674, 0x6fb684, 0x6fb690, 0x6fb69c, 0x6fb6a4};
    for (int i = 0; i < 9; i++) // Normal .. pr Sp 2
        create_ui_element(game_, 0xf + i, 0, 0, 0, 0, 0, S(names[i]).c_str(), 1, 1);
    create_ui_element(game_, 0x18, 0, 0, 0, 0xa7, 0xdc, T(3).c_str(), 0, 1);
    create_ui_element(game_, 0x19, 0, 0x32, 0x1cd, 0x71, 9, T(4).c_str(), 0, 1);
    create_ui_element(game_, 0x1a, 0, 0, 0, 0, 0, S(0x6fb6ac).c_str(), 1, 1);      // Group size
    create_ui_element(game_, 0x1b, 0, 0, 0, 0xa0, 0x12, S(0x6fb6b8).c_str(), 1, 1); // Target type
    create_ui_element(game_, 0x1c, 0, 0, 0, 0xa0, 0x12, S(0x6fb6c4).c_str(), 1, 1); // Priority
    create_ui_element(game_, 0x1d, 0, 0, 0, 0, 0, S(0x6fb6d0).c_str(), 1, 1);       // Close
    create_ui_element(game_, 0x1e, 0, 0, 0, 0xb0, 0x6b, S(0x6fb6d8).c_str(), 0, 1); // Fighter window
    create_ui_element(game_, 0x1f, 0, 4, 0x135, 0x4a, 0x13, S(0x6fb6e8).c_str(), 1, 1);    // Fire range
    create_ui_element(game_, 0x20, 0, 0x52, 0x135, 0x4a, 0x13, S(0x6fb6f4).c_str(), 1, 1); // Overview
    create_ui_element(game_, 0x21, 0, 4, 0x14b, 0x4a, 0x13, S(0x6fb700).c_str(), 1, 1);    // Damage bars
    create_ui_element(game_, 0x22, 0, 0x52, 0x14b, 0x4a, 0x13, S(0x6fb70c).c_str(), 1, 1); // Auto battle
    create_ui_element(game_, 0x23, 0, 4, 0x165, 99, 99, S(0x6fb718).c_str(), 1, 1);        // Radar
    create_ui_element(game_, 0x24, 0, 0, 0x1a8, 0xa6, 0x38, T(5).c_str(), 0, 1);
    create_ui_element(game_, 0x25, 0, 0, 0, 0, 0, S(0x6fb720).c_str(), 0, 1); // Rotate 1..3
    create_ui_element(game_, 0x26, 0, 0, 0, 0, 0, S(0x6fb72c).c_str(), 0, 1);
    create_ui_element(game_, 0x27, 0, 0, 0, 0, 0, S(0x6fb738).c_str(), 1, 1);
    // the camera pad: mask values 0xf..0x12 over the battle's area, 0xb and 0xc
    create_ui_element(game_, 0x28, 0xf, 0, 0x14, 0x280, 0x1b8, T(6).c_str(), 1, 1);
    create_ui_element(game_, 0x29, 0x10, 0, 0x14, 0x280, 0x1b8, T(7).c_str(), 0, 1);
    create_ui_element(game_, 0x2a, 0x11, 0, 0x14, 0x280, 0x1b8, T(8).c_str(), 0, 1);
    create_ui_element(game_, 0x2b, 0x12, 0, 0x14, 0x280, 0x1b8, T(9).c_str(), 1, 1);
    create_ui_element(game_, 0x2c, 0xb, 0xd4, 0x179, 0x28, 0x20, T(10).c_str(), 0, 1);
    create_ui_element(game_, 0x2d, 0xc, 0xd4, 0x179, 0x28, 0x20, T(11).c_str(), 0, 1);
    create_ui_element(game_, 0x2e, 0, 0, 0, 0x280, 0x1e0, S(0xabb234).c_str(), 0, 1); // the battle's view
    for (int i = 2; i < 0x24; i++)
        show_ui_element(game_, i);
}

// SpaceBattleUI_Frame (0x56a300): in the battle view, SpaceBattleUI_HandleClicks for
// each of the ten battles (each made current in turn); the current one put back.
void SpaceBattle::frame()
{
    Memory& m = game_.mem;
    const int32_t index = m.at<int32_t>(kBattleIndex);
    if (m.at<int32_t>(0x99c008) == 0xb) { // g_CurrentViewMode
        for (int i = 0; i < 10; i++) {
            const uint32_t b = 0xa9e6c8 + static_cast<uint32_t>(i) * 0x2dec;
            m.at<uint32_t>(kCurrentBattle) = b;
            m.at<int32_t>(kBattleIndex) = i;
            handle_clicks(b);
        }
        m.at<uint32_t>(kCurrentBattle) = 0xa9e6c8 + static_cast<uint32_t>(index) * 0x2dec;
    }
    m.at<int32_t>(kBattleIndex) = index;
}

void SpaceBattle::clear_selection(uint32_t b)
{
    // (the original's inlined clear: every object's +0x181, every defence's +0x89, the
    // counts, the last selected -1)
    Memory& m = game_.mem;
    for (int k = 0; k < m.at<int32_t>(b + 0xc28); k++)
        m.at<uint8_t>(m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600 + 0x181) = 0;
    for (int k = 0; k < m.at<int32_t>(b + 0xc90); k++)
        m.at<uint8_t>(m.at<uint32_t>(b + 0xc94) + static_cast<uint32_t>(k) * 0xa8 + 0x89) = 0;
    for (uint32_t f : {0x15ac, 0x15b0, 0x15b4, 0x15c0, 0x15bc})
        m.at<int32_t>(b + f) = 0;
    m.at<int32_t>(b + 0x15b8) = -1;
}

// SpaceBattleUI_HandleClicks (0x588510), thiscall on the battle: only a battle running
// (+0x1f7e). The mouse's buttons and place into the battle (+0x1d28.. and +0x1d48),
// the minimap (element 1: the camera's look point), the battle's view (element 0x2e),
// the camera pad (0x28..0x2d), and the panels' elements (their bases +0x1e3c, +0x1e88,
// +0x1ed4: the fighters' slider and switches, the weapon buttons, retreat).
void SpaceBattle::handle_clicks(uint32_t b)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (!B(b + 0x1f7e))
        return;
    if (B(kLeftReleased)) {
        B(b + 0x1d2f) = 1;
        B(b + 0x1d2a) = 0;
    }
    if (B(kRightReleased)) {
        B(b + 0x1d2d) = 1;
        B(b + 0x1d28) = 0;
    }
    const int mx = I(kMouseX), my = I(kMouseY);
    int hover = I(kHoverId);
    I(b + 0x1d48) = mx;
    I(b + 0x1d50) = my;
    const uint32_t cur = m.at<uint32_t>(kCurrentBattle);
    if (hover == 0x1f) {
        // the minimap: the look point under the mouse, turned by the camera's turn
        const float cx = static_cast<float>(mx - 0x141);
        const float cy = static_cast<float>(my - 0x1a5);
        const double turn = static_cast<double>(F(cur + 0xc7c));
        const float s = static_cast<float>(std::sin(turn));
        const float c = static_cast<float>(std::cos(turn));
        const float u = c * cx + s * cy;
        const float v = c * cy - s * cx;
        F(b + 0xc70) = -(u / (94.0f / (F(b + 0x820) - F(b + 0x81c))));
        F(b + 0xc74) = v / (67.0f / (F(b + 0x828) - F(b + 0x824)));
        hover = I(kHoverId);
        if (B(kLeftPressed) || B(kRightPressed))
            B(kHoverLocked) = 1;
    }
    const bool any_released = B(kAnyReleased) != 0;
    if (hover == 0x4c) {
        if (B(kLeftPressed)) {
            B(b + 0x1d2e) = 1;
            B(b + 0x1d2a) = 1;
            B(kHoverLocked) = 1;
        }
        if (B(kRightPressed)) {
            B(b + 0x1d2c) = 1;
            B(b + 0x1d28) = 1;
            B(kHoverLocked) = 1;
        }
    } else {
        // the camera pad: g_CameraPad_Glow / GlowState / GlowPart light its part
        const auto glow = [&](int part) {
            I(0xb82228) = 0;
            I(0xb8222c) = 1;
            I(0xb82230) = part;
        };
        const auto overview = [&](uint32_t tilt) { // 0x46 (from above) and 0x49 (at an angle)
            // PlayClickSound(0)
            if (!B(b + 0x1d8e)) {
                I(b + 0x1fe4) = 0x28;
                F(b + 0x1f98) = 0;
                m.at<uint32_t>(b + 0x1f9c) = tilt;
                F(b + 0x1fa4) = 0;
                F(b + 0x1fa8) = 0;
                F(b + 0x1fac) = 0;
                B(b + 0x1ddc) = 0;
                F(b + 0x1fa0) = F(cur + 0x1fd8) * 200.0f;
                start_camera_glide();
                B(b + 0x1d8d) = 0;
                B(b + 0x1d8c) = 0;
            }
        };
        if (hover == 0x46) {
            overview(0xbfc7c6a8); // -1.56075
            glow(4);
            hover = I(kHoverId);
        }
        if (hover == 0x47) {
            if (any_released)
                goto panels;
            if (B(kAnyPressed)) {
                // PlayClickSound(0)
                hover = I(kHoverId);
            }
            if (B(kLeftDown))
                F(b + 0xc80) = F(b + 0xc80) - 0.1f;
            if (B(kRightDown))
                F(b + 0xc80) = F(b + 0xc80) + 0.1f;
            B(kHoverLocked) = 1;
            glow(5);
        }
        if (hover == 0x48) {
            if (any_released)
                goto panels;
            if (B(kAnyPressed)) {
                // PlayClickSound(0)
                hover = I(kHoverId);
            }
            if (B(kLeftDown))
                F(b + 0xc80) = F(b + 0xc80) + 0.1f;
            if (B(kRightDown))
                F(b + 0xc80) = F(b + 0xc80) - 0.1f;
            glow(2);
            B(kHoverLocked) = 1;
        }
        if (hover == 0x49) {
            // (the original writes +0x1fe4 of the current battle here, not of this one)
            if (!B(b + 0x1d8e)) {
                F(b + 0x1f98) = 0;
                m.at<uint32_t>(b + 0x1f9c) = 0xbf4ccccd; // -0.8
                I(cur + 0x1fe4) = 0x28;
                F(b + 0x1fa4) = 0;
                F(b + 0x1fa8) = 0;
                F(b + 0x1fac) = 0;
                B(b + 0x1ddc) = 0;
                F(b + 0x1fa0) = F(cur + 0x1fd8) * 200.0f;
                start_camera_glide();
                B(b + 0x1d8d) = 0;
                B(b + 0x1d8c) = 0;
            }
            glow(1);
            hover = I(kHoverId);
        }
        if (hover == 0x4a) {
            if (any_released) {
                F(b + 0x1df0) = 0;
                goto panels;
            }
            if (B(kAnyPressed)) {
                // PlayClickSound(0)
                hover = I(kHoverId);
            }
            F(b + 0x1df0) = B(kLeftDown) ? 1.0f : -1.0f; // the zoom's speed
            glow(0);
            B(kHoverLocked) = 1;
        }
        if (hover == 0x4b) {
            if (any_released)
                goto panels;
            if (B(kAnyPressed)) {
                // PlayClickSound(0)
                hover = I(kHoverId);
            }
            F(b + 0xc84) = B(kLeftDown) ? F(b + 0xc84) + 0.0314159f : F(b + 0xc84) - 0.0314159f;
            if (F(b + 0xc84) < -1.56075f)
                m.at<uint32_t>(b + 0xc84) = 0xbfc7c6a8;
            if (-0.2f < F(b + 0xc84))
                m.at<uint32_t>(b + 0xc84) = 0xbe4ccccd;
            B(kHoverLocked) = 1;
            glow(3);
        }
        if (hover == 0x42 && !B(kAnyReleased)) {
            toggle_focus_camera(b);
            hover = I(kHoverId);
        }
    }
panels:
    {
        const bool released = B(kAnyReleased) != 0;
        const int f1 = I(b + 0x1e3c);
        if (hover < f1 + 0x1e || f1 + 0x28 < hover) {
            const int f2 = I(b + 0x1e88);
            if (hover < f2 + 0x1e || f2 + 0x28 < hover) {
                const int f3 = I(b + 0x1ed4);
                if (f3 + 0x1e <= hover && hover <= f3 + 0x28 && !B(kAnyReleased)) {
                    // the weapon buttons' panel
                    const int k = hover - f3 - 0x1e;
                    if (!B(kLeftDown)) {
                        if (!B(b + 0x2dd5) && k < 9 && I(b + 0x1f88) != 4) {
                            if (k != I(b + 0x1f8c)) {
                                I(b + 0x1f8c) = k;
                                I(b + 0x1f90) = -1;
                                I(b + 0x1f88) = 0;
                                I(kCursorMode) = 4;
                                return;
                            }
                            I(b + 0x1f8c) = -1;
                            I(b + 0x1f90) = -1;
                            I(kCursorMode) = 0;
                            I(b + 0x1f88) = 0;
                        }
                    } else {
                        if (B(b + 0x2dd5)) { // choosing a formation
                            if (k == 9) {
                                B(b + 0x2dd6) = 1;
                                set_game_speed(game_, 1, false);
                                set_game_paused(game_, false, false);
                                return;
                            }
                            I(b + 0x2dd8) = k;
                            return;
                        }
                        if (k == 9) {
                            m.at<uint8_t>(0xabe5fc) = 1; // g_SpaceBattle_RetreatConfirmOpen
                            return;
                        }
                        const int kind = I(b + 11000 + static_cast<uint32_t>(k) * 4);
                        if (-1 < kind) {
                            // the weapon types' mask: 7 (all but the button's) or the button's
                            int32_t and_mask, or_mask;
                            if (kind == 7) {
                                or_mask = 0;
                                and_mask = ~I(kTypeMask + static_cast<uint32_t>(k) * 0x24);
                            } else {
                                and_mask = -1;
                                or_mask = I(kTypeMask + static_cast<uint32_t>(k) * 0x24);
                            }
                            for (int32_t o = 0; o < I(b + 0xc28); o++) {
                                const uint32_t p = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(o) * 600;
                                if (B(p) && B(p + 0x181) && I(p + 0x14) == I(b + 0xc3c) && (and_mask != -1 || or_mask != 0))
                                    sync_multiplayer_state(game_, 0x44f, I(kPlayer),
                                                           {o, and_mask, or_mask, I(kBattleIndex)});
                            }
                            return;
                        }
                    }
                }
            } else {
                if (hover == f2 + 0x1e) {
                    toggle_focus_camera(b);
                    hover = I(kHoverId);
                }
                if (hover == I(b + 0x1e88) + 0x28) {
                    if (B(kAnyReleased)) {
                        B(b + 0x1e54) = 0;
                        return;
                    }
                    if (!B(b + 0x1e54)) { // the unit panel's drag
                        I(b + 0x1e78) = I(b + 0x1d48);
                        B(b + 0x1e54) = 1;
                        I(b + 0x1e7c) = I(b + 0x1d50);
                        I(b + 0x1e80) = I(b + 0x1e60);
                        I(b + 0x1e84) = I(b + 0x1e64);
                        B(kHoverLocked) = 1;
                        return;
                    }
                }
            }
        } else {
            // the fighters' panel
            if (hover == f1 + 0x1e && !B(kAnyReleased)) {
                B(kHoverLocked) = 1;
                int32_t& slider = I(0xad14e8); // g_SpaceBattle_FighterAttackSlider
                slider = ((I(b + 0x1d48) - 0x32) * 100) / 0x71;
                if (slider < 0x65) {
                    if (slider < 0)
                        slider = 0;
                } else {
                    slider = 100;
                }
            }
            if (hover == f1 + 0x1f && !B(kAnyReleased) && ++I(b + 0x44) > 2)
                I(b + 0x44) = 0;
            if (hover == f1 + 0x20 && !released && ++I(b + 0x48) > 2)
                I(b + 0x48) = 0;
            if (hover == f1 + 0x21 && !released) {
                for (int o = 0; o < I(b + 0xc28); o++) {
                    const uint32_t p = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(o) * 600;
                    if (B(p) && B(p + 0x181) && I(p + 0x14) != I(b + 0xc3c)) {
                        int v = I(p + 0x1a0) + 1;
                        if (4 < v)
                            v = 0;
                        I(p + 0x1a0) = v;
                    }
                }
            }
            if (hover == f1 + 0x22 && !B(kAnyReleased)) {
                const bool on = B(b + 0x1e06) != 0;
                B(b + 0x1e05) = on;
                B(b + 0x1e04) = !on;
                B(b + 0x1e06) = !on;
                I(b + 0x1e24) = I(b + 0x1de0);
                return;
            }
        }
    }
}

void SpaceBattle::screen_to_world(float x, float y, float plane_x, float out[3]) const
{
    // Camera_ScreenToWorld (0x4fca40): two points of the eye's ray through the screen
    // point (at depths 1 and 10; the point in screen pixels: (W - 1) x / 639,
    // (H - 1) y / 479), the ray met with the plane x = plane_x. Any step in x above
    // -0.01 (a ray going away from the plane too) becomes -0.01, as in the original.
    const float px = static_cast<float>(scene_.dev().width() - 1) * x / 639.0f - scene_.half_w;
    const float py = static_cast<float>(scene_.dev().height() - 1) * y / 479.0f - scene_.half_h;
    const auto world = [&](float depth, float w[3]) {
        const float v[3] = {px * depth / scene_.focal - scene_.view_origin[0], py * depth / scene_.focal - scene_.view_origin[1],
                            -depth - scene_.view_origin[2]};
        const float* R = scene_.view_rot;
        for (int i = 0; i < 3; i++)
            w[i] = R[0 * 3 + i] * v[0] + R[1 * 3 + i] * v[1] + R[2 * 3 + i] * v[2];
    };
    float a[3], c[3];
    world(1.0f, a);
    world(10.0f, c);
    // (the port's world x points the other way from the original's, as on the
    // starmap (Starmap::screen_to_world): the guard is applied in the original's
    // frame, x mirrored)
    float dx = -(c[0] - a[0]);
    if (-0.01f < dx)
        dx = bits_float(0xbc23d70a); // -0.01
    const float f = dx / (-plane_x - -a[0]);
    out[0] = plane_x;
    out[1] = (c[1] - a[1]) / f + a[1];
    out[2] = (c[2] - a[2]) / f + a[2];
}

// SpaceBattle_HandleMouse (0x58c0a0), thiscall on the battle, after the scene's
// render: the mouse's point on the battle's plane (+0x1d34: inside the battle's box),
// the presses' places (+0x1d38 left, +0x1d40 right), then by the drag state
// (+0x1d32 box selecting, +0x1d31 height drag, +0x1d30 turning, +0x1d33 a click used):
// a box ends, a height drag ends with an order, a right click orders (OrderAtCursor),
// a left click selects (ClickSelect), a held right button turns the camera, a held left
// button starts a box (more than 5 pixels) or, on own selected ships, a height drag.
// The turning moves +0xc80 / +0xc84 by the mouse's step; SpaceBattle_UpdateHoverAndBox.
void SpaceBattle::handle_mouse(uint32_t b)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    // (the battle editor's selection of the first live object: the editor is not ported)
    float w[3];
    screen_to_world(static_cast<float>(I(b + 0x1d48)), static_cast<float>(I(b + 0x1d50)),
                    F(b + 0x1fd8) * F(b + 0x844) + F(b + 0x1fb4), w);
    B(b + 0x1d34) = !(w[1] <= F(b + 0x81c) || F(b + 0x820) <= w[1] || w[2] <= F(b + 0x824) || F(b + 0x828) <= w[2]);
    const bool left_press = B(b + 0x1d2e) != 0;
    const bool right_press = B(b + 0x1d2c) != 0;
    if (left_press) {
        I(b + 0x1d38) = I(0xa03b44); // g_Mouse_LeftPressX / Y
        I(b + 0x1d3c) = I(0xa03b3c);
        I(b + 0x1d58) = 0;
    }
    if (right_press) {
        I(b + 0x1d5c) = 0;
        I(b + 0x1d40) = I(0xa03b60); // g_Mouse_RightPressX / Y
        I(b + 0x1d44) = I(0xa03b64);
    }
    const int mode = I(kCursorMode);
    const auto far = [](int d) { return 5 < std::abs(d); };
    if (B(b + 0x1d32)) {
        if (!B(b + 0x1d2f)) {
            if (right_press) {
                // the right button during a box: the selection before it back
                clear_selection(b);
                for (int k = 0; k < I(b + 0xc28); k++) {
                    const uint8_t s = B(b + 0x1ca8 + static_cast<uint32_t>(k));
                    B(m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600 + 0x181) = s;
                    if (s) {
                        I(b + 0x15b8) = k;
                        I(b + 0x15bc) = 1;
                        I(b + 0x15ac)++;
                        I(b + 0x15b0)++;
                        I(b + 0x15c0)++;
                    }
                }
                for (int k = 0; k < I(b + 0xc90); k++) {
                    const uint32_t d = m.at<uint32_t>(b + 0xc94) + static_cast<uint32_t>(k) * 0xa8;
                    B(d + 0x89) = B(d + 0x8b);
                    if (B(d + 0x8b)) {
                        I(b + 0x15b8) = k;
                        I(b + 0x15bc) = 2;
                        I(b + 0x15ac)++;
                        I(b + 0x15b4)++;
                        I(b + 0x15c0)++;
                    }
                }
                B(b + 0x1d32) = 0;
                B(b + 0x1d33) = 1;
                B(b + 0x1d30) = 1;
            }
        } else {
            B(b + 0x1d32) = 0;
            if (mode == 4) {
                I(kCursorMode) = I(b + 0x1f88);
                I(b + 0x1f88) = 0;
                I(b + 0x1f8c) = -1;
                I(b + 0x1f90) = -1;
            }
        }
    } else if (B(b + 0x1d31)) {
        if (!B(b + 0x1d2d)) {
            if (left_press) {
                B(b + 0x1d31) = 0;
                B(b + 0x1d33) = 1;
                B(b + 0x1d30) = 1;
            }
        } else {
            order_at_cursor(b);
            B(b + 0x1d31) = 0;
        }
    } else if (B(b + 0x1d30)) {
        if (!B(b + 0x1d2a)) {
            if (B(b + 0x1d28))
                goto turn;
            B(b + 0x1d30) = 0;
        }
    } else if (B(b + 0x1d2d)) {
        order_at_cursor(b);
    } else if (!B(b + 0x1d33)) {
        if (B(b + 0x1d2f) && !B(b + 0x1d28)) {
            click_select(b);
        } else if (left_press && B(b + 0x1d28)) {
            B(b + 0x1d30) = 1;
        } else if (right_press && B(b + 0x1d2a)) {
            B(b + 0x1d30) = 1;
        } else if (!B(b + 0x1d2a) && B(b + 0x1d28) && I(b + 0x15c0) != 0 && I(b + 0x1d20) == -1) {
            // the right button held on empty space with own ships selected: a height
            // drag once it moves 5 pixels, when one of them has its model shown
            bool any = false;
            for (int k = 0; k < I(b + 0xc28); k++) {
                const uint32_t p = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
                if (B(p) && I(p + 0x14) != 0 && B(p + 0x181) && I(p + 0x14) == I(b + 0xc3c) &&
                    0.01f < F(m.at<uint32_t>(p + 0x214) + 0x14))
                    any = true;
            }
            if (far(I(b + 0x1d44) - I(b + 0x1d50)) && any)
                start_height_drag(b);
        } else if (B(b + 0x1d2a) && (far(I(b + 0x1d3c) - I(b + 0x1d50)) || far(I(b + 0x1d38) - I(b + 0x1d48))) &&
                   !B(b + 0x1d8e)) {
            // the left button dragged: a box, the selection kept to restore
            B(b + 0x1d32) = 1;
            for (int k = 0; k < I(b + 0xc28); k++)
                B(b + 0x1ca8 + static_cast<uint32_t>(k)) = B(m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600 + 0x181);
            for (int k = 0; k < I(b + 0xc90); k++) {
                const uint32_t d = m.at<uint32_t>(b + 0xc94) + static_cast<uint32_t>(k) * 0xa8;
                B(d + 0x8b) = B(d + 0x89);
            }
        }
    }
    if (!B(b + 0x1d28) && !B(b + 0x1d2a))
        B(b + 0x1d33) = 0;
turn:
    if (!B(b + 0x1d8e) && B(b + 0x1d30)) {
        F(b + 0xc80) = F(b + 0xc80) - static_cast<float>(I(b + 0x1d4c) - I(b + 0x1d48)) / 100.0f;
        const float t = F(b + 0xc84) - static_cast<float>(I(b + 0x1d54) - I(b + 0x1d50)) / 200.0f;
        F(b + 0xc84) = t;
        if (t < -1.56075f)
            m.at<uint32_t>(b + 0xc84) = 0xbfc7c6a8;
        if (-0.2f < F(b + 0xc84))
            m.at<uint32_t>(b + 0xc84) = 0xbe4ccccd;
    }
    update_hover_and_box(b);
    I(b + 0x1d4c) = I(b + 0x1d48);
    I(b + 0x1d54) = I(b + 0x1d50);
    B(b + 0x1d2e) = 0;
    B(b + 0x1d2f) = 0;
    B(b + 0x1d2c) = 0;
    B(b + 0x1d2d) = 0;
}

bool SpaceBattle::object_screen_place(uint32_t b, int k, float out[3]) const
{
    // GetObjectProperties on the object's model (+0x34): its drawn place, in view
    // space; WorldToScreen (screen pixels), out[2] the view's z
    (void)b;
    const auto idx = static_cast<std::size_t>(k);
    if (idx >= objects_.size() || !objects_[idx])
        return false;
    const float* p = objects_[idx]->drawn;
    out[2] = p[2];
    const float f = -(scene_.focal / p[2]);
    out[0] = f * p[0] + scene_.half_w;
    out[1] = f * p[1] + scene_.half_h;
    return true;
}

void SpaceBattle::defence_screen_place(uint32_t d, float out[3]) const
{
    // Camera_WorldToScreen (0x4fcf80) on the defence's place (+0)
    const Memory& m = game_.mem;
    const float p[3] = {m.at<float>(d), m.at<float>(d + 4), m.at<float>(d + 8)};
    float v[3];
    scene_.to_view(p, v);
    out[2] = v[2];
    const float f = -(scene_.focal / v[2]);
    out[0] = f * v[0] + scene_.half_w;
    out[1] = f * v[1] + scene_.half_h;
}

// SpaceBattle_UpdateHoverAndBox (0x58b560), thiscall on the battle. While a box is
// dragged (+0x1d32): the box drawn (four lines, colour 7), the selection made again
// from it (with shift, the one before the box kept): own shown ships and own defences
// whose screen place is inside. Otherwise: the object under the mouse (+0x1d20, its
// kind +0x1d24: 1 a ship within its size on screen, at least 10 pixels, 2 a defence
// within 10), and the cursor's mode from it (2 select, 3 attack).
void SpaceBattle::update_hover_and_box(uint32_t b)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const float W1 = static_cast<float>(scene_.dev().width() - 1);
    const float H1 = static_cast<float>(scene_.dev().height() - 1);
    I(b + 0x1d24) = 0;
    if ((B(b + 0x1d31) || B(b + 0x1d30)) && !B(b + 0x1d32))
        return;
    if (B(b + 0x1d32)) {
        int x0 = I(b + 0x1d38), x1 = I(b + 0x1d48), y0 = I(b + 0x1d3c), y1 = I(b + 0x1d50);
        I(kCursorMode) = 0;
        int right = x0, left = x1; // (local_bc, local_b4)
        if (x0 < x1) {
            right = x1;
            left = x0;
        }
        int bottom = y0, top = y1;
        if (y0 < y1) {
            bottom = y1;
            top = y0;
        }
        const int vl = I(0x993a30), vr = I(0x993a2c), vt = I(0x993a60), vb = I(0x993a5c); // g_Viewport_*
        right = std::min(std::max(right, vl), vr);
        left = std::min(std::max(left, vl), vr);
        bottom = std::min(std::max(bottom, vt), vb);
        top = std::min(std::max(top, vt), vb);
        draw_line_table(right, bottom, left, bottom, 7, 0xff);
        draw_line_table(right, bottom, right, top, 7, 0xff);
        draw_line_table(left, top, right, top, 7, 0xff);
        draw_line_table(left, top, left, bottom, 7, 0xff);
        const int n = I(b + 0xc28);
        std::vector<uint8_t> before(static_cast<std::size_t>(std::max(n, 0)));
        for (int k = 0; k < n; k++)
            before[static_cast<std::size_t>(k)] = B(m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600 + 0x181);
        clear_selection(b);
        const int nd = I(b + 0xc90);
        if (B(kShift)) {
            for (int k = 0; k < n; k++) {
                const uint32_t p = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
                if (B(b + 0x1ca8 + static_cast<uint32_t>(k)) && I(p + 0x14) == I(b + 0xc3c)) {
                    B(p + 0x181) = 1;
                    I(b + 0x15b8) = k;
                    I(b + 0x15ac)++;
                    I(b + 0x15bc) = 1;
                    I(b + 0x15b0)++;
                    I(b + 0x15c0)++;
                }
            }
            if (I(b + 0xc8c) == I(b + 0xc3c))
                for (int k = 0; k < nd; k++) {
                    // (the original counts every defence, kept or not)
                    const uint32_t d = m.at<uint32_t>(b + 0xc94) + static_cast<uint32_t>(k) * 0xa8;
                    if (B(d + 0x8b))
                        B(d + 0x89) = 1;
                    I(b + 0x15ac)++;
                    I(b + 0x15b4)++;
                    I(b + 0x15c0)++;
                    I(b + 0x15b8) = k;
                    I(b + 0x15bc) = 2;
                }
        }
        for (int k = 0; k < I(b + 0xc28); k++) {
            const uint32_t p = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
            float s[3];
            if (!B(p) || I(p + 0x14) != I(b + 0xc3c) || B(p + 0x181) || B(p + 0x1d4) || !object_screen_place(b, k, s) ||
                !(s[2] < 0.0f))
                continue;
            const float sx = (s[0] * 639.0f) / W1, sy = (s[1] * 479.0f) / H1;
            if (static_cast<float>(left) < sx && sx < static_cast<float>(right) && static_cast<float>(top) < sy &&
                sy < static_cast<float>(bottom)) {
                // (PlayRaceSpeech for a newly selected ship of the player's race)
                if (!before[static_cast<std::size_t>(k)] && B(b + 0x1f7c) && I(p + 8) < 8 && I(0xad2574) + 0x1e < I(0xad2578))
                    I(0xad2574) = I(0xad2578); // g_LastCombatSpeechTick = g_CombatTickCount
                I(b + 0x15b8) = k;
                B(p + 0x181) = 1;
                I(b + 0x15ac)++;
                I(b + 0x15b0)++;
                I(b + 0x15bc) = 1;
                I(b + 0x15c0)++;
            }
        }
        if (I(b + 0xc8c) == I(b + 0xc3c))
            for (int k = 0; k < I(b + 0xc90); k++) {
                const uint32_t d = m.at<uint32_t>(b + 0xc94) + static_cast<uint32_t>(k) * 0xa8;
                if (I(d + 0x84) == 0 || B(d + 0x89))
                    continue;
                float s[3];
                defence_screen_place(d, s);
                if (!(s[2] < 0.0f))
                    continue;
                const float sx = (s[0] * 639.0f) / W1, sy = (s[1] * 479.0f) / H1;
                if (static_cast<float>(left) < sx && sx < static_cast<float>(right) && static_cast<float>(top) < sy &&
                    sy < static_cast<float>(bottom)) {
                    I(b + 0x15b8) = k;
                    B(d + 0x89) = 1;
                    I(b + 0x15ac)++;
                    I(b + 0x15b4)++;
                    I(b + 0x15bc) = 2;
                    I(b + 0x15c0)++;
                }
            }
        return;
    }
    const float mx = static_cast<float>(I(kMouseX)), my = static_cast<float>(I(kMouseY));
    float best = 400.0f;
    int found = 0;
    for (int k = 0; k < I(b + 0xc28); k++) {
        const uint32_t p = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
        if (!B(p) || (I(p + 0x14) != I(b + 0xc3c) && B(p + 0x1d7)))
            continue;
        float s[3];
        if (!object_screen_place(b, k, s) || !(s[2] < 0.0f))
            continue;
        float r = F(m.at<uint32_t>(p + 0x214) + 0x10) * 1000.0f;
        const float sx = (s[0] * 639.0f) / W1, sy = (s[1] * 479.0f) / H1;
        r = -((scene_.focal * r) / s[2]); // Camera_ProjectCoord
        if (r < 10.0f)
            r = 10.0f;
        const float d = std::sqrt((sx - mx) * (sx - mx) + (sy - my) * (sy - my)); // Vector2_Distance
        if (d < best && d < r) {
            I(b + 0x1d24) = 1;
            best = d;
            found = k;
        }
    }
    for (int k = 0; k < I(b + 0xc90); k++) {
        const uint32_t d = m.at<uint32_t>(b + 0xc94) + static_cast<uint32_t>(k) * 0xa8;
        if (I(d + 0x84) == 0)
            continue;
        float s[3];
        defence_screen_place(d, s);
        if (!(s[2] < 0.0f))
            continue;
        const float sx = (s[0] * 639.0f) / W1, sy = (s[1] * 479.0f) / H1;
        const float dist = std::sqrt((sx - mx) * (sx - mx) + (sy - my) * (sy - my));
        if (dist < best && dist < 10.0f) {
            I(b + 0x1d24) = 2;
            best = dist;
            found = k;
        }
    }
    if ((I(b + 0x1d24) == 1 || I(b + 0x1d24) == 2) && best < 400.0f)
        I(b + 0x1d20) = found;
    else
        I(b + 0x1d20) = -1;
    if (3 < I(kCursorMode))
        return;
    if (I(b + 0x1d20) == -1) {
        I(kCursorMode) = 0;
        return;
    }
    // an own selected ship that is at war with the hovered one's owner: attack (3)
    const auto attack_or_select = [&] {
        bool allied = false;
        for (int k = 0; k < I(b + 0xc28); k++) {
            const uint32_t p = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
            if (B(p) && B(p + 0x181) && B(b + 0xca0 + static_cast<uint32_t>(I(p + 0x14) + I(kPlayer) * 0x13)) == 1)
                allied = true;
        }
        I(kCursorMode) = allied ? 2 : 3;
    };
    if (I(b + 0x1d24) == 1) {
        const uint32_t p = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(I(b + 0x1d20)) * 600;
        if (I(b + 0xc3c) == I(p + 0x14) || I(b + 0x15ac) == 0)
            I(kCursorMode) = 2;
        else if (I(b + 0xc28) > 0)
            attack_or_select();
        else
            I(kCursorMode) = 3;
    }
    if (I(b + 0x1d24) != 2)
        return;
    if (I(b + 0xc3c) != I(b + 0xc8c) && I(b + 0x15ac) != 0) {
        if (I(b + 0xc28) > 0)
            attack_or_select();
        else
            I(kCursorMode) = 3;
        return;
    }
    I(kCursorMode) = 2;
}

// SpaceBattle_ClickSelect (0x589de0), thiscall on the battle: a left click in the
// battle's view, not gliding nor in the editor's step: the weapon cursor dropped; on
// nothing the selection cleared; on a shown ship, without shift that ship alone, with
// shift it toggled (ToggleShipSelection, after clearing a selection of none of the
// player's); on a defence, with shift ToggleDefenceSelection, without it that one.
void SpaceBattle::click_select(uint32_t b)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (I(b + 0x1f80) != 0 || B(b + 0x1d8e) || I(kHoverId) != 0x4c)
        return;
    // PlayClickSound(0)
    if (I(kCursorMode) == 4) {
        I(kCursorMode) = 0;
        I(b + 0x1f88) = 0;
        I(b + 0x1f8c) = -1;
        I(b + 0x1f90) = -1;
    }
    const int kind = I(b + 0x1d24);
    if (kind == 0)
        clear_selection(b);
    if (kind == 1 && I(b + 0x1d20) != -1) {
        const int k = I(b + 0x1d20);
        const uint32_t p = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
        if (!B(p + 0x1d4)) {
            if (!B(kShift)) {
                clear_selection(b);
                I(b + 0x15b8) = k;
                B(p + 0x181) = 1;
                I(b + 0x15bc) = 1;
                I(b + 0x15ac) = 1;
                I(b + 0x15b0) = 1;
                if (I(p + 0x14) == I(b + 0xc3c))
                    I(b + 0x15c0) = 1;
                // (PlayRaceSpeech(k % 3 + 1, 1) for an own ship of the player's race)
                if (B(p) && I(p + 0x14) == I(b + 0xc3c) && B(b + 0x1f7c) && I(p + 8) < 8 && I(0xad2574) + 0x1e < I(0xad2578))
                    I(0xad2574) = I(0xad2578);
            } else {
                if (I(b + 0x15c0) == 0)
                    clear_selection(b);
                toggle_ship_selection(game_, b, k);
            }
        }
    }
    if (I(b + 0x1d24) == 2) {
        const int k = I(b + 0x1d20);
        if (B(kShift)) {
            toggle_defence_selection(b, k);
            return;
        }
        clear_selection(b);
        if (k != -1) {
            I(b + 0x15b8) = k;
            I(b + 0x15bc) = 2;
            B(m.at<uint32_t>(b + 0xc94) + static_cast<uint32_t>(k) * 0xa8 + 0x89) = 1;
            I(b + 0x15ac) = 1;
            I(b + 0x15b4) = 1;
            if (I(b + 0xc8c) == I(b + 0xc3c))
                I(b + 0x15c0) = 1;
        }
    }
}

// SpaceBattle_ToggleDefenceSelection (0x5890f0)(k), thiscall on the battle. With
// nothing selected it selects object k, a ship, not the defence (the original's slip);
// otherwise defence k toggled when the player owns the defences.
void SpaceBattle::toggle_defence_selection(uint32_t b, int k)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (k < 0)
        return;
    const int n = I(b + 0x15ac);
    if (n == 0) {
        clear_selection(b);
        I(b + 0x15b8) = k;
        I(b + 0x15bc) = I(b + 0x1d24);
        I(b + 0x15ac) = 1;
        I(b + 0x15b0) = 1;
        const uint32_t p = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
        B(p + 0x181) = 1;
        if (I(p + 0x14) == I(b + 0xc3c))
            I(b + 0x15c0) = 1;
        return;
    }
    const int owner = I(b + 0xc8c);
    if (owner != I(b + 0xc3c))
        return;
    uint8_t& s = B(m.at<uint32_t>(b + 0xc94) + static_cast<uint32_t>(k) * 0xa8 + 0x89);
    const int step = s ? -1 : 1;
    s = step > 0;
    I(b + 0x15ac) = n + step;
    I(b + 0x15b4) += step;
    if (owner != 0)
        I(b + 0x15c0) += step;
}

// SpaceBattle_OrderAtCursor (0x589500), thiscall on the battle: a right click in the
// battle's view (not choosing a formation, nor in the editor's step, nor gliding). In
// attack mode (3): the own selected ships attack the ship under the mouse (0x71), or
// the defence (0x73), and the own selected defences fire at that ship (0x74). In
// mode 0..2: each own selected ship moves (0x70) to the mouse's point on the plane, or
// after a height drag to its point, kept inside the battle's box. In weapon mode (4):
// each own selected ship's weapons of the button's type in range of the hovered ship
// fire at it (0x44e).
void SpaceBattle::order_at_cursor(uint32_t b)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (I(kHoverId) != 0x4c)
        return;
    const float mx = static_cast<float>(I(b + 0x1d48)), my = static_cast<float>(I(b + 0x1d50));
    if (B(b + 0x2dd5) || I(b + 0x1f80) != 0 || B(b + 0x1d8e))
        return;
    // PlayClickSound(0); the spoken answers (PlayRaceSpeech) only move
    // g_LastCombatSpeechTick here
    const auto speech = [&](uint32_t p) {
        if (B(b + 0x1f7c) && I(p + 8) < 8 && I(0xad2574) + 0x1e < I(0xad2578))
            I(0xad2574) = I(0xad2578);
    };
    const uint32_t objs = m.at<uint32_t>(b + 0xc20);
    if (I(kCursorMode) == 3) {
        if (I(b + 0x1d24) == 1) {
            for (int k = 0; k < I(b + 0xc28); k++) {
                const uint32_t p = objs + static_cast<uint32_t>(k) * 600;
                if (B(p + 0x181) && B(p) && I(p + 0x14) == I(b + 0xc3c)) {
                    sync_multiplayer_state(game_, 0x71, I(kPlayer), {k, I(b + 0x1d20), I(kBattleIndex)});
                    speech(p);
                }
            }
            if (I(b + 0xc8c) == I(b + 0xc3c))
                for (int k = 0; k < I(b + 0xc90); k++) {
                    const uint32_t d = m.at<uint32_t>(b + 0xc94) + static_cast<uint32_t>(k) * 0xa8;
                    if (B(d + 0x89) && I(d + 0x84) != 0)
                        sync_multiplayer_state(game_, 0x74, I(kPlayer), {k, I(b + 0x1d20), I(kBattleIndex)});
                }
        }
        if (I(b + 0x1d24) == 2)
            for (int k = 0; k < I(b + 0xc28); k++) {
                const uint32_t p = objs + static_cast<uint32_t>(k) * 600;
                if (B(p + 0x181) && B(p) && I(p + 0x14) == I(b + 0xc3c)) {
                    sync_multiplayer_state(game_, 0x73, I(kPlayer), {k, I(b + 0x1d20), I(kBattleIndex)});
                    speech(p);
                }
            }
    }
    if (I(kCursorMode) < 3) {
        bool once = false;
        for (int k = 0; k < I(b + 0xc28); k++) {
            const uint32_t p = objs + static_cast<uint32_t>(k) * 600;
            if (!B(p + 0x181) || !B(p) || I(p + 0x14) != I(b + 0xc3c) || (B(kEditorMode) && once))
                continue;
            // the point, kept twice the margins (+0x804.. ) inside the box (+0x81c..)
            const auto clamp = [&](float v, uint32_t margin, uint32_t lo, uint32_t hi) {
                const float g = F(b + margin) + F(b + margin);
                if (v < g + F(b + lo))
                    v = g + F(b + lo);
                if (F(b + hi) - g < v)
                    v = F(b + hi) - g;
                return v;
            };
            float x, y, z;
            if (!B(b + 0x1d31)) {
                float w[3];
                screen_to_world(mx, my, F(b + 0x1fd8) * F(b + 0x844) + F(b + 0x1fb4), w);
                const float h = F(p + 0x44); // the ship keeps its height
                y = clamp(w[1], 0x804, 0x81c, 0x820);
                z = clamp(w[2], 0x808, 0x824, 0x828);
                x = clamp(h, 0x80c, 0x82c, 0x830);
                if (!B(b + 0x1d34))
                    continue;
            } else {
                y = clamp(F(b + 0x1d80), 0x804, 0x81c, 0x820);
                z = clamp(F(b + 0x1d84), 0x808, 0x824, 0x828);
                x = clamp(F(b + 0x1d7c), 0x80c, 0x82c, 0x830);
            }
            sync_multiplayer_state(game_, 0x70, I(kPlayer), {x, y, z, k, I(kBattleIndex)});
            if (!B(kCtrl))
                once = true;
            speech(p);
        }
    }
    if (I(kCursorMode) == 4 && I(b + 0x1d20) != -1 && I(b + 0x1d24) == 1) {
        bool fired = false;
        const uint32_t target = objs + static_cast<uint32_t>(I(b + 0x1d20)) * 600;
        int k = 0;
        for (; k < I(b + 0xc28); k++) {
            const uint32_t p = objs + static_cast<uint32_t>(k) * 600;
            if (!B(p) || !B(p + 0x181) || I(p + 0x14) != I(b + 0xc3c))
                continue;
            const float dx = F(p + 0x44) - F(target + 0x44), dy = F(p + 0x48) - F(target + 0x48),
                        dz = F(p + 0x4c) - F(target + 0x4c);
            const float dist = std::sqrt(dx * dx + dy * dy + dz * dz); // Vector3Distance
            for (int w = 0; w < I(p + 0x218); w++) {
                const uint32_t r = m.at<uint32_t>(p + 0x21c) + static_cast<uint32_t>(w) * 0x70;
                const int32_t type = I(r);
                if (-1 < type && (I(kTypeMask + static_cast<uint32_t>(I(b + 0x1f8c)) * 0x24) & (1 << (type & 0x1f))) &&
                    I(r + 4) != 2 && dist <= static_cast<float>(I(r + 0x60)) && I(r + 0xc) < 0) {
                    sync_multiplayer_state(game_, 0x44e, I(kPlayer), {k, I(b + 0x1d20), w, I(kBattleIndex)});
                    fired = true;
                }
            }
        }
        if (k > 0 && fired && I(b + 0x1f90) == -1) {
            I(kCursorMode) = I(b + 0x1f88);
            I(b + 0x1f8c) = -1;
        }
    }
}

// SpaceBattle_StartHeightDrag (0x58a160), thiscall on the battle: the height drag
// (+0x1d31) from the right button's press, the start height the last selected ship's
// x (+0x1d70), and the press's point on the battle's plane (+0x1d74, +0x1d78).
void SpaceBattle::start_height_drag(uint32_t b)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    I(b + 0x1d60) = I(b + 0x1d40);
    m.at<uint8_t>(b + 0x1d31) = 1;
    I(b + 0x1d64) = I(b + 0x1d44);
    I(b + 0x1d68) = I(b + 0x1d50);
    for (int k = 0; k < I(b + 0xc28); k++) {
        const uint32_t p = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
        if (m.at<uint8_t>(p + 0x181) && m.at<uint8_t>(p))
            F(b + 0x1d70) = F(p + 0x44);
    }
    float w[3];
    screen_to_world(static_cast<float>(I(b + 0x1d40)), static_cast<float>(I(b + 0x1d44)),
                    F(b + 0x1fd8) * F(b + 0x844) + F(b + 0x1fb4), w);
    F(b + 0x1d74) = w[1];
    F(b + 0x1d78) = w[2];
}

// SpaceBattle_ToggleFocusCamera (0x58fa20), thiscall on the battle: once the panels
// have faded (g_SpaceBattle_PanelFade outside 0..1) and the camera is free (+0x1d8c):
// not focused, with +0x203c, the selected objects listed (+0x2bdc, count +0x2dbc) and
// the focus glide started (distance 200, tilt -0.8); focused, the glide reversed.
void SpaceBattle::toggle_focus_camera(uint32_t b)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (!((F(kPanelFade) < 0.0f || 1.0f < F(kPanelFade)) && B(b + 0x1d8c)))
        return;
    if (!B(b + 0x1d8e)) {
        if (I(b + 0x203c) == 0)
            return;
        I(b + 0x2dbc) = 0;
        for (int k = 0; k < I(b + 0xc28); k++) {
            const uint32_t p = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
            if (B(p) && B(p + 0x181)) {
                I(b + 0x2bdc + static_cast<uint32_t>(I(b + 0x2dbc)) * 4) = k;
                I(b + 0x2dbc)++;
            }
        }
        B(b + 0x200b) = 1;
        I(b + 0x1fe4) = 0x14;
        F(b + 0x1f98) = 0;
        m.at<uint32_t>(b + 0x1f9c) = 0xbf4ccccd;
        m.at<uint32_t>(b + 0x1fa0) = 0x43480000; // 200
        B(b + 0x1ddc) = 1;
        start_camera_glide();
        B(b + 0x1d8d) = 0;
        B(b + 0x1d8c) = 0;
        I(b + 0x1f94) = 1;
    } else {
        B(b + 0x200b) = 2;
        I(b + 0x1fe4) = 0x14;
        reverse_camera_glide(b);
        B(b + 0x1d8d) = 1;
        B(b + 0x1d8c) = 0;
        I(b + 0x1f94) = 0;
    }
}

// SpaceBattle_ReverseCameraGlide (0x58a1f0), thiscall on the battle: the glide's ends
// swapped (the current view becomes its start), its clock restarted.
void SpaceBattle::reverse_camera_glide(uint32_t b)
{
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const float turns = F(b + 0xc80) / 6.283f;
    F(b + 0x155c) = F(b + 0x1d94);
    F(b + 0x1558) = F(b + 0x1d90);
    F(b + 0x1560) = F(b + 0x1d98);
    F(b + 0x1568) = F(b + 0x1da4);
    F(b + 0x156c) = F(b + 0x1da8);
    F(b + 0x1570) = F(b + 0x1dac);
    F(b + 0x1574) = F(b + 0x1db0);
    F(b + 0x1564) = F(b + 0x1da0);
    const double fl = std::floor(static_cast<double>(turns));
    F(b + 0x1d94) = F(b + 0xc84);
    F(b + 0x1d98) = F(b + 0xc88);
    F(b + 0x1da0) = F(b + 0x2010);
    F(b + 0x1da4) = F(b + 0xc5c);
    F(b + 0x1da8) = F(b + 0xc60);
    F(b + 0x1dac) = F(b + 0xc64);
    F(b + 0x1db0) = F(b + 0xc68);
    F(b + 0x1d90) = static_cast<float>((static_cast<double>(turns) - fl) * 6.283);
    rotation_from_euler(F(b + 0x1558), F(b + 0x155c), kHalfPi, &F(b + 0x1578));
    rotation_from_euler(F(b + 0x1d90), F(b + 0x1d94), kHalfPi, &F(b + 0x1db4));
    F(b + 0x1d9c) = static_cast<float>(m.at<int32_t>(b + 0x1de0));
}

} // namespace ig2::ui

namespace ig2::ui {

void SpaceBattle::draw_line_table(int x1, int y1, int x2, int y2, int colour, int alpha)
{
    // DrawLine_TableColour (0x4988e0): the colour table's entry times
    // g_ColorIntensityMultiplier / 100, then DrawLine (0x46d2a0): scaled from 640 x 480,
    // SRCALPHA / INVSRCALPHA, Z off
    Memory& m = game_.mem;
    const int k = m.at<int32_t>(0x6ca1f0);
    const uint32_t c = 0x6bb328 + static_cast<uint32_t>(colour) * 4;
    const uint32_t r = static_cast<uint32_t>((m.at<uint8_t>(c) * k) / 100) & 0xff;
    const uint32_t g = static_cast<uint32_t>((m.at<uint8_t>(c + 1) * k) / 100) & 0xff;
    const uint32_t bl = static_cast<uint32_t>((m.at<uint8_t>(c + 2) * k) / 100) & 0xff;
    const uint32_t argb = (static_cast<uint32_t>(alpha) & 0xff) << 24 | r << 16 | g << 8 | bl;
    const int W = scene_.dev().width() - 1, H = scene_.dev().height() - 1;
    TLVertex v[2];
    v[0].x = static_cast<float>((W * x1) / 0x27f);
    v[0].y = static_cast<float>((H * y1) / 0x1df);
    v[1].x = static_cast<float>((W * x2) / 0x27f);
    v[1].y = static_cast<float>((H * y2) / 0x1df);
    for (TLVertex& t : v) {
        t.z = 0.0f;
        t.rhw = 1.0f;
        t.diffuse = argb;
    }
    RenderState rs;
    rs.blend = true;
    rs.src = kSrcAlpha;
    rs.dst = kInvSrcAlpha;
    rs.z_enable = false;
    rs.z_write = false;
    scene_.dev().draw_lines(rs, nullptr, v, 2);
}

} // namespace ig2::ui

namespace ig2::ui {

// SpaceBattle_HandleKey (0x56b290)(key, character, down), on the current battle. On a
// press: C / c the shot camera on and off (g_SpaceBattle_ShotCam 0..1), G / g the grid
// (+0xc98: from 0, 1 or -1 by its fade +0xc9c, else flipped), A / a every own ship
// (SelectAllOwn), 1..9 a group chosen (SelectGroup) or, with Ctrl, given to the
// selection (AssignGroupKey), Scroll Lock a flag nothing reads; with the cheats on,
// U / u the player's flag +0x50 in the battle, R / r a retreat (0x72). Then, pressed or
// let go: the arrows turn and tilt (+0x1df4, +0x1df8), the keypad's + and - zoom
// (+0x1df0). The battle editor's keys (g_SpaceBattle_EditorMode, never set without
// the editor) are not ported; the cheats' Q (SpaceBattle_SetupScene again) and
// Backspace (RemoveShipFromSpaceBattle on the selected) are left to not_ported.
void SpaceBattle::key(int vk, int ch, bool down)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const uint32_t b = m.at<uint32_t>(kCurrentBattle);
    const bool cheats = B(0x99c68c) != 0; // g_CheatMode
    if (down) {
        if (B(kEditorMode))
            game_.not_ported("SpaceBattle_HandleKey: the battle editor's keys");
        if (cheats && (ch == 'q' || ch == 'Q'))
            game_.not_ported("SpaceBattle_HandleKey: the cheat Q (SpaceBattle_SetupScene again)");
        if (!B(kEditorMode) && (ch == 'c' || ch == 'C') && 1 < ++I(0xabb218)) // g_SpaceBattle_ShotCam
            I(0xabb218) = 0;
        if (ch == 'g' || ch == 'G') {
            if (I(b + 0xc98) == 0)
                I(b + 0xc98) = I(b + 0xc9c) < 0x81 ? -1 : 1;
            else
                I(b + 0xc98) = -I(b + 0xc98);
        }
        if (cheats && (ch == 'u' || ch == 'U'))
            B(b + static_cast<uint32_t>(I(kPlayer)) * 0x6c + 0x50) = B(b + static_cast<uint32_t>(I(kPlayer)) * 0x6c + 0x50) == 0;
        if (ch == 'a' || ch == 'A')
            select_all_own(b);
        if (cheats && (ch == 'r' || ch == 'R') && !B(0xbc8198)) // g_TutorialWaitClickFlag
            sync_multiplayer_state(game_, 0x72, I(kPlayer), {I(kBattleIndex)});
        if (0x30 < vk && vk < 0x3a) {
            if (!B(kCtrl))
                select_group(b, vk - 0x31);
            else if (I(b + 0x15c0) != 0) {
                // SpaceBattle_AssignGroupKey (0x58c7d0): the selected objects' group key (+0x1b8)
                for (int k = 0; k < I(b + 0xc28); k++) {
                    const uint32_t p = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
                    if (B(p + 0x181))
                        I(p + 0x1b8) = vk - 0x31;
                }
            }
        }
        if (!cheats || vk != 8) {
            if (vk == 0x91)
                B(0xabb214) = B(0xabb214) == 0; // g_SpaceBattle_ScrollLockToggle_NeverRead
        } else {
            I(0xa9ab90) = 0; // g_CheatToggleCount
            game_.not_ported("SpaceBattle_HandleKey: the cheat Backspace (RemoveShipFromSpaceBattle)");
        }
    }
    const float on = down ? 1.0f : 0.0f;
    if (!B(kEditorMode)) {
        if (vk == 0x25) { // left
            F(b + 0x1df4) = on * -1.0f;
            return;
        }
        if (vk == 0x27) { // right
            F(b + 0x1df4) = on;
            return;
        }
        if (vk == 0x26) { // up
            F(b + 0x1df8) = on * -1.0f;
            return;
        }
        if (vk == 0x28) { // down
            F(b + 0x1df8) = on;
            return;
        }
    }
    if (vk == 0x6b) // the keypad's +
        F(b + 0x1df0) = on;
    else if (vk == 0x6d) // the keypad's -
        F(b + 0x1df0) = on * -1.0f;
}

// SpaceBattle_SelectAllOwn (0x5876d0), thiscall on the battle: the selection cleared
// (twice, as in the original), then every own live ship not leaving (+0x1d4), and
// every defence when the player owns them.
void SpaceBattle::select_all_own(uint32_t b)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    clear_selection(b);
    clear_selection(b);
    for (int k = 0; k < I(b + 0xc28); k++) {
        const uint32_t p = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
        if (B(p) && I(p + 0x14) == I(b + 0xc3c) && !B(p + 0x1d4)) {
            I(b + 0x15ac)++;
            I(b + 0x15b0)++;
            I(b + 0x15b8) = k;
            B(p + 0x181) = 1;
            I(b + 0x15bc) = 1;
            I(b + 0x15c0)++;
        }
    }
    if (I(b + 0xc8c) == I(b + 0xc3c))
        for (int k = 0; k < I(b + 0xc90); k++) {
            I(b + 0x15ac)++;
            I(b + 0x15b8) = k;
            B(m.at<uint32_t>(b + 0xc94) + static_cast<uint32_t>(k) * 0xa8 + 0x89) = 1;
            I(b + 0x15b4)++;
            I(b + 0x15bc) = 2;
            I(b + 0x15c0)++;
        }
}

// SpaceBattle_SelectGroup (0x58c810)(key), thiscall on the battle: not while gliding;
// the weapon cursor dropped, the selection cleared, the own objects with that group
// key (+0x1b8) selected.
void SpaceBattle::select_group(uint32_t b, int group)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (B(b + 0x1d8e))
        return;
    if (I(kCursorMode) == 4) {
        I(kCursorMode) = I(b + 0x1f88);
        I(b + 0x1f88) = 0;
        I(b + 0x1f8c) = -1;
        I(b + 0x1f90) = -1;
    }
    clear_selection(b);
    for (int k = 0; k < I(b + 0xc28); k++) {
        const uint32_t p = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
        if (I(p + 0x1b8) == group && I(p + 0x14) == I(b + 0xc3c)) {
            B(p + 0x181) = 1;
            I(b + 0x15b8) = k;
            I(b + 0x15ac)++;
            I(b + 0x15bc) = 1;
            I(b + 0x15b0)++;
            I(b + 0x15c0)++;
        }
    }
}

// SpaceBattle_UpdateStatus (0x58d7b0), the screen's part (the core's
// space_battle_update_status does the strengths, +0x68 and the crew levels; this runs
// right after it, which changes nothing: neither part reads what the other writes):
//  - the selection copied (+0x15ac..+0x15bc to +0x2038..+0x2048, +0x15c0 to +0x204c)
//    and the panel totals cleared (+0x2014..+0x2034, +0x2030 -1);
//  - with a selection (+0x15b8 != -1, +0x15ac != 0): the totals of the side's objects
//    (+0x2014 count of own objects and own guns) and of the selected ones and guns
//    (+0x2018 count, +0x201c/+0x2020/+0x2024/+0x2028 their +0x20/+0x24/+0x18/+0x1c,
//    the guns' hit points and their type's, +0x202c the firepower, +0x2030 the mean
//    crew level (+0x1a4 / units, summed, -1 none), +0x2034 the +0x1ac); +0x2b78 the
//    selected own ships by stance (+0x1ac); per weapon type (the wings, +0x21c):
//    units, units allowed (+0x1bc mask), and the most loaded reload 0..0xaa
//    (0xa9 - reload x 0xaa / its maximum); then per button (the type masks,
//    g_SpaceBattle_WeaponButton_TypeMask 0x704ea0, 0x24 apart): units (+0x2a80),
//    the most loaded (+0x2aa8), allowed (+0x2ad0), and the kind (+0x2af8: -1 none, 6
//    none allowed, 3 some, 7 all).
//    Bug kept: the reload carries over from wing to wing when a wing's maximum is 0,
//    starting from the owner of the battle's last live object.
//  - +0x2dd0: the product of the live guns' +0xa0 (1 without guns);
//  - SpaceBattle_PickSelectionModel;
//  - with the scene built (+0x1f7c): UI element 0x19 shown with a selection, the
//    fighter slider sent (0x77) when it differs from the side's (+0x40), and the
//    counts of own, allied and enemy ships, fighters and strength (g_SpaceBattle_*).
void SpaceBattle::update_status_panel(uint32_t b)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int planet = I(b + 0x1f78);
    const auto building = [&](int k) -> const BuildingRecord& {
        return game_.buildings.at(static_cast<std::size_t>(planet)).at(static_cast<std::size_t>(k));
    };
    const auto firepower = [&](unsigned type) { return I(0x6a18b4 + B(0x6a2288 + type * 0x24) * 4u); }; // g_Item_Firepower
    const auto design_firepower = [&](int e, int d) { // g_EmpireUnitDesigns[e] + d x 0x84 + 0x2c
        int32_t v;
        std::memcpy(&v, unit_design(game_, e, d) + 0x2c, 4);
        return v;
    };
    const auto fleet_unit_design = [&](int unit) {
        int16_t d;
        std::memcpy(&d, game_.fleet_unit(unit) + 2, 2);
        return static_cast<int>(d);
    };
    for (uint32_t k = 0; k < 5; k++)
        I(b + 0x2038 + k * 4) = I(b + 0x15ac + k * 4);
    for (uint32_t a = 0x2014; a <= 0x2034; a += 4)
        I(b + a) = 0;
    I(b + 0x2030) = -1;
    I(b + 0x204c) = I(b + 0x15c0);
    const int n = I(b + 0xc28);
    const int side = I(b + 0xc3c);
    const auto object = [&](int k) { return I(b + 0xc20) + static_cast<uint32_t>(k) * 600; };
    // local_198 after the strengths' loop: the owner of the last live object
    int last_owner = 0;
    for (int k = 0; k < n; k++)
        if (B(object(k)))
            last_owner = I(object(k) + 0x14);
    const int guns = I(b + 0xc90);
    const auto gun = [&](int k) { return I(b + 0xc94) + static_cast<uint32_t>(k) * 0xa8; };
    if (I(b + 0x15b8) != -1 && I(b + 0x15ac) != 0) {
        for (int k = 0; k < n; k++)
            if (B(object(k)) && I(object(k) + 0x14) == side)
                I(b + 0x2014) += 1;
        for (int k = 0; k < n; k++) {
            const uint32_t o = object(k);
            if (!B(o) || I(o + 0x14) == 0 || !B(o + 0x181))
                continue;
            I(b + 0x2018) += 1;
            I(b + 0x2024) += I(o + 0x18);
            I(b + 0x201c) += I(o + 0x20);
            I(b + 0x2028) += I(o + 0x1c);
            I(b + 0x2020) += I(o + 0x24);
            const uint32_t units = static_cast<uint32_t>(I(o + 0x28));
            if (I(units) < 0) {
                I(b + 0x202c) += design_firepower(I(o + 0x1c8), I(o + 0xc));
            } else {
                for (int u = 0; u < I(o + 0x1b0); u++) {
                    const int unit = I(units + static_cast<uint32_t>(u) * 4);
                    if (unit >= 0)
                        I(b + 0x202c) += design_firepower(I(o + 0x1c8), fleet_unit_design(unit)); // g_FleetUnits
                }
            }
            if (I(o + 0x1a4) >= 0) {
                if (I(o + 0x1b0) == 0) {
                    game_.not_ported("SpaceBattle_UpdateStatus (the crew level of a ship without units: a division by 0)");
                } else {
                    const int level = I(o + 0x1a4) / I(o + 0x1b0);
                    I(b + 0x2030) = I(b + 0x2030) < 0 ? level : level + I(b + 0x2030);
                }
            }
            I(b + 0x2034) += I(o + 0x1ac);
        }
        for (int k = 0; k < guns; k++)
            if (I(gun(k) + 0x84) != 0 && I(b + 0xc8c) == side)
                I(b + 0x2014) += 1;
        for (int k = 0; k < guns; k++) {
            const uint32_t g = gun(k);
            const int index = I(g + 0x84);
            if (index == 0 || !B(g + 0x89))
                continue;
            const BuildingRecord& rec = building(index);
            I(b + 0x2018) += 1;
            I(b + 0x2024) += rec.get<int32_t>(4);
            I(b + 0x2028) += I(0x6a2290 + rec.type() * 0x24u); // g_BuildingType_HitPoints
            if (I(g + 0x14) >= 0 && rec.type() != 0)
                I(b + 0x202c) += firepower(rec.type());
        }
        for (uint32_t k = 0; k < 6; k++)
            I(b + 0x2b78 + k * 4) = 0;
        int units_of[32] = {}, allowed[32] = {}, loaded[32] = {};
        int reload = last_owner;
        for (int k = 0; k < n; k++) {
            const uint32_t o = object(k);
            if (!B(o) || !B(o + 0x181) || I(o + 0x14) != side)
                continue;
            I(b + 0x2b78 + static_cast<uint32_t>(I(o + 0x1ac)) * 4) += 1;
            for (int w = 0; w < I(o + 0x218); w++) {
                const uint32_t wing = static_cast<uint32_t>(I(o + 0x21c)) + static_cast<uint32_t>(w) * 0x70;
                const int type = I(wing);
                if (type < 0)
                    continue;
                units_of[type] += I(wing + 8);
                if ((I(o + 0x1bc) >> (type & 0x1f)) & 1)
                    allowed[type] += I(wing + 8);
                if (I(wing + 0x10) != 0)
                    reload = 0xa9 - (I(wing + 0xc) * 0xaa) / I(wing + 0x10);
                if (reload < 0)
                    reload = 0;
                else if (0xaa < reload)
                    reload = 0xaa;
                if (loaded[type] < reload)
                    loaded[type] = reload;
            }
        }
        for (uint32_t j = 0; j < 10; j++) {
            I(b + 0x2a80 + j * 4) = 0;
            I(b + 0x2aa8 + j * 4) = 0;
            I(b + 0x2ad0 + j * 4) = 0;
        }
        for (int t = 0; t < 0x15; t++)
            for (uint32_t j = 0; j < 10; j++) {
                if (!((I(0x704ea0 + j * 0x24) >> t) & 1)) // g_SpaceBattle_WeaponButton_TypeMask
                    continue;
                I(b + 0x2a80 + j * 4) += units_of[t];
                I(b + 0x2ad0 + j * 4) += allowed[t];
                if (I(b + 0x2aa8 + j * 4) < loaded[t])
                    I(b + 0x2aa8 + j * 4) = loaded[t];
            }
        for (uint32_t j = 0; j < 10; j++) {
            int32_t& kind = I(b + 11000 + j * 4);
            if (I(b + 0x2a80 + j * 4) == 0)
                kind = -1;
            else if (I(b + 0x2ad0 + j * 4) == 0)
                kind = 6;
            else
                kind = I(b + 0x2ad0 + j * 4) != I(b + 0x2a80 + j * 4) ? 3 : 7;
        }
    }
    F(b + 0x2dd0) = 1.0f;
    for (int k = 0; k < guns; k++)
        if (F(gun(k) + 0x84) != 0.0f) // (pfVar10[-7], +0x84: the gun's building)
            F(b + 0x2dd0) = F(gun(k) + 0xa0) * F(b + 0x2dd0);
    pick_selection_model(b);
    if (!B(b + 0x1f7c))
        return;
    if (I(b + 0x2038) == 0)
        hide_ui_element(game_, 0x19);
    else
        show_ui_element(game_, 0x19);
    if (I(0xad14e8) != I(b + 0x40 + static_cast<uint32_t>(side) * 0x6c)) // g_SpaceBattle_FighterAttackSlider
        sync_multiplayer_state(game_, 0x77, I(kPlayer), {I(0xad14e8), side, I(kBattleIndex)});
    int own_ships = 0, ally_ships = 0, enemy_ships = 0, own_fighters = 0, ally_fighters = 0, enemy_fighters = 0;
    int own = 0, ally = 0, enemy = 0;
    const auto allied = [&](int e) { return B(b + 0xca0 + static_cast<uint32_t>(e + side * 0x13)) == 1; };
    for (int k = 0; k < n; k++) {
        const uint32_t o = object(k);
        const int owner = I(o + 0x14);
        if (!B(o) || owner == 0)
            continue;
        if (owner == side) {
            own_ships += I(o + 0x1b0);
            own += I(o + 0x250);
        } else if (allied(owner)) {
            ally_ships += I(o + 0x1b0);
            ally += I(o + 0x250);
        } else {
            enemy_ships += I(o + 0x1b0);
            enemy += I(o + 0x250);
        }
    }
    for (int k = 0; k < I(b + 0xc2c); k++) {
        const uint32_t s = I(b + 0xc24) + static_cast<uint32_t>(k) * 0xa8;
        if (!B(s))
            continue;
        if (I(s + 0x70) == side) {
            own_fighters += I(s + 0x80);
            own += I(s + 0x9c);
        } else if (allied(I(s + 0x70))) {
            ally_fighters += I(s + 0x80);
            ally += I(s + 0x9c);
        } else {
            enemy_fighters += I(s + 0x80);
            enemy += I(s + 0x9c);
        }
    }
    for (int k = 0; k < guns; k++) {
        const uint32_t g = gun(k);
        const int index = I(g + 0x84);
        if (index == 0 || I(g + 0x14) < 0)
            continue;
        const unsigned type = building(index).type();
        if (type == 0)
            continue;
        if (I(b + 0xc8c) == side)
            own += firepower(type);
        else if (allied(I(b + 0xc8c)))
            ally += firepower(type);
        else
            enemy += firepower(type);
    }
    I(0xabebb0) = own_ships;      // g_SpaceBattle_OwnShips
    I(0xabd5fc) = ally_ships;     // g_SpaceBattle_AllyShips
    I(0xabd604) = enemy_ships;    // g_SpaceBattle_EnemyShips
    I(0xabebbc) = own_fighters;   // g_SpaceBattle_OwnFighters
    I(0xabe5a8) = ally_fighters;  // g_SpaceBattle_AllyFighters
    I(0xad2510) = enemy_fighters; // g_SpaceBattle_EnemyFighters
    I(0xabeba0) = own;            // g_SpaceBattle_OwnStrength
    I(0xad2550) = ally;           // g_SpaceBattle_AllyStrength
    I(0xad24fc) = enemy;          // g_SpaceBattle_EnemyStrength
}

// The retreat confirmation (g_SpaceBattle_RetreatConfirmOpen 0xabe5fc, opened by the
// retreat button), SpaceBattle_Draw's part before UpdateWeaponButtons: on the left
// button's release, a release on the first line (x 401..width x 6 + 399, y
// 0x18a..0x196) sends the retreat (0x72) unless a tutorial waits for a click (the
// second test, y below 0x198 or above 0x1a4, always holds there), and the
// confirmation closes; while the button is held, its panel at layer 2. The width
// (g_SpaceBattle_RetreatConfirmWidth 0x707e40) is the last drawn one.
void SpaceBattle::retreat_confirm_input()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const int width = I(0x707e40);
    if (!B(kLeftDown)) {
        if (!B(0xabe5fc))
            return;
        const int mx = I(kMouseX), my = I(kMouseY);
        if (400 < mx && mx < width * 6 + 400) {
            const bool first = 0x189 < my && my < 0x197;
            if ((my < 0x198 || 0x1a4 < my) && first && !B(0xbc8198)) // g_TutorialWaitClickFlag
                sync_multiplayer_state(game_, 0x72, I(kPlayer), {I(kBattleIndex)});
        }
        B(0xabe5fc) = 0;
    } else if (B(0xabe5fc)) {
        int32_t& layer = I(0x6d1718); // g_UIPrim_Layer
        layer = 2;
        prims_.panel(400, 0x17c, width * 6, 0x2c, 0, 0x14, 0x1e, 0x3c, 0, 0xf, 0x19, 0x1e, false, 0, 0, 0, 0);
        layer = 1;
    }
}

// SpaceBattle_DrawRetreatConfirm (0x56dac0), at the draw's end while the confirmation
// is open: the question (text 0xb/1/1, its length + 1 the width) at 400, 0x17f, and the
// two answers (3/4/2, 3/4/3) centred below it, the one under the mouse in colour 2
void SpaceBattle::draw_retreat_confirm()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const std::string question = game_.text.get(0xb, 1, 1);
    const int width = static_cast<int>(question.size()) + 1;
    I(0x707e40) = width; // g_SpaceBattle_RetreatConfirmWidth
    const int mx = I(kMouseX), my = I(kMouseY);
    int hover = 0;
    if (0x190 < mx && mx < width * 6 + 400) {
        if (0x189 < my && my < 0x197)
            hover = 1;
        if (0x197 < my && my < 0x1a5)
            hover = 2;
    }
    text_.draw(question.c_str(), 400, 0x17f, width, 2, 5, 2);
    text_.draw(game_.text.get(3, 4, 2).c_str(), width * 3 + 400, 0x18b, width, 3, 7, hover == 1 ? 2 : 1);
    text_.draw(game_.text.get(3, 4, 3).c_str(), width * 3 + 400, 0x199, width, 3, 7, hover == 2 ? 2 : 1);
}

// SpaceBattle_UpdateMarkerFades (0x58b2f0)(dt), each drawn frame: the selection and
// hover markers' fades of the objects (+0x184 since selected, +0x188 since
// deselected, +0x18c since a guard came, each up to 1000) and of the guns (+0x8c,
// +0x90, +0x10, +0x94). Each object's +0x190 and each gun's +0x9c are first cleared,
// then set to a selected object guarding it (+0x15c 3, +0x154 the gun: +0x158 1 into
// its +0x190, 2 into its +0x9c), and a selected gun's target (+0x98) gets the gun in
// its +0x190.
// The object's +0x190 is the simulation's nearest attacker (FindNearestAttackers),
// read by the objects' turn (SpaceBattle_PlaceObjectModel) and the wings' escort: as in the
// original, the draw of a watched battle overwrites it (with 0 or a gun's address).
// A changed selection resets +0x184 and +0x188 (to 0); deselected, only +0x188. Over
// 1000 the object's two counters go back to 1000; the guns' stop at 1000.
void SpaceBattle::update_marker_fades(uint32_t b, int dt)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const int n = I(b + 0xc28);
    const int guns = I(b + 0xc90);
    const auto object = [&](int k) { return static_cast<uint32_t>(I(b + 0xc20)) + static_cast<uint32_t>(k) * 600; };
    const auto gun = [&](int k) { return static_cast<uint32_t>(I(b + 0xc94)) + static_cast<uint32_t>(k) * 0xa8; };
    for (int k = 0; k < n; k++)
        I(object(k) + 400) = 0;
    for (int k = 0; k < guns; k++)
        I(gun(k) + 0x9c) = 0;
    for (int k = 0; k < n; k++) {
        const uint32_t o = object(k);
        if (!B(o))
            continue;
        const uint8_t selected = B(o + 0x181);
        if (B(o + 0x182) != selected) {
            if (selected == 0) {
                I(o + 0x188) = 0;
            } else {
                I(o + 0x184) = 0;
                I(o + 0x188) = 0;
            }
            B(o + 0x182) = selected;
        }
        I(o + 0x184) += dt;
        if (1000 < I(o + 0x184))
            I(o + 0x184) = 1000;
        if (selected == 0) {
            I(o + 0x188) += dt;
            if (1000 < I(o + 0x188))
                I(o + 0x188) = 1000;
        }
        const uint32_t target = static_cast<uint32_t>(I(o + 0x154));
        if (I(o + 0x15c) == 3 && target != 0 && selected) {
            if (I(o + 0x158) == 1)
                I(target + 400) = static_cast<int32_t>(o);
            if (I(o + 0x158) == 2)
                I(target + 0x9c) = static_cast<int32_t>(o);
        }
    }
    for (int k = 0; k < guns; k++) {
        const uint32_t g = gun(k);
        if (I(g + 0x84) == 0)
            continue;
        const uint8_t selected = B(g + 0x89);
        if (B(g + 0x8a) != selected) {
            if (selected)
                I(g + 0x8c) = 0;
            I(g + 0x90) = 0;
            B(g + 0x8a) = selected;
        }
        I(g + 0x8c) += dt;
        if (1000 < I(g + 0x8c))
            I(g + 0x8c) = 1000;
        if (selected == 0) {
            I(g + 0x90) += dt;
            if (1000 < I(g + 0x90))
                I(g + 0x90) = 1000;
        }
        if (I(g + 0x10) != 0) {
            I(g + 0x10) += dt;
            if (1000 < I(g + 0x10))
                I(g + 0x10) = 1000;
        }
        if (I(g + 0x98) != -1 && selected)
            I(object(I(g + 0x98)) + 400) = static_cast<int32_t>(g);
    }
    for (int k = 0; k < n; k++) {
        const uint32_t o = object(k);
        if (I(o + 400) == 0) {
            I(o + 0x18c) = 0;
        } else {
            I(o + 0x18c) += dt;
            if (1000 < I(o + 0x18c))
                I(o + 0x18c) = 1000;
        }
    }
    for (int k = 0; k < guns; k++) {
        const uint32_t g = gun(k);
        if (I(g + 0x9c) == 0) {
            I(g + 0x94) = 0;
        } else {
            I(g + 0x94) += dt;
            if (1000 < I(g + 0x94))
                I(g + 0x94) = 1000;
        }
    }
}

// SpaceBattle_PickSelectionModel (0x576410)(battle): the selection model wanted
// (g_SpaceBattle_SelModelWanted 0xabebb4): the largest type x 12 + class (+4, +8) of
// the selected objects; else the largest 50000 + building of the selected guns; else
// 5000 (none selected)
void SpaceBattle::pick_selection_model(uint32_t b)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    int32_t& wanted = I(0xabebb4);
    wanted = -1;
    if (0 < I(b + 0xc28)) {
        for (int k = 0; k < I(b + 0xc28); k++) {
            const uint32_t o = static_cast<uint32_t>(I(b + 0xc20)) + static_cast<uint32_t>(k) * 600;
            const int v = I(o + 8) + I(o + 4) * 0xc;
            if (B(o) && B(o + 0x181) && wanted < v)
                wanted = v;
        }
        if (wanted != -1)
            return;
    }
    if (0 < I(b + 0xc90)) {
        for (int k = 0; k < I(b + 0xc90); k++) {
            const uint32_t g = static_cast<uint32_t>(I(b + 0xc94)) + static_cast<uint32_t>(k) * 0xa8;
            const int v = I(g + 0x84) + 50000;
            if (I(g + 0x84) != 0 && B(g + 0x89) && wanted < v)
                wanted = v;
        }
        if (wanted != -1)
            return;
    }
    wanted = 5000;
}

// SpaceBattle_UpdateSelectionModel (0x5706e0), at the draw's start: when the wanted
// model (0xdf in the battle editor) is not the one shown (g_SpaceBattle_SelModelShown
// 0xabe5ac), the old one goes and the new one is loaded into the selection group
// (g_SpaceBattle_SelModelGroup): 5000 vad11.xvb (vector\spacewar); a ship type x 12 +
// class its ship template (g_SpaceBattle_ShipTemplates_Array 0x6fbe70, by 0x30; class
// 8 and above from vector\talalmanyok); 50000 + building the gun's item model
// (g_Research_TechModelFile 0x6e8434; items 0x71 and 0x73 swapped), none for an empty
// building; -1 nothing. At scale 0.03 in view space, flag 0x2000000 (no near clip),
// turned a quarter, at (-545, 365, -1100); its matrix kept
// (g_SpaceBattle_SelModelMatrix). Each frame it takes the kept matrix, which turns by
// 0.05, and fades in with the battle (1 - g_SpaceBattle_EnterProgress).
void SpaceBattle::update_selection_model()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    int32_t& wanted = I(0xabebb4);     // g_SpaceBattle_SelModelWanted
    int32_t& shown = I(0xabe5ac);      // g_SpaceBattle_SelModelShown
    if (m.at<uint8_t>(kEditorMode))
        wanted = 0xdf;
    if (wanted != shown) {
        if (sel_model_)
            Scene::unregister(sel_model_);
        sel_model_ = Handle{};
        const int w = wanted;
        int type = 0, cls = 0;
        bool load = true;
        std::string name;
        if (w == 5000) {
            type = 1;
            cls = -1;
        } else if (w < 50000) {
            type = w / 0xc;
            cls = w % 0xc;
        } else {
            type = -1;
            cls = w - 50000;
        }
        if (w == -1) {
            load = false;
        } else if (type >= 0) {
            if (cls < 8) {
                assets_.vector_folder = mem_cstr(m, 0x707ea4, 0x14); // "vector/spacewar"
                assets_.texture_folder = mem_cstr(m, 0x707eb8, 0x14);
            } else {
                assets_.vector_folder = mem_cstr(m, 0x707e78, 0x14); // "vector/talalmanyok"
                assets_.texture_folder = mem_cstr(m, 0x707e8c, 0x18);
            }
        } else {
            assets_.texture_folder = mem_cstr(m, 0x707e4c, 0x18);
            assets_.vector_folder = mem_cstr(m, 0x707e64, 0x14);
        }
        if (load) {
            if (cls == -1) {
                name = mem_cstr(m, 0x707ecc, 0x10); // vad11.xvb
            } else if (type < 0) {
                const unsigned building = game_.buildings.at(static_cast<std::size_t>(I(battle() + 0x1f78)))
                                              .at(static_cast<std::size_t>(cls))
                                              .type();
                if (building == 0) {
                    load = false;
                } else {
                    unsigned item = m.at<uint8_t>(0x6a2288 + building * 0x24); // g_BuildingTypeData
                    if (item == 0x71)
                        item = 0x73; // (g_Research_TechModelFile_Index115)
                    else if (item == 0x73)
                        item = 0x71;
                    name = mem_cstr(m, m.at<uint32_t>(0x6e8434 + item * 4), 0x20);
                }
            } else {
                name = mem_cstr(m, 0x6fbe70 + static_cast<uint32_t>(cls + type * 0xc) * 0x30, 0x10);
            }
        }
        if (load) {
            if (auto model = scene_.load_model(name)) {
                sel_model_ = scene_.create_scaled(model, starmap_->sel_model_group(), bits_float(0x3cf5c28f)); // 0.03
                Scene::force_on(sel_model_, 0x2000000);
                Scene::set_world(sel_model_, false);
                Scene::set_rotation(sel_model_, kHalfPi, 0, 0);
                Scene::set_position(sel_model_, -545.0f, 365.0f, -1100.0f);
                Scene::set_hidden(sel_model_, false);
                std::memcpy(sel_matrix_, sel_model_->rot, sizeof sel_matrix_); // GetObjectMatrix
            }
        }
        shown = wanted;
    }
    if (sel_model_) {
        Scene::set_rotation_matrix(sel_model_, sel_matrix_);
        float turned[9];
        compose_rotation(sel_matrix_, turned, bits_float(0x3d4ccccd), 0.0f); // 0.05
        std::memcpy(sel_matrix_, turned, sizeof sel_matrix_);
        Scene::set_transparency(sel_model_, 1.0f - m.at<float>(0xb821f4)); // g_SpaceBattle_EnterProgress
    }
}

// SpaceBattle_UpdateHeightMarker (0x58a8b0)(battle). While a move's height is being
// set (+0x1d31): the height marker (+0x1be8) shown, turned a quarter; line 0 of the
// line buffer (+0xc1c) laid across the grid along x at the target's (+0x1d74, +0x1d78),
// from -((n/2 - 1) + 0.2) to (n/2 + 1) cells (n the grid's depth +0x818, cells +0x80c),
// colour 0xffff; the mouse's y (+0x1d50) taken as a fraction along it on screen,
// turned into a depth fraction (Perspective_ScreenToDepthFraction 0x4f7e30), and the
// x there snapped to the collision grid's cells (x clamped to 1..depth-2); the target
// (+0x1d7c..+0x1d84) set to the cells' places, the marker at the snapped x and the
// target's y and z as they were. Otherwise line 0 is zeroed and the marker hidden.
void SpaceBattle::update_height_marker(uint32_t b)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const uint32_t l = m.at<uint32_t>(b + 0xc1c);
    if (!m.at<uint8_t>(b + 0x1d31)) {
        for (uint32_t i = 0; i < 8; i++)
            m.at<uint32_t>(l + i * 4) = 0;
        if (markers_[0])
            Scene::set_hidden(markers_[0], true);
        return;
    }
    Handle mk = markers_[0];
    if (mk) {
        Scene::set_hidden(mk, false);
        Scene::set_rotation(mk, 0, kHalfPi, 0);
    }
    const float ty = F(b + 0x1d74), tz = F(b + 0x1d78);
    const float half = static_cast<float>(I(b + 0x818)) / 2.0f;
    F(l) = -(((half - 1.0f) + 0.2f) * F(b + 0x80c));
    F(l + 4) = ty;
    F(l + 8) = tz;
    m.at<uint32_t>(l + 0xc) = 0xffff;
    F(l + 0x10) = (half + 1.0f) * F(b + 0x80c);
    F(l + 0x14) = F(b + 0x1d74);
    F(l + 0x18) = F(b + 0x1d78);
    m.at<uint32_t>(l + 0x1c) = 0xffff;
    // Camera_WorldToView and WorldToScreen on both ends
    const float p0[3] = {F(l), F(l + 4), F(l + 8)}, p1[3] = {F(l + 0x10), F(l + 0x14), F(l + 0x18)};
    float v0[3], v1[3];
    scene_.to_view(p0, v0);
    scene_.to_view(p1, v1);
    const float s0y = -(scene_.focal / v0[2]) * v0[1] + scene_.half_h;
    const float s1y = -(scene_.focal / v1[2]) * v1[1] + scene_.half_h;
    const float t = static_cast<float>((static_cast<double>(s1y) - static_cast<float>(I(b + 0x1d50))) /
                                       (static_cast<double>(s1y) - s0y));
    // Perspective_ScreenToDepthFraction (0x4f7e30)(v1.z, v0.z, t)
    const float a = v1[2], c = v0[2];
    const float f1 = -(scene_.focal / a) * 20.0f;
    const float frac = static_cast<float>(
        (-(static_cast<double>(scene_.focal) / static_cast<float>(((-(scene_.focal / c) * 20.0f - f1) * t + f1) / 20.0f)) - a) /
        (static_cast<double>(c) - a));
    F(b + 0x1d7c) = (F(l) - F(l + 0x10)) * frac + F(l + 0x10);
    F(b + 0x1d80) = ty;
    F(b + 0x1d84) = tz;
    const int gw = m.at<int32_t>(0xbcda68), gh = m.at<int32_t>(0xc0da7c), gd = m.at<int32_t>(0xc0da80);
    const int ix = static_cast<int>((static_cast<double>(F(b + 0x804) / 2.0f) + F(b + 0x1d80)) / F(b + 0x804) + static_cast<float>(gw / 2));
    const int iy = static_cast<int>((static_cast<double>(F(b + 0x808) / 2.0f) + F(b + 0x1d84)) / F(b + 0x808) + static_cast<float>(gh / 2));
    int iz = static_cast<int>((static_cast<double>(F(b + 0x80c) / 2.0f) + F(b + 0x1d7c)) / F(b + 0x80c) + static_cast<float>(gd / 2));
    if (iz < 1)
        iz = 1;
    if (gd - 2 < iz)
        iz = gd - 2;
    F(b + 0x1d7c) = static_cast<float>(iz - gd / 2) * F(b + 0x80c);
    F(b + 0x1d80) = static_cast<float>(ix - gw / 2) * F(b + 0x804);
    F(b + 0x1d84) = static_cast<float>(iy - gh / 2) * F(b + 0x808);
    if (mk)
        Scene::set_position(mk, F(b + 0x1d7c), ty, tz);
}

void SpaceBattle::set_starmap(Starmap* s)
{
    starmap_ = s;
    s->battle_unit_panel = [this](int x, int y) { draw_unit_panel(x, y); };
    s->battle_selection_info = [this](int x, int y, int flags) { draw_selection_info(x, y, flags); };
}

// SpaceBattle_DrawUnitPanel (0x58f0a0)(battle, x, y), from Starmap_FleetCallback in the
// battle (0x140, 0x22), with the battle's panel (+0x200b): x slides in with +0x200c
// (ftol((1 - it) x 350 + x)). With a selection (+0x2038): for one own ship (+0x2044,
// +0x2048 == 1, live) its design's name, its item's name, its race (the fleet's empire,
// else the battle's +0xc8c) and its fleet's name; then the hit points (+0x2024 of
// +0x2028, "%d%% (%dhp)" with the missing / 15), the shields (+0x201c of +0x2020), the
// count (+0x202c), and with +0x204c and weapons (+0x2018) the reload band (+0x2030 /
// +0x2018: texts 6..10, "-" when negative); for one own ship with a design and +0x204c,
// its weapons (the design's slots 1..+0x4c with a count, at most ten) and counts.
// Texts 0xb/1/0x15..0x1c; font 3, flags 0xc, colours 1 and 0x21.
void SpaceBattle::draw_unit_panel(int x, int y)
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (!m.at<uint8_t>(b + 0x200b))
        return;
    const auto txt = [&](int i) { return game_.text.get(0xb, 1, i); };
    const auto put = [&](const std::string& t, int px, int py, int len, int colour) {
        text_.draw(t.c_str(), px, py, len, 3, 0xc, colour);
    };
    char buf[0x98];
    std::snprintf(buf, sizeof buf, "%s", mem_cstr(m, 0x709da0, 8).c_str()); // "QQQQQ"
    int row = 10;
    const int saved = I(0x6ca1f0); // g_ColorIntensityMultiplier (kept and put back)
    const int px = static_cast<int>((1.0f - F(b + 0x200c)) * 350.0f + static_cast<float>(x));
    if (I(b + 0x2038) != 0) {
        uint32_t obj = 0;
        uint8_t* design = nullptr;
        int item = 0, fleet = -1;
        if (I(b + 0x2044) >= 0 && I(b + 0x2048) == 1 &&
            m.at<uint8_t>(static_cast<uint32_t>(I(b + 0xc20)) + static_cast<uint32_t>(I(b + 0x2044)) * 600)) {
            obj = static_cast<uint32_t>(I(b + 0xc20)) + static_cast<uint32_t>(I(b + 0x2044)) * 600;
            item = I(obj + 0x10);
            const int unit = I(m.at<uint32_t>(obj + 0x28));
            fleet = unit < 0 ? -1 : static_cast<int16_t>(game_.fleet_unit(unit)[0] | (game_.fleet_unit(unit)[1] << 8));
            design = unit_design(game_, I(obj + 0x1c8), I(obj + 0xc));
        }
        if (I(b + 0x2038) == 1 && obj && I(obj + 0x14) != 0 && m.at<uint8_t>(obj)) {
            put(txt(0x15), px + 10, y + 10, 8, 1);
            put(design ? std::string(reinterpret_cast<const char*>(design)) : std::string(), px + 0x62, y + 10, 0x1a, 0x21);
            put(txt(0x16), px + 10, y + 0x1a, 0xb, 1);
            put(item_name(game_, item), px + 0x62, y + 0x1a, 0x1a, 0x21);
            put(txt(0x17), px + 10, y + 0x2a, 0xb, 1);
            put(race_name(game_, fleet == -1 ? I(b + 0xc8c) : game_.fleet(fleet)[0x15]), px + 0x62, y + 0x2a, 0x1a, 0x21);
            put(txt(0x18), px + 10, y + 0x3a, 0xb, 1);
            if (fleet != -1)
                put(std::string(reinterpret_cast<const char*>(game_.fleet(fleet))), px + 0x62, y + 0x3a, 0x1a, 0x21);
            row = 0x4a;
        }
        if (I(b + 0x2028) == 0)
            std::snprintf(buf, sizeof buf, "%s", mem_cstr(m, 0xad2594, 4).c_str());
        else
            std::snprintf(buf, sizeof buf, mem_cstr(m, 0x709da8, 12).c_str(), (I(b + 0x2024) * 100) / I(b + 0x2028),
                          (I(b + 0x2028) - I(b + 0x2024)) / 0xf);
        put(txt(0x19), px + 10, row + y, 0xb, 1);
        put(buf, px + 0x62, row + y, 0x1a, 0x21);
        if (I(b + 0x2018) == 0)
            std::snprintf(buf, sizeof buf, "%s", mem_cstr(m, 0xad2598, 4).c_str());
        else if (I(b + 0x2020) == 0)
            std::snprintf(buf, sizeof buf, "%s", mem_cstr(m, 0x709dbc, 4).c_str());
        else
            std::snprintf(buf, sizeof buf, mem_cstr(m, 0x709db4, 8).c_str(), 100 - (I(b + 0x201c) * 100) / I(b + 0x2020));
        put(txt(0x1a), px + 10, row + 0x10 + y, 0xb, 1);
        put(buf, px + 0x62, row + 0x10 + y, 0x1a, 0x21);
        std::snprintf(buf, sizeof buf, mem_cstr(m, 0x709dc0, 4).c_str(), I(b + 0x202c));
        put(txt(0x1b), px + 10, row + 0x20 + y, 0xb, 1);
        put(buf, px + 0x62, row + 0x20 + y, 0x1a, 0x21);
        int next = row + 0x30;
        if (I(b + 0x204c) != 0 && I(b + 0x2018) != 0) {
            const int w = I(b + 0x2018);
            if (0.0f <= static_cast<float>(I(b + 0x2030)) / static_cast<float>(w)) {
                const int band = I(b + 0x2030) / w;
                const int t = band < 4 ? 6 : band < 0x10 ? 7 : band < 0x1e ? 8 : band < 0x32 ? 9 : 10;
                std::snprintf(buf, sizeof buf, "%s", txt(t).c_str());
            } else {
                std::snprintf(buf, sizeof buf, "%s", mem_cstr(m, 0x709dc4, 4).c_str());
            }
            put(txt(0x1c), px + 10, next + y, 0xb, 1);
            put(buf, px + 0x62, next + y, 0x1a, 0x21);
            next = row + 0x40;
        }
        if (I(b + 0x203c) == 1 && obj && I(obj + 0x14) != 0 && I(obj + 0xc) != 0 && I(b + 0x204c) != 0 && design) {
            int shown = 1;
            int py = next + 0x10 + y;
            const int slots = static_cast<int>(design[0x4c]) | (design[0x4d] << 8) | (design[0x4e] << 16) | (design[0x4f] << 24);
            for (int i = 1; i <= slots; i++) {
                if (shown < 0xb && design[0x5d + i] != 0) {
                    put(item_name(game_, design[0x50 + i]), px + 10, py, 0x1e, 1);
                    text_.draw(std::to_string(design[0x5d + i]).c_str(), px + 0x104, py, 3, 3, 0xe, 0x21); // DrawInt
                    py += 0x10;
                    shown++;
                }
            }
        }
    }
    I(0x6ca1f0) = saved;
}

// DrawHealthBar (0x408660)(value, max, x, y, w, alpha): a box (w x 5, colour 0), and
// inside it (w - 2) x value / max by 3 in 7 above a half, 3 above a quarter, else 6
void SpaceBattle::health_bar(int value, int max, int x, int y, int w, int alpha)
{
    draw_.box(x, y, w, 5, 0, alpha, false);
    const float f = static_cast<float>(value) / static_cast<float>(max);
    const int colour = f <= 0.5f ? (f <= 0.25f ? 6 : 3) : 7;
    draw_.box(x + 1, y + 1, static_cast<int>(static_cast<float>(w - 2) * f), 3, colour, alpha, false);
}

// SpaceBattle_DrawSelectionInfo (0x58e410)(battle, x, y, flags), from SelectionInfo_Draw
// in the battle (0x32, 0x1a8, 0); it fades in with the battle (intensity ftol(entry x
// 100)). With a selection (+0x2044): of guns (+0x2048 == 2, +0x2040 of them) the
// gun's item name for one, "%d ..." (0xb/1/0xd) for more, the battle's race (+0xc8c),
// the count (0xe), 0xf and the hit points' bar (+0x2024 of +0x2028); of ships
// (+0x203c) one's design and item names or "%d ..." (5), the race (the guns' battle
// race, the ship's +0x1c8, else empire 1), "%d ... %s" (0xb) with the reload band
// (as the unit panel's; "" without +0x204c, "-" when negative), 0xc and the bar.
// Without +0x2038: the totals (0x10..0x14): strength (own, ally, the enemy's when it
// has any) in units, K or M by the largest, ships, fighters, and the fighters' attack
// slider (a red-green bar 0x71 x 3, its knob at slider x 0x71 / 100).
void SpaceBattle::draw_selection_info(int x, int y, int flags)
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    const auto txt = [&](int i) { return game_.text.get(0xb, 1, i); };
    const auto put = [&](const std::string& t, int px, int py, int len, int font, int f, int colour) {
        text_.draw(t.c_str(), px, py, len, font, f, colour); // DrawFormattedText
    };
    const auto fmt = [&](const std::string& f, auto... v) {
        char out[0x98];
        std::snprintf(out, sizeof out, f.c_str(), v...);
        return std::string(out);
    };
    std::string band = mem_cstr(m, 0x709d78, 4); // " "
    const int saved = I(0x6ca1f0);
    const float p = m.at<float>(0xb821f4); // g_SpaceBattle_EnterProgress
    I(0x6ca1f0) = static_cast<int>(p * 100.0f);
    const int alpha = static_cast<int>(p * 255.0f);
    const int fl = flags + 0xc;
    const int sel = I(b + 0x2044);
    const auto bar = [&] { health_bar(I(b + 0x2028) - I(b + 0x2024), I(b + 0x2028), x + 0x2c, y + 0x29, 0x42, alpha); };
    if (sel == -1 || I(b + 0x203c) == 0) {
        if (sel != -1 && I(b + 0x2040) != 0 && I(b + 0x2048) == 2) {
            std::string name = mem_cstr(m, 0xad258c, 4);
            if (I(b + 0x2040) == 1) {
                const uint32_t gun = static_cast<uint32_t>(I(b + 0xc94)) + static_cast<uint32_t>(sel) * 0xa8;
                const unsigned building = game_.buildings.at(static_cast<std::size_t>(I(b + 0x1f78)))
                                              .at(static_cast<std::size_t>(I(gun + 0x84)))
                                              .type();
                name += item_name(game_, m.at<uint8_t>(0x6a2288 + building * 0x24));
            }
            if (1 < I(b + 0x2040) + I(b + 0x203c))
                name = fmt(txt(0xd), I(b + 0x2040) + I(b + 0x203c));
            put(name, x, y + 3, 0x13, 2, fl, 3);
            put(race_name(game_, I(b + 0xc8c)), x, y + 0x17, 0x13, 1, fl, 0x21);
            if (I(b + 0x2018) != 0 && I(b + 0x2028) != 0) {
                put(fmt(txt(0xe), I(b + 0x202c)), x, y + 0x20, 0x13, 1, fl, 0x21);
                put(fmt(txt(0xf)), x, y + 0x29, 0x13, 1, fl, 0x21);
                bar();
            }
        }
    } else {
        std::string name = mem_cstr(m, 0xad2584, 4);
        if (I(b + 0x203c) + I(b + 0x2040) < 2) {
            const uint32_t obj = static_cast<uint32_t>(I(b + 0xc20)) + static_cast<uint32_t>(sel) * 600;
            const bool one = I(b + 0x203c) == 1 && I(obj + 0x14) != 0 && I(m.at<uint32_t>(obj + 0x28)) != 0;
            if (one)
                name += reinterpret_cast<const char*>(unit_design(game_, I(obj + 0x1c8), I(obj + 0xc)));
            put(name, x, y + 3, 0x13, 2, fl, 3);
            if (one) // (+0x2044 != -1 is already so)
                put(item_name(game_, I(obj + 0x10)), x, y + 0xc, 0x13, 2, fl, 0x21);
        } else {
            put(fmt(txt(5), I(b + 0x2040) + I(b + 0x203c)), x, y + 3, 0x13, 2, fl, 3);
        }
        int e = 1;
        if (I(b + 0x2048) == 2)
            e = I(b + 0xc8c);
        else if (I(b + 0x2048) == 1 && -1 < sel)
            e = I(static_cast<uint32_t>(I(b + 0xc20)) + 0x1c8 + static_cast<uint32_t>(sel) * 600);
        put(race_name(game_, e), x, y + 0x17, 0x13, 1, fl, 0x21);
        if (I(b + 0x2018) != 0 && I(b + 0x2028) != 0) {
            const int w = I(b + 0x2018);
            if (I(b + 0x204c) == 0)
                band = mem_cstr(m, 0xad2588, 4);
            else if (static_cast<float>(I(b + 0x2030)) / static_cast<float>(w) < 0.0f)
                band = mem_cstr(m, 0x709d7c, 4); // "-"
            else {
                const int r = I(b + 0x2030) / w;
                band = txt(r < 4 ? 6 : r < 0x10 ? 7 : r < 0x1e ? 8 : r < 0x32 ? 9 : 10);
            }
            put(fmt(txt(0xb), I(b + 0x202c), band.c_str()), x, y + 0x20, 0x13, 1, fl, 0x21);
            put(fmt(txt(0xc)), x, y + 0x29, 0x13, 1, fl, 0x21);
            bar();
        }
    }
    if (I(b + 0x2038) != 0) {
        I(0x6ca1f0) = saved;
        return;
    }
    const int own_s = I(0xabeba0), ally_s = I(0xad2550), enemy_s = I(0xad24fc);
    const bool enemy = enemy_s != 0 || I(0xabd604) != 0 || I(0xad2510) != 0;
    int top = own_s < ally_s ? ally_s : own_s;
    if (top < enemy_s)
        top = enemy_s;
    int unit = 1;
    if (9999 < top)
        unit = top < 0xf3e59 ? 1000 : 1000000;
    const std::string suffix = mem_cstr(m, unit == 1 ? 0xad2590 : unit == 1000 ? 0x709d80 : 0x709d84, 4); // "", "K", "M"
    put(txt(0x10), x, y + 3, 0x13, 2, fl, 3);
    put(fmt(txt(0x11)), x, y + 0xe, 0x13, 1, fl, 0x21);
    const int fl2 = flags + 0xe;
    put(fmt(mem_cstr(m, 0x709d88, 8), own_s / unit, suffix.c_str()), x + 0x2a, y + 0xe, 4, 1, fl2, 0x29);
    put(fmt(mem_cstr(m, 0x709d90, 8), ally_s / unit, suffix.c_str()), x + 0x42, y + 0xe, 4, 1, fl2, 0x2a);
    if (enemy)
        put(fmt(mem_cstr(m, 0x709d98, 8), enemy_s / unit, suffix.c_str()), x + 0x5a, y + 0xe, 4, 1, fl2, 0x21);
    put(txt(0x12), x, y + 0x17, 0x13, 1, fl, 0x21);
    put(std::to_string(I(0xabebb0)), x + 0x2a, y + 0x17, 4, 1, fl2, 0x29); // DrawText_Number
    put(std::to_string(I(0xabd5fc)), x + 0x42, y + 0x17, 4, 1, fl2, 0x2a);
    if (enemy)
        put(std::to_string(I(0xabd604)), x + 0x5a, y + 0x17, 4, 1, fl2, 0x21);
    put(txt(0x13), x, y + 0x20, 0x13, 1, fl, 0x21);
    put(std::to_string(I(0xabebbc)), x + 0x2a, y + 0x20, 4, 1, fl2, 0x29);
    put(std::to_string(I(0xabe5a8)), x + 0x42, y + 0x20, 4, 1, fl2, 0x2a);
    if (enemy)
        put(std::to_string(I(0xad2510)), x + 0x5a, y + 0x20, 4, 1, fl2, 0x21);
    const int slider = I(0xad14e8); // g_SpaceBattle_FighterAttackSlider
    const uint32_t u = static_cast<uint32_t>((slider * 0x7f) / 100);
    const uint32_t colour = (static_cast<uint32_t>(alpha) << 8 | u) << 16 | (0x7f00 - (u << 8));
    draw_.colored_rect(x, y + 0x2a, 0x71, 3, colour, false);
    const int kx = (slider * 0x71) / 100 + x;
    draw_.box(kx - 1, y + 0x28, 3, 7, 2, alpha, false);
    draw_.box(kx, y + 0x29, 1, 5, 0, alpha, false);
    put(txt(0x14), x, y + 0x29, 0x13, 1, fl, 0x21);
    I(0x6ca1f0) = saved;
}

// SpaceBattle_DrawProjectileMarkers (0x56df60), the callback of the planet's second
// cloud layer (+0x16e4): with the scene up (+0x1f7c), each gun with a building (+0x84)
// and hit points (+0x10) in front of the camera, at its place times the scene's scale
// (+0x1fd8) on screen: with +0xa0 at most 1 four corner brackets 9000 / hit points - 7
// out (eight bars 10 x 1, DrawRotoSprite 0x4fdce0 from the list +0x1ca4), else a circle
// of radius 10 in 12 lines (DrawCircle3D_Additive 0x5015d0, DrawLine3D_Additive
// 0x4fec10). White for the player's planet (+0xc8c == +0xc3c), else red; alpha
// 255 - (1 - g_Starmap_ZoomOutLevel) x 191. Additive (each colour times 255 less its
// alpha / 256), Z off.
void SpaceBattle::draw_gun_markers()
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (!m.at<uint8_t>(b + 0x1f7c))
        return;
    const float z1 = 1.0f - m.at<float>(0x70bcbc); // g_Starmap_ZoomOutLevel
    const uint32_t a = static_cast<uint32_t>(static_cast<int>(255.0f - z1 * 191.0f));
    const uint32_t colour = a << 24 | (I(b + 0xc8c) == I(b + 0xc3c) ? 0xffffffu : 0xff0000u);
    const auto add = [](uint32_t c) {
        const uint32_t k = 0xff - (c >> 24);
        return 0xff000000u | ((((c >> 16) & 0xff) * k >> 8) << 16) | ((((c >> 8) & 0xff) * k >> 8) << 8) | ((c & 0xff) * k >> 8);
    };
    RenderState rs;
    rs.blend = true;
    rs.src = kOne;
    rs.dst = kOne;
    rs.z_enable = false;
    rs.z_write = false;
    std::vector<TLVertex> rects;
    for (int k = 0; k < I(b + 0xc90); k++) {
        const uint32_t g = static_cast<uint32_t>(I(b + 0xc94)) + static_cast<uint32_t>(k) * 0xa8;
        if (I(g + 0x84) == 0)
            continue;
        // Camera_WorldToScreen
        const float pw[3] = {F(g) * F(b + 0x1fd8), F(g + 4) * F(b + 0x1fd8), F(g + 8) * F(b + 0x1fd8)};
        float v[3];
        scene_.to_view(pw, v);
        const float f = -(scene_.focal / v[2]);
        const float X = f * v[0] + scene_.half_w, Y = f * v[1] + scene_.half_h, Z = v[2];
        if (I(g + 0x10) == 0 || !(Z < 0.0f))
            continue;
        const float s = 9000.0f / static_cast<float>(I(g + 0x10)) + 2.0f - 9.0f;
        if (F(g + 0xa0) <= 1.0f) {
            const float bars[8][4] = {
                {X + s, Y - s, X + s + 10.0f, Y - s + 1.0f}, {X + s, Y - s, X + s - 1.0f, Y - s - 10.0f},
                {X + s, Y + s, X + s + 10.0f, Y + s - 1.0f}, {X + s, Y + s, X + s - 1.0f, Y + s + 10.0f},
                {X - s, Y + s, X - s - 10.0f, Y + s - 1.0f}, {X - s, Y + s, X - s + 1.0f, Y + s + 10.0f},
                {X - s, Y - s, X - s - 10.0f, Y - s + 1.0f}, {X - s, Y - s, X - s + 1.0f, Y - s - 10.0f},
            };
            // DrawRotoSprite: a rectangle between the corners, the second corner's x
            // side in the first colour (both the same here)
            for (const auto& r : bars) {
                TLVertex q[4];
                const float xs[4] = {r[2], r[2], r[0], r[0]}, ys[4] = {r[1], r[3], r[1], r[3]};
                for (int i = 0; i < 4; i++) {
                    q[i].x = xs[i];
                    q[i].y = ys[i];
                    q[i].z = 0.5f;
                    q[i].rhw = 0.5f;
                    q[i].diffuse = add(colour);
                    q[i].v = static_cast<float>(i & 1);
                }
                for (int i : {0, 1, 2, 1, 2, 3})
                    rects.push_back(q[i]);
            }
        } else {
            const float depth = 1.0f - -(scene_.near_z / Z);
            for (int i = 0; i < 12;) {
                const double a0 = static_cast<double>((static_cast<float>(i) * 6.283f) / 12.0f);
                i++;
                const double a1 = static_cast<double>((static_cast<float>(i) * 6.283f) / 12.0f);
                TLVertex l[2];
                l[0].x = static_cast<float>(std::sin(a0) * 10.0 + X);
                l[0].y = static_cast<float>(std::cos(a0) * 10.0 + Y);
                l[1].x = static_cast<float>(std::sin(a1) * 10.0 + X);
                l[1].y = static_cast<float>(std::cos(a1) * 10.0 + Y);
                for (TLVertex& t : l) {
                    t.z = depth;
                    t.rhw = 1.0f - depth;
                    t.diffuse = add(colour);
                }
                scene_.dev().draw_lines(rs, nullptr, l, 2);
            }
        }
    }
    if (!rects.empty())
        scene_.dev().draw(rs, nullptr, rects.data(), static_cast<int>(rects.size()));
}

} // namespace ig2::ui

namespace ig2::ui {

// SpaceBattle_DrawLineOverlay (0x56fe50), the callback of the world's object +0x1c60:
// with the scene up (+0x1f7c), the minimap's picture of the view. The screen's four
// corners (0, 0), (640, 0), (0, 480), (640, 480) met with the battle's plane
// (+0x1fd8 x +0x844 + +0x1fb4, Camera_ScreenToWorld) and turned by the map's angle
// (+0xc7c): x = (z sin + -y cos) x 94 / (+0x820 - +0x81c) + 321, y = (z cos - -y sin)
// x 94 / the same + 421 (94 and the x span for both). While the battle is being left
// (+0x2008) the corners kept in 0xabe5b0 (16 dwords) are used, else they are kept
// there. All four times (1 - ramp) x 6 + 1, ramp = EaseInOutQuad(g_SpaceBattle_
// LineOverlayRamp / 100) (about the screen's corner, not the box's middle). In the
// viewport 274..367 x 388..454 (640x480 units): four DrawLine2D (colour 2, 255).
// Then the whole screen as the viewport, the box: DrawRotoSprite from (274, 388) to
// (368, 455) in screen pixels (not scaled), colour 0x40200000, no texture, Z off,
// SRCALPHA / INVSRCALPHA with the alpha turned over. The objects' dots: each object
// alive (+0) that is the player's (+0x14) or not hidden (+0x1d7 clear): x = (sin oy
// - cos ox) x s x 94 / (+0x820 - +0x81c) + 321, y = (cos oy + sin ox) x s x 67 /
// (+0x828 - +0x824) + 421, s = (1 - ramp) x 9 + 1; inside 274 < x < 368, 388 < y <
// 455: at ((W - 1) x / 639, (H - 1) y / 479), green 0x8000ff00 for the side +0xc3c,
// else red 0x80ff0000 (DrawObjectArray: triangles of g_Render_DotSize, the alpha made
// 0xff, additive ONE / ONE, Z off). At the end (+0x1f80 above 8500): the screen in
// 0x010101 with alpha max(1, (10000 - +0x1f80) x 255 / 1500), turned over
// (DrawTexturedTriangles_Cull(.., 2, 0), (0, 0)..(640, 480) in screen pixels): a fade
// to black. Its texture is whatever was
// loaded last (g_LastLoadedTextureID); the port draws none, the colour being nearly
// black.
void SpaceBattle::draw_line_overlay()
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (!m.at<uint8_t>(b + 0x1f7c))
        return;
    const auto ease = [](float x) -> float { // EaseInOutQuad
        if (1.0f < x)
            return 1.0f;
        if (x < 0.5f)
            return x * x + x * x;
        const float y = (1.0f - x) * (1.0f - x);
        return 1.0f - (y + y);
    };
    const float e = ease(static_cast<float>(I(0xad255c)) / 100.0f); // g_SpaceBattle_LineOverlayRamp
    const double ang = static_cast<double>(F(b + 0xc7c));
    const float sn = static_cast<float>(std::sin(ang)), cs = static_cast<float>(std::cos(ang));
    // the corners: 4 entries of 16 bytes (x, y, two dwords unset)
    float corners[16] = {};
    const float pts[4][2] = {{0.0f, 0.0f}, {640.0f, 0.0f}, {0.0f, 480.0f}, {640.0f, 480.0f}};
    for (int k = 0; k < 4; k++) {
        float w[3];
        screen_to_world(pts[k][0], pts[k][1], F(b + 0x1fd8) * F(b + 0x844) + F(b + 0x1fb4), w);
        const float u = -w[1];
        const float span = F(b + 0x820) - F(b + 0x81c);
        corners[k * 4] = ((w[2] * sn + u * cs) * 94.0f) / span + 321.0f;
        corners[k * 4 + 1] = ((w[2] * cs - u * sn) * 94.0f) / span + 421.0f;
    }
    if (m.at<uint8_t>(b + 0x2008)) {
        for (int i = 0; i < 16; i++)
            corners[i] = m.at<float>(0xabe5b0 + static_cast<uint32_t>(i) * 4);
    } else {
        for (int i = 0; i < 16; i++)
            m.at<float>(0xabe5b0 + static_cast<uint32_t>(i) * 4) = corners[i];
    }
    const float e1 = 1.0f - e;
    const float k6 = e1 * 6.0f + 1.0f;
    for (int k = 0; k < 4; k++) {
        corners[k * 4] *= k6;
        corners[k * 4 + 1] *= k6;
    }
    const int W = scene_.dev().width(), H = scene_.dev().height();
    I(0x993a30) = (W * 0x112 - 0x112) / 0x27f; // g_Viewport_Left
    I(0x993a2c) = (W * 0x16f - 0x16f) / 0x27f; // g_Viewport_Right
    I(0x993a60) = (H * 0x184 - 0x184) / 0x1df; // g_Viewport_Top
    I(0x993a5c) = (H * 0x1c6 - 0x1c6) / 0x1df; // g_Viewport_Bottom
    I(0x993f2c) = I(0x993a2c) - I(0x993a30) + 1; // g_Viewport_Width
    I(0x993f10) = I(0x993a5c) - I(0x993a60) + 1; // g_Viewport_Height
    const float* c = corners;
    draw_.line(c[0], c[1], c[4], c[5], 2.0f, 0xff);
    draw_.line(c[4], c[5], c[12], c[13], 2.0f, 0xff);
    draw_.line(c[12], c[13], c[8], c[9], 2.0f, 0xff);
    draw_.line(c[8], c[9], c[0], c[1], 2.0f, 0xff);
    I(0x993a30) = 0;
    I(0x993a60) = 0;
    I(0x993a2c) = (W * 0x27f - 0x27f) / 0x27f;
    I(0x993a5c) = (H * 0x1df - 0x1df) / 0x1df;
    I(0x993f10) = I(0x993a5c) + 1;
    I(0x993f2c) = I(0x993a2c) + 1;
    RenderState blend;
    blend.blend = true;
    blend.src = kSrcAlpha;
    blend.dst = kInvSrcAlpha;
    blend.z_enable = false;
    blend.z_write = false;
    {
        // DrawRotoSprite: the alpha turned over (0x40 -> 0xbf)
        const uint32_t col = 0xbf200000u;
        const float xs[4] = {368.0f, 368.0f, 274.0f, 274.0f}, ys[4] = {388.0f, 455.0f, 388.0f, 455.0f};
        TLVertex q[4];
        for (int i = 0; i < 4; i++) {
            q[i].x = xs[i];
            q[i].y = ys[i];
            q[i].z = 0.5f;
            q[i].rhw = 0.5f;
            q[i].diffuse = col;
            q[i].v = static_cast<float>(i & 1);
        }
        const TLVertex tri[6] = {q[0], q[1], q[2], q[1], q[2], q[3]};
        scene_.dev().draw(blend, nullptr, tri, 6);
    }
    {
        const float s = e1 * 9.0f + 1.0f;
        std::vector<TLVertex> dots;
        for (int k = 0; k < I(b + 0xc28); k++) {
            const uint32_t o = static_cast<uint32_t>(I(b + 0xc20)) + static_cast<uint32_t>(k) * 0x258;
            if (!m.at<uint8_t>(o))
                continue;
            if (I(o + 0x14) != I(0x6d2c68) && m.at<uint8_t>(o + 0x1d7) != 0) // g_Player_EmpireID
                continue;
            const float ox = F(o + 0x48), oy = F(o + 0x4c);
            const float a = sn * oy - cs * ox;
            const float bb = cs * oy - -(sn * ox);
            const float X = (s * a * 94.0f) / (F(b + 0x820) - F(b + 0x81c)) + 321.0f;
            const float Y = (s * bb * 67.0f) / (F(b + 0x828) - F(b + 0x824)) + 421.0f;
            if (!(274.0f < X) || !(X < 368.0f) || !(388.0f < Y) || !(Y < 455.0f))
                continue;
            const uint32_t col = I(o + 0x14) != I(b + 0xc3c) ? 0x80ff0000u : 0x8000ff00u;
            // DrawObjectArray: ftol'd places, a triangle of g_Render_DotSize (1 on a
            // usual card), the alpha 0xff; a quarter pixel on for OpenGL's pixel centres
            TLVertex t;
            t.x = static_cast<float>(ftol(static_cast<float>(W - 1) * X / 639.0f)) + 0.25f;
            t.y = static_cast<float>(ftol(static_cast<float>(H - 1) * Y / 479.0f)) + 0.25f;
            t.z = 0.5f;
            t.rhw = 0.5f;
            t.diffuse = col | 0xff000000u;
            dots.push_back(t);
            t.x += 1.0f;
            dots.push_back(t);
            t.x -= 1.0f;
            t.y += 1.0f;
            dots.push_back(t);
        }
        if (!dots.empty()) {
            RenderState add = blend;
            add.src = kOne;
            add.dst = kOne;
            scene_.dev().draw(add, nullptr, dots.data(), static_cast<int>(dots.size()));
        }
    }
    const int t = I(b + 0x1f80);
    if (t != 0 && t > 0x2134) {
        int a = ((0x2710 - t) * 0xff) / 0x5dc;
        if (a < 1)
            a = 1;
        const uint32_t col = static_cast<uint32_t>(0xff - a) << 24 | 0x010101u; // turned over
        TLVertex q[6];
        const float xs[6] = {0, 640, 640, 0, 0, 640}, ys[6] = {0, 0, 480, 0, 480, 480};
        for (int i = 0; i < 6; i++) {
            // DrawTexturedTriangles_Cull takes screen pixels: 640 x 480 of them, the
            // rest of a larger screen left unfaded, as in the original
            q[i].x = xs[i];
            q[i].y = ys[i];
            q[i].z = 0.5f;
            q[i].rhw = 0.5f;
            q[i].diffuse = col;
        }
        scene_.dev().draw(blend, nullptr, q, 6);
    }
}

} // namespace ig2::ui

namespace ig2::ui {

// DrawRotoSprite (0x4fdce0)(list, texture, count, Z, additive). Each entry is two corners
// v0 and v1. The quad is drawn as (v1.x, v0.y), (v1.x, v1.y), (v0.x, v0.y), (v0.x, v1.y),
// indices 0 1 2 and 1 2 3. The two at v1.x take v0's colour and v1's depth; the two at
// v0.x take v1's colour and v0's depth. The depth is 1 - -(near / z), the rhw
// 1 - depth. With ftol(v0.v) 0 the texture's u runs along x (v0.u .. v1.u) and v along
// y (0 .. 1); otherwise u runs along y and v along x (1 at v0.x). Additive: ONE / ONE,
// each colour times (255 - its alpha) / 256, the alpha made 0xff. Else SRCALPHA /
// INVSRCALPHA with the alpha turned over. No fog, no culling, Z not written, Z tested
// with `z`.
void SpaceBattle::draw_roto_sprite(const std::vector<std::array<TLVertex, 2>>& list, TextureRecord* tex, bool z, bool additive)
{
    if (list.empty())
        return;
    std::vector<TLVertex> tris;
    tris.reserve(list.size() * 6);
    for (const auto& e : list) {
        const TLVertex& a = e[0];
        const TLVertex& c = e[1];
        const float d1 = 1.0f - -(scene_.near_z / c.z), d0 = 1.0f - -(scene_.near_z / a.z);
        TLVertex q[4];
        q[0].x = c.x, q[0].y = a.y, q[0].z = d1, q[0].rhw = 1.0f - d1, q[0].diffuse = a.diffuse, q[0].u = c.u, q[0].v = 0.0f;
        q[1].x = c.x, q[1].y = c.y, q[1].z = d1, q[1].rhw = 1.0f - d1, q[1].diffuse = a.diffuse, q[1].u = c.u, q[1].v = 1.0f;
        q[2].x = a.x, q[2].y = a.y, q[2].z = d0, q[2].rhw = 1.0f - d0, q[2].diffuse = c.diffuse, q[2].u = a.u, q[2].v = 0.0f;
        q[3].x = a.x, q[3].y = c.y, q[3].z = d0, q[3].rhw = 1.0f - d0, q[3].diffuse = c.diffuse, q[3].u = a.u, q[3].v = 1.0f;
        if (static_cast<int8_t>(ftol(a.v)) != 0) {
            q[1].u = c.u, q[1].v = 0.0f;
            q[3].u = c.u, q[3].v = 1.0f;
            q[2].u = a.u, q[2].v = 1.0f;
            q[0].u = a.u, q[0].v = 0.0f;
        }
        for (int i : {0, 1, 2, 1, 2, 3})
            tris.push_back(q[i]);
    }
    for (TLVertex& t : tris) {
        const uint32_t al = t.diffuse >> 24;
        if (additive) {
            const uint32_t k = 0xff - al;
            t.diffuse = 0xff000000u | ((((t.diffuse >> 16) & 0xff) * k >> 8) << 16) | ((((t.diffuse >> 8) & 0xff) * k >> 8) << 8) |
                        ((t.diffuse & 0xff) * k >> 8);
        } else {
            t.diffuse = (t.diffuse & 0x00ffffffu) | ((0xff - al) << 24);
        }
    }
    RenderState rs;
    rs.blend = true;
    rs.src = additive ? kOne : kSrcAlpha;
    rs.dst = additive ? kOne : kInvSrcAlpha;
    rs.z_enable = z;
    rs.z_write = false;
    const Texture* t = tex && tex->loaded ? &tex->tex : nullptr;
    scene_.dev().draw(rs, t, tris.data(), static_cast<int>(tris.size()));
}

// 0x500240(points, width, segments, repeats, slide, texture): each point's side vector on
// the screen is the unit normal of the mean of its two segments, on the first one's
// side, times width x the focal scale at its depth; a segment is two triangles. Added
// to the screen, Z tested, the texture along the strip.
void SpaceBattle::draw_bolt_strip(const std::vector<std::array<float, 3>>& points, const std::vector<uint32_t>& colours,
                                  float width, float repeats, float slide)
{
    const int n = static_cast<int>(points.size()) - 1;
    if (n < 1)
        return;
    struct Point {
        float x, y, z, scale, nx, ny;
    };
    const auto unit = [](float& x, float& y) {
        const float len = std::sqrt(x * x + y * y);
        if (len != 0.0f)
            x /= len, y /= len;
    };
    std::vector<Point> p(points.size());
    for (size_t i = 0; i < p.size(); i++) {
        float v[3];
        scene_.to_view(points[i].data(), v);
        const float depth = v[2] - 0.0001f; // g_Render_DepthEpsilon
        p[i].scale = -(scene_.focal / depth);
        p[i].x = p[i].scale * v[0] + scene_.half_w;
        p[i].y = p[i].scale * v[1] + scene_.half_h;
        p[i].z = 1.0f - -(scene_.near_z / depth);
    }
    for (int i = 0; i <= n; i++) {
        Point& q = p[static_cast<size_t>(i)];
        float nx, ny;
        if (i == 0 || i == n) {
            const Point &a = p[static_cast<size_t>(i == 0 ? 0 : n - 1)], &b = p[static_cast<size_t>(i == 0 ? 1 : n)];
            float dx = b.x - a.x, dy = b.y - a.y;
            unit(dx, dy);
            nx = dy, ny = -dx;
        } else {
            const Point &a = p[static_cast<size_t>(i - 1)], &b = p[static_cast<size_t>(i + 1)];
            float ax = a.x - q.x, ay = a.y - q.y, bx = b.x - q.x, by = b.y - q.y;
            unit(ax, ay);
            unit(bx, by);
            nx = (ax + bx) / 2.0f, ny = (ay + by) / 2.0f;
            unit(nx, ny);
            const float ex = nx - ay, ey = ny + ax;
            if (ex * ex + ey * ey < 2.0f)
                nx = -nx, ny = -ny;
        }
        q.nx = nx * (width * q.scale);
        q.ny = ny * (width * q.scale);
    }
    std::vector<TLVertex> tris;
    tris.reserve(static_cast<size_t>(n) * 6);
    for (int i = 0; i < n; i++) {
        TLVertex q[4];
        for (int k = 0; k < 4; k++) {
            const size_t at = static_cast<size_t>(i + k / 2);
            const float side = k % 2 == 0 ? 1.0f : -1.0f;
            q[k].x = p[at].x + side * p[at].nx;
            q[k].y = p[at].y + side * p[at].ny;
            q[k].z = p[at].z;
            q[k].rhw = 1.0f - p[at].z;
            q[k].diffuse = colours[at];
            q[k].u = static_cast<float>(k % 2);
            q[k].v = static_cast<float>(i + k / 2) / static_cast<float>(n) * repeats + slide;
        }
        for (int k : {0, 1, 2, 1, 2, 3})
            tris.push_back(q[k]);
    }
    RenderState rs;
    rs.blend = true;
    rs.src = kOne;
    rs.dst = kOne;
    rs.z_enable = true;
    rs.z_write = false;
    rs.linear = true;
    rs.clamp = false;
    scene_.dev().draw(rs, lightning_ && lightning_->loaded ? &lightning_->tex : nullptr, tris.data(), static_cast<int>(tris.size()));
}

// The bolts' virtual draw (0x65ac70): a curve through the points (Hermite, +0x18 pieces
// a segment, each in its first point's colour; the tangents half the way from the point
// before to the one after), as a strip +0x14 wide, and with +8 a flare +0x28 wide at the
// end (0x500a30: a square facing the screen, added)
void SpaceBattle::draw_bolt(uint32_t b)
{
    const Memory& m = game_.mem;
    const int n = m.at<int32_t>(b + 0x74), pieces = m.at<int32_t>(b + 0x18);
    if (n == 0)
        return;
    std::vector<std::array<float, 3>> p(static_cast<size_t>(n));
    std::vector<uint32_t> c(static_cast<size_t>(n));
    for (uint32_t i = 0; i < p.size(); i++) {
        const uint32_t a = m.at<uint32_t>(b + 0x78) + i * 0x10;
        p[i] = {m.at<float>(a), m.at<float>(a + 4), m.at<float>(a + 8)};
        c[i] = m.at<uint32_t>(a + 0xc);
    }
    const std::array<float, 3> end = p.back();
    if (pieces >= 2 && n >= 3) {
        const size_t last = p.size() - 1;
        std::vector<std::array<float, 3>> tan(p.size()), curve;
        std::vector<uint32_t> colours;
        for (size_t k = 0; k < 3; k++) {
            for (size_t i = 1; i < last; i++)
                tan[i][k] = ((p[i + 1][k] - p[i][k]) - (p[i][k] - p[i - 1][k])) * 0.5f + (p[i][k] - p[i - 1][k]);
            tan[0][k] = (p[1][k] - p[0][k]) * 1.5f - tan[1][k] * 0.5f;
            tan[last][k] = (p[last][k] - p[last - 1][k]) * 1.5f - tan[last - 1][k] * 0.5f;
        }
        for (size_t i = 0; i < last; i++)
            for (int j = 0; j < pieces; j++) {
                const float t = static_cast<float>(j) / static_cast<float>(pieces), t2 = t * t, t3 = t2 * t;
                std::array<float, 3> v;
                for (size_t k = 0; k < 3; k++)
                    v[k] = (t3 - t2) * tan[i + 1][k] + (t3 - (t2 + t2) + t) * tan[i][k] + (t2 * 3.0f - (t3 + t3)) * p[i + 1][k] +
                           (t3 + t3 - t2 * 3.0f + 1.0f) * p[i][k];
                curve.push_back(v);
                colours.push_back(c[i]);
            }
        curve.push_back(p[last]);
        colours.push_back(c[last]);
        p.swap(curve);
        c.swap(colours);
    }
    draw_bolt_strip(p, c, m.at<float>(b + 0x14), m.at<float>(b + 0x1c), m.at<float>(b + 0x38));
    if (!m.at<uint8_t>(b + 8))
        return;
    float v[3];
    scene_.to_view(end.data(), v);
    if (!(v[2] < 0.0f))
        return;
    const float depth = v[2] - 0.0001f, scale = -(scene_.focal / depth), r = scale * m.at<float>(b + 0x28);
    const float x = scale * v[0] + scene_.half_w, y = scale * v[1] + scene_.half_h, z = 1.0f - -(scene_.near_z / depth);
    TLVertex q[4];
    for (int k = 0; k < 4; k++) {
        q[k].x = k < 2 ? x - r : x + r;
        q[k].y = k % 2 == 0 ? y - r : y + r;
        q[k].z = z;
        q[k].rhw = 1.0f - z;
        q[k].diffuse = 0x80ffffff;
        q[k].u = k < 2 ? 0.0f : 1.0f;
        q[k].v = static_cast<float>(k % 2);
    }
    const TLVertex tris[6] = {q[0], q[1], q[2], q[1], q[2], q[3]};
    RenderState rs;
    rs.blend = true;
    rs.src = kOne;
    rs.dst = kOne;
    rs.z_enable = true;
    rs.z_write = false;
    rs.linear = true;
    rs.clamp = false;
    scene_.dev().draw(rs, flare_ && flare_->loaded ? &flare_->tex : nullptr, tris, 6);
}

// SpaceBattle_DrawCombatEffects (0x56e420), with the scene up
void SpaceBattle::draw_combat_effects()
{
    if (!game_.mem.at<uint8_t>(battle() + 0x1f7c))
        return;
    for (uint32_t b : lightning_bolts(game_, battle()))
        draw_bolt(b);
}

// SpaceBattle_DrawHud (0x56e510), the callback of +0x1bd0 (the five effect sets'
// object), with the scene up (+0x1f7c). The colours: with z1 = 1 - g_Starmap_ZoomOut-
// Level, a = ftol(255 - z1 x 127) and a2 = ftol(255 - z1 x 191) as alphas: red
// a|0xff0000, bar red a|0xff4040, green a|0x40ff40, own a2|0xffffff and other
// a2|0xff4040. g_ColorIntensityMultiplier is ftol(EnterProgress x 100) meanwhile.
// - The guns (+0xc94, 0xa8 apart, those with a building +0x84) in front of the camera
//   (Camera_WorldToScreen of the place times +0x1fd8), size s = 20: while being built
//   (+0x8c, +0x90 below 250: f = min(1, +0x8c / 250), g = (250 - +0x90) / 250) or
//   with +0x94 (f = min(1, +0x94 / 250), g = 1), two bars (bar red from x - f s to
//   2 f s times the building's hit points (+4 of the empire's building record
//   0x99e918[+0x1f78] + +0x84 x 32) over its type's (0x6a2290 + type x 36), then
//   green), from y - g s 1.2 - 1 to y - (g s 1.2 - g s / 5) - 1. While being built the
//   four corner brackets too (own or other; s + 9000 / +0x8c - 9 out, (250 - +0x90) x
//   s / 500 long). With +0x94 a red cross (9000 / +0x94 + 11 out, half that long).
//   DrawRotoSprite with szar.bmp (+0x16d4), additive, Z off.
// - The objects (+0xc20, 0x258 apart) alive and in front (GetObjectProperties'
//   drawn place, WorldToScreen), s = Camera_ProjectCoord(the model's radius (+0x214's
//   +0x10) x +0x1fd8 x 1000, z): the same with +0x184 / +0x188 / +0x18c, the bar's
//   fraction the hit points (+0x18 / +0x1c), and a third bar (bar red from the
//   shields' fraction +0x20 / +0x24 on) while the shields are down; the brackets own
//   (+0x14 the side +0xc3c) or other; the cross out from the newly projected size.
//   Then, when selected (+0x181): the group's count (+0x1b0, above 1) at (x + s - 5,
//   y + s - 7) (DrawInt, 5 long, font 2, flags 0xc, colour 3); in the editor its index;
//   with +0x1d5 text 0x1d at (x - s + 1, y + s + 2) (10 long, font 2, flags 0xc, colour
//   6). s is whatever the bars, brackets or cross left; with none of them it is the
//   third value of GetObjectProperties (the object's +0xd4, set 0 when the object is
//   made, no writer found): 0 here. DrawRotoSprite with szar.bmp, additive, Z on.
// - SpaceBattle_DrawCombatEffects (0x56e420): the lightning (draw_bolt). The effect
//   objects of the list +0x2de4 (their virtual draw): not ported.
// - In the editor or while a formation is being chosen (+0x2dd5): each own ship's
//   way points (+0x74, 16 bytes each, +0x2c of them) as (z, x, y) (the original's
//   order) of (cell - the grid's size / 2) x the cell's size (+0x804, +0x808, +0x80c);
//   an arrow (DrawLine3D, 0x80808080, 1 wide, mode 2) from the last point (the ship's
//   place at first, times +0x1fd8) to the way point times +0x1fd8 when the way point is
//   more than 0.01 (squared) from the ship's unscaled place (+0x44). The next arrow
//   starts at that point, scaled only when the arrow was drawn.
void SpaceBattle::draw_hud()
{
    Memory& m = game_.mem;
    const uint32_t b = battle();
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (!m.at<uint8_t>(b + 0x1f7c))
        return;
    const float z1 = 1.0f - F(0x70bcbc);
    const uint32_t a1 = static_cast<uint32_t>(ftol(255.0f - z1 * 127.0f)) << 24;
    const uint32_t a2 = static_cast<uint32_t>(ftol(255.0f - z1 * 191.0f)) << 24;
    const uint32_t red = a1 | 0xff0000u, bar_red = a1 | 0xff4040u, green = a1 | 0x40ff40u;
    const uint32_t own = a2 | 0xffffffu, other = a2 | 0xff4040u;
    const int32_t intensity = I(0x6ca1f0); // g_ColorIntensityMultiplier
    I(0x6ca1f0) = ftol(F(0xb821f4) * 100.0f); // g_SpaceBattle_EnterProgress
    std::vector<std::array<TLVertex, 2>> list;
    const auto entry = [&](float x0, float y0, float u0, float v0, uint32_t c0, float x1, float y1, float u1, float v1, uint32_t c1,
                           float z) {
        std::array<TLVertex, 2> e;
        e[0].x = x0, e[0].y = y0, e[0].z = z, e[0].diffuse = c0, e[0].u = u0, e[0].v = v0;
        e[1].x = x1, e[1].y = y1, e[1].z = z, e[1].diffuse = c1, e[1].u = u1, e[1].v = v1;
        list.push_back(e);
    };
    // the two bars (and the ships' third): `w` is 2 s x the fraction, the bar's width
    // before f
    const auto bars = [&](float X, float Y, float Z, float s, float f, float g, float frac, float w) {
        const float left = X - f * s;
        const float top = static_cast<float>(static_cast<double>(Y) - static_cast<double>(g * s) * 1.2 - 1.0);
        const float t = g * s;
        const float bottom =
            static_cast<float>(static_cast<double>(Y) - (static_cast<double>(t) * 1.2 - static_cast<double>(t) / 5.0) - 1.0);
        const float mid = left + w * f;
        entry(left, top, 0.0f, 0.0f, bar_red, mid, bottom, frac, 0.0f, bar_red, Z);
        entry(mid, top, frac, 0.0f, green, f * s + X, bottom, 1.0f, 0.0f, green, Z);
    };
    // the four corner brackets: eight bars 1 wide, q long, out s from the middle
    const auto brackets = [&](float X, float Y, float Z, float s, float q, uint32_t c) {
        entry(X - s, Y - s, 0.5f, 1.0f, c, X - s + q, Y - s - 1.0f, 0.5f, 1.0f, c, Z);
        entry(X - s, Y - s, 0.5f, 0.0f, c, X - s - 1.0f, Y - s + q, 0.5f, 0.0f, c, Z);
        entry(X + s, Y + s, 0.5f, 1.0f, c, X + s - q, Y + s + 1.0f, 0.5f, 1.0f, c, Z);
        entry(X + s, Y + s, 0.5f, 0.0f, c, X + s + 1.0f, Y + s - q, 0.5f, 0.0f, c, Z);
        entry(X + s, Y - s, 0.5f, 1.0f, c, X + s - q, Y - s - 1.0f, 0.5f, 1.0f, c, Z);
        entry(X + s, Y - s, 0.5f, 0.0f, c, X + s + 1.0f, Y - s + q, 0.5f, 0.0f, c, Z);
        entry(X - s, Y + s, 0.5f, 1.0f, c, X - s + q, Y + s + 1.0f, 0.5f, 1.0f, c, Z);
        entry(X - s, Y + s, 0.5f, 0.0f, c, X - s - 1.0f, Y + s - q, 0.5f, 0.0f, c, Z);
    };
    // the cross: four bars 1 wide, q long, out s from the middle
    const auto cross = [&](float X, float Y, float Z, float s, float q, uint32_t c) {
        entry(X + s, Y, 0.5f, 1.0f, c, X + q + s, Y + 1.0f, 0.5f, 1.0f, c, Z);
        entry(X - s, Y, 0.5f, 1.0f, c, X - s - q, Y + 1.0f, 0.5f, 1.0f, c, Z);
        entry(X, Y + s, 0.5f, 0.0f, c, X + 1.0f, Y + q + s, 0.5f, 0.0f, c, Z);
        entry(X, Y - s, 0.5f, 0.0f, c, X + 1.0f, Y - s - q, 0.5f, 0.0f, c, Z);
    };
    // the bars' f and g from (+a, +b) while building or else +c
    const auto fractions = [](int32_t va, int32_t vb, int32_t vc, float& f, float& g) {
        if (va != 0 && vb < 0xfa) {
            f = static_cast<float>(va) / 250.0f;
            if (!(f <= 1.0f))
                f = 1.0f;
            g = static_cast<float>(0xfa - vb) / 250.0f;
        } else {
            f = static_cast<float>(vc) / 250.0f;
            if (!(f <= 1.0f))
                f = 1.0f;
            g = 1.0f;
        }
    };
    // the guns
    for (int k = 0; k < I(b + 0xc90); k++) {
        const uint32_t gun = static_cast<uint32_t>(I(b + 0xc94)) + static_cast<uint32_t>(k) * 0xa8;
        if (I(gun + 0x84) == 0)
            continue;
        const float pw[3] = {F(gun) * F(b + 0x1fd8), F(gun + 4) * F(b + 0x1fd8), F(gun + 8) * F(b + 0x1fd8)};
        float v[3];
        scene_.to_view(pw, v); // Camera_WorldToScreen
        const float fz = -(scene_.focal / v[2]);
        const float X = fz * v[0] + scene_.half_w, Y = fz * v[1] + scene_.half_h, Z = v[2];
        if (!(Z < 0.0f))
            continue;
        float s = 20.0f;
        const bool building = I(gun + 0x8c) != 0 && I(gun + 0x90) < 0xfa;
        if (building || 0 < I(gun + 0x94)) {
            float f, g;
            fractions(I(gun + 0x8c), I(gun + 0x90), I(gun + 0x94), f, g);
            const uint32_t rec = static_cast<uint32_t>(I(0x99e918 + static_cast<uint32_t>(I(b + 0x1f78)) * 4)) +
                                 static_cast<uint32_t>(I(gun + 0x84)) * 0x20;
            const float frac = static_cast<float>(I(rec + 4)) /
                               static_cast<float>(I(0x6a2290 + static_cast<uint32_t>(m.at<uint8_t>(rec)) * 0x24));
            bars(X, Y, Z, s, f, g, frac, frac * 40.0f);
            if (building) {
                const uint32_t c = I(b + 0xc8c) == I(b + 0xc3c) ? own : other;
                s = 9000.0f / static_cast<float>(I(gun + 0x8c)) - 9.0f + s;
                const float q = static_cast<float>(0xfa - I(gun + 0x90)) * s / 500.0f;
                brackets(X, Y, Z, s, q, c);
            }
        }
        if (0 < I(gun + 0x94)) {
            s = 9000.0f / static_cast<float>(I(gun + 0x94)) + 20.0f - 9.0f;
            cross(X, Y, Z, s, s * 250.0f / 500.0f, red);
        }
    }
    draw_roto_sprite(list, szar_, false, true);
    list.clear();
    // the objects
    struct Label {
        int count, index, x, y, tx, ty;
        bool show_count, show_text;
    };
    std::vector<Label> labels;
    for (int k = 0; k < I(b + 0xc28); k++) {
        const uint32_t o = static_cast<uint32_t>(I(b + 0xc20)) + static_cast<uint32_t>(k) * 0x258;
        if (!m.at<uint8_t>(o))
            continue;
        float sp[3];
        if (!object_screen_place(b, k, sp) || !(sp[2] < 0.0f))
            continue;
        const float X = sp[0], Y = sp[1], Z = sp[2];
        float s = 0.0f; // GetObjectProperties' third value (+0xd4)
        const auto project = [&] { // Camera_ProjectCoord
            const float r = F(static_cast<uint32_t>(I(o + 0x214)) + 0x10) * F(b + 0x1fd8) * 1000.0f;
            return -((scene_.focal * r) / Z);
        };
        const bool building = I(o + 0x184) != 0 && I(o + 0x188) < 0xfa;
        if (building || 0 < I(o + 0x18c)) {
            s = project();
            float f, g;
            fractions(I(o + 0x184), I(o + 0x188), I(o + 0x18c), f, g);
            const float frac = static_cast<float>(I(o + 0x18)) / static_cast<float>(I(o + 0x1c));
            bars(X, Y, Z, s, f, g, frac, frac * s + frac * s);
            if (I(o + 0x20) < I(o + 0x24)) {
                const float r2 = static_cast<float>(I(o + 0x20)) / static_cast<float>(I(o + 0x24));
                const float w = r2 * s + r2 * s;
                const float left = X - f * s;
                const float t = g * s;
                entry(left + w * f, static_cast<float>(static_cast<double>(Y) - static_cast<double>(g * s) * 1.2 - 1.0), r2, 0.0f,
                      bar_red, f * s + X,
                      static_cast<float>(static_cast<double>(Y) - (static_cast<double>(t) * 1.2 - static_cast<double>(t) / 5.0) - 1.0),
                      1.0f, 0.0f, bar_red, Z);
            }
            if (building) {
                const uint32_t c = I(o + 0x14) == I(b + 0xc3c) ? own : other;
                s = 9000.0f / static_cast<float>(I(o + 0x184)) - 9.0f + s;
                const float q = static_cast<float>(0xfa - I(o + 0x188)) * s / 500.0f;
                brackets(X, Y, Z, s, q, c);
            }
            if (0 < I(o + 0x18c)) {
                s = 9000.0f / static_cast<float>(I(o + 0x18c)) - 9.0f + project();
                cross(X, Y, Z, s, s * 250.0f / 500.0f, red);
            }
        }
        if (m.at<uint8_t>(o + 0x181)) {
            Label l{};
            l.count = I(o + 0x1b0);
            l.index = k;
            l.x = ftol(((X + s - 5.0f) * 639.0f) / static_cast<float>(scene_.dev().width() - 1));
            l.y = ftol(((Y + s - 7.0f) * 479.0f) / static_cast<float>(scene_.dev().height() - 1));
            l.tx = ftol(((X - s + 1.0f) * 639.0f) / static_cast<float>(scene_.dev().width() - 1));
            l.ty = ftol(((Y + s + 2.0f) * 479.0f) / static_cast<float>(scene_.dev().height() - 1));
            l.show_count = 1 < l.count;
            l.show_text = m.at<uint8_t>(o + 0x1d5) != 0;
            labels.push_back(l);
        }
    }
    // (the original draws each object's texts in the loop and the list after it; the
    // texts are additive and Z off, the list Z tested: the order only changes which is
    // added first)
    draw_roto_sprite(list, szar_, true, true);
    for (const Label& l : labels) {
        if (l.show_count)
            text_.draw(std::to_string(l.count).c_str(), l.x, l.y, 5, 2, 0xc, 3); // DrawInt
        if (m.at<uint8_t>(0xad2564)) // g_SpaceBattle_EditorMode
            text_.draw(std::to_string(l.index).c_str(), l.x, l.y, 3, 2, 0xc, 3); // DrawInt
        if (l.show_text)
            text_.draw(game_.text.get(0xb, 1, 0x1d).c_str(), l.tx, l.ty, 10, 2, 0xc, 6);
    }
    draw_combat_effects(); // (the +0x2de4 list: not ported)
    if (m.at<uint8_t>(0xad2564) || m.at<uint8_t>(b + 0x2dd5)) {
        for (int k = 0; k < I(b + 0xc28); k++) {
            const uint32_t o = static_cast<uint32_t>(I(b + 0xc20)) + static_cast<uint32_t>(k) * 0x258;
            if (!m.at<uint8_t>(o) || I(o + 0x14) != I(b + 0xc3c))
                continue;
            float prev[3] = {F(o + 0x44) * F(b + 0x1fd8), F(o + 0x48) * F(b + 0x1fd8), F(o + 0x4c) * F(b + 0x1fd8)};
            for (int i = 0; i < I(o + 0x2c); i++) {
                const uint32_t wp = o + 0x74 + static_cast<uint32_t>(i) * 0x10;
                const int32_t gw = I(0xbcda68), gh = I(0xc0da7c), gd = I(0xc0da80); // the collision grid's size
                float p[3];
                p[1] = static_cast<float>(I(wp) - gw / 2) * F(b + 0x804);
                p[2] = static_cast<float>(I(wp + 4) - gh / 2) * F(b + 0x808);
                p[0] = static_cast<float>(I(wp + 8) - gd / 2) * F(b + 0x80c);
                const float dx = p[0] - F(o + 0x44), dy = p[1] - F(o + 0x48), dz = p[2] - F(o + 0x4c);
                if (0.01 < static_cast<double>(dx * dx + dy * dy + dz * dz)) { // Vector3DistanceSquared
                    for (float& c : p)
                        c *= F(b + 0x1fd8);
                    starmap_->draw_line_3d(prev, p, 0x80808080u, 1.0f, 2);
                }
                prev[0] = p[0], prev[1] = p[1], prev[2] = p[2];
            }
        }
    }
    I(0x6ca1f0) = intensity;
}

} // namespace ig2::ui
