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

#include "core/game.h"
#include "core/memory.h"
#include "core/session.h"
#include "core/spacewar.h"

#include <cmath>
#include <cstdlib>

namespace ig2::ui {

namespace {

inline int ftol(double v) { return static_cast<int>(v); } // __ftol: truncation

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

} // namespace ig2::ui
