// Starmap_HandleMouse (0x5af320): the starmap's part of each mouse event, run by
// WinMain's screen switch (app/mainloop.cpp) with g_UI_HoverElement the element under
// the mouse (0: none). The original's sound calls (PlayClickSound, PlayRaceSpeech)
// are marked; the port has no sound yet.
#include "ui/starmap.h"

#include "core/designs.h"
#include "core/game.h"
#include "core/memory.h"
#include "ui/elements.h"
#include "ui/outbox.h"
#include "ui/screen.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace ig2::ui {

namespace {

constexpr uint32_t kPlanets = 0x96f520;
uint32_t planet(int p) { return kPlanets + static_cast<uint32_t>(p) * 0x188; }
template <class T> T& field(uint8_t* p, int off) { return *reinterpret_cast<T*>(p + off); }

// a C string at a memory address
void mem_strcpy(Memory& m, uint32_t dst, const std::string& src)
{
    for (std::size_t i = 0; i <= src.size(); i++)
        m.at<char>(dst + static_cast<uint32_t>(i)) = i < src.size() ? src[i] : 0;
}
void mem_strcat(Memory& m, uint32_t dst, const std::string& src)
{
    uint32_t end = dst;
    while (m.at<char>(end) != 0)
        end++;
    mem_strcpy(m, end, src);
}

float bits_float(uint32_t b)
{
    float f;
    std::memcpy(&f, &b, 4);
    return f;
}

} // namespace

// Starmap_FitCameraToKnownPlanets (0x5b4310) and UpdateStarmapBounds (0x5b4520):
// the box of the planets the player knows or owns (from +-1000 / +-300), its centre
// the camera target, the zoom from its half size: |(int)(w x 600 / 320 - 600)| and
// |(int)(h x 600 / 240 - 600)|, the smaller, / 1.7 (the fit, which glides) or / 1.5
// (the bounds: zoom target first the zoom, no glide set here).
namespace {
void planets_box(Game& game, float start, float tilt, double div, bool fit)
{
    Memory& m = game.mem;
    if (!fit)
        m.at<float>(0xb47cf0) = m.at<float>(0x992c6c); // g_Starmap_ZoomTarget = g_Starmap_Zoom
    float max_x = -start, min_x = start, max_y = -start, min_y = start;
    int n = 0;
    m.at<int32_t>(0xad4214) = 0; // g_Starmap_RotationTarget
    m.at<float>(0xb80b5c) = tilt;
    const int player = m.at<int32_t>(0x6d2c68);
    for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) {
        const uint32_t P = planet(p);
        if (m.at<int16_t>(P + 0xd8 + static_cast<uint32_t>(player) * 2) > 0 || m.at<uint8_t>(P + 0x20) == player) {
            const float x = m.at<float>(P + 0x18), y = m.at<float>(P + 0x1c);
            if (x > max_x)
                max_x = x;
            if (y > max_y)
                max_y = y;
            if (x < min_x)
                min_x = x;
            if (y < min_y)
                min_y = y;
            n++;
        }
    }
    if (n > 0) {
        if (fit) {
            m.at<uint8_t>(0xb821e9) = 1;  // g_Starmap_CameraGliding
            m.at<int32_t>(0xb0e25c) = 8;  // g_Starmap_CameraGlideTicks
        }
        m.at<float>(0xaffde8) = (min_x + max_x) / 2.0f;  // g_Starmap_CameraTargetX
        m.at<float>(0xb0d8cc) = (min_y + max_y) / -2.0f; // g_Starmap_CameraTargetY
        const float w = static_cast<float>(std::abs(static_cast<int>(max_x - min_x)) / 2);
        const float h = static_cast<float>(std::abs(static_cast<int>(-max_y - -min_y)) / 2);
        float a = static_cast<float>(std::abs(static_cast<int>(w * 600.0f / 320.0f - 600.0f)));
        const float b = static_cast<float>(std::abs(static_cast<int>(h * 600.0f / 240.0f - 600.0f)));
        if (a > b)
            a = b;
        m.at<float>(0x70bcb8) = static_cast<float>(static_cast<double>(a) / div); // g_Starmap_FitZoom_Unused
        m.at<float>(0xb47cf0) = m.at<float>(0x70bcb8);
    } else if (fit)
        m.at<float>(0x70bcb8) = m.at<float>(0xb47cf0);
}
} // namespace

void Starmap::fit_camera_to_known_planets()
{
    planets_box(game_, 1000.0f, bits_float(0xbfc7c821), 1.7, true);
}

void Starmap::update_starmap_bounds()
{
    planets_box(game_, 300.0f, bits_float(0xbf733333), 1.5, false);
}

void Starmap::refresh_production_preview()
{
    // Starmap_RefreshProductionPreview (0x5c9bc0): with the build panel open, the
    // models of the ship and tank in production are made again (their progress
    // 1 - work left / the design's work), by Starmap_Tick (not ported yet)
    Memory& m = game_.mem;
    if (!m.at<uint8_t>(0x9965bc))
        return;
    if (m.at<uint8_t>(0xb49fe0)) // g_Starmap_ShipModelShown
        m.at<uint8_t>(0xb7bb70) = 1;
    if (m.at<uint8_t>(0xb0e258)) // g_Starmap_TankModelShown
        m.at<uint8_t>(0xad3e90) = 1;
    const uint32_t P = planet(m.at<int32_t>(0x982960));
    const uint32_t designs = m.at<uint32_t>(0x990a00 + static_cast<uint32_t>(m.at<int32_t>(0x6d2c68)) * 4);
    if (m.at<int16_t>(P + 0x78) > 0) {
        m.at<uint8_t>(0xad6b08) = 1;
        m.at<float>(0xb80740) = 1.0f - static_cast<float>(m.at<int32_t>(P + 0xa0)) /
                                           static_cast<float>(m.at<int32_t>(designs + 0x20 + static_cast<uint32_t>(m.at<int16_t>(P + 0x78)) * 0x84));
    }
    if (m.at<int16_t>(P + 0x80) > 0) {
        m.at<uint8_t>(0xb7bba8) = 1;
        m.at<float>(0xaecaf4) = 1.0f - static_cast<float>(m.at<int32_t>(P + 0xa4)) /
                                           static_cast<float>(m.at<int32_t>(designs + 0x20 + static_cast<uint32_t>(m.at<int16_t>(P + 0x80)) * 0x84));
    }
}

void Starmap::production_panel_mouse(int hover)
{
    // Starmap_HandleMouse from LAB_005af747: the production panel, the planet list
    // and the close-up. Not ported yet.
    (void)hover;
}

void Starmap::starmap_commands()
{
    // Starmap_HandleMouse from 0x5b16d0: the commands (g_Starmap_Command) and the
    // panels. Not ported yet.
    if (game_.mem.at<int32_t>(0xb82200) != 0)
        game_.not_ported("Starmap_HandleMouse: command " + std::to_string(game_.mem.at<int32_t>(0xb82200)));
}

void Starmap::cancel_text_edit()
{
    // g_TextEdit_Active off and the field's text (g_TextEdit_Target) back to the text
    // saved when the edit began (0x990b18)
    Memory& m = game_.mem;
    m.at<uint8_t>(0x96e31c) = 0;
    mem_strcpy(m, m.at<uint32_t>(0x996964), mem_cstr(m, 0x990b18, 200));
}

void Starmap::screen_to_world(float x, float y, float plane_x, float out[3]) const
{
    // Camera_ScreenToWorld (0x4fca40): two points of the eye's ray through the screen
    // point (at depths 1 and 10, in pixels: (W - 1) x / 639, (H - 1) y / 479), in the
    // world through the transposed view rotation; the ray meets the plane x = plane_x.
    // The original's guard against a ray along the plane keeps a bug: any step in x
    // above -0.01 (a positive one too, a ray going away from the plane) becomes -0.01.
    const float px = static_cast<float>(scene_.dev().width() - 1) * x / 639.0f - scene_.half_w;
    const float py = static_cast<float>(scene_.dev().height() - 1) * y / 479.0f - scene_.half_h;
    const auto world = [&](float depth, float w[3]) {
        const float v[3] = {px * depth / scene_.focal - scene_.view_origin[0], py * depth / scene_.focal - scene_.view_origin[1],
                            -depth - scene_.view_origin[2]};
        const float* R = scene_.view_rot;
        for (int i = 0; i < 3; i++)
            w[i] = R[0 * 3 + i] * v[0] + R[1 * 3 + i] * v[1] + R[2 * 3 + i] * v[2];
    };
    float a[3], b[3];
    world(1.0f, a);
    world(10.0f, b);
    // (the port's world x, the map's normal, points the other way from the
    // original's: its eye is at -x looking towards +x. The guard is applied in the
    // original's frame, x mirrored.)
    float dx = -(b[0] - a[0]);
    if (-0.01f < dx)
        dx = bits_float(0xbc23d70a); // -0.01
    const float f = dx / (-plane_x - -a[0]);
    out[0] = plane_x;
    out[1] = (b[1] - a[1]) / f + a[1];
    out[2] = (b[2] - a[2]) / f + a[2];
}

void Starmap::frame()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const auto str = [&](int a, int b, int c) { return game_.text.get(a, b, c); };
    const auto player = [&] { return I(0x6d2c68); };
    int hover = I(0x990394); // g_UI_HoverElement
    int kind = 0;           // local_88: the picked object's kind
    I(0xb82200) = 0;        // g_Starmap_Command
    I(0xb82204) = 0;        // g_Starmap_MenuHoverCommand
    if (B(0xa03b3b) && B(0x96e31c) && I(0x99658c) / 10 == 2) { // a press while a field 2x is edited
        if (hover != 8)
            cancel_text_edit();
        B(0x96e31c) = 0;
    }

    // the camera pad: 1 fit the known planets, 2 / 3 turn, 4 the default view, 5 zoom
    // (left in, right out), 6 tilt, 7 the minimap; 9 closes the tank info
    bool to_747 = false;
    if (hover == 1) {
        // PlayClickSound
        fit_camera_to_known_planets();
        I(0xb82228) = 0; // g_CameraPad_Glow
        I(0xb8222c) = 1; // g_CameraPad_GlowState
        I(0xb82230) = 4; // g_CameraPad_GlowPart
        hover = I(0x990394);
    }
    if (hover == 2 && !B(0xa03b50)) {
        // (PlayClickSound on the press)
        hover = I(0x990394);
        I(0xb821c8) = 1; // g_Starmap_RotateRightHeld
        I(0xb7bb5c) = 0; // g_Starmap_RotateLeftHeld
        B(0xa03b6c) = 1; // g_UI_HoverLocked
        I(0xb82228) = 0;
        I(0xb8222c) = 1;
        I(0xb82230) = 5;
    } else if (hover == 2 || (hover == 3 && B(0xa03b50))) {
        I(0xb821c8) = 0;
        I(0xb7bb5c) = 0;
        to_747 = true; // (LAB_005af55c falls through to LAB_005af747)
    }
    if (!to_747 && hover != 2) {
        if (hover == 3) {
            hover = I(0x990394);
            I(0xb821c8) = 0;
            I(0xb7bb5c) = 1;
            I(0xb82228) = 0;
            I(0xb8222c) = 1;
            I(0xb82230) = 2;
            B(0xa03b6c) = 1;
        }
        if (hover == 4) {
            B(0xb821e9) = 1; // g_Starmap_CameraGliding
            I(0xb0e25c) = 8; // g_Starmap_CameraGlideTicks
            update_starmap_bounds();
            I(0xb82228) = 0;
            I(0xb8222c) = 1;
            I(0xb82230) = 1;
            hover = I(0x990394);
        }
        if (hover == 5) {
            if (B(0xa03b50)) {
                I(0xb4a01c) = 0; // g_Starmap_ZoomInHeld
                I(0xb768b0) = 0; // g_Starmap_ZoomOutHeld
                to_747 = true;
            } else {
                hover = I(0x990394);
                I(0xb82228) = 0;
                I(0xb8222c) = 1;
                I(0xb82230) = 0;
                if (B(0xa03b6a)) {
                    I(0xb4a01c) = 1;
                    I(0xb768b0) = 0;
                }
                if (B(0xa03b5d)) {
                    I(0xb4a01c) = 0;
                    I(0xb768b0) = 1;
                }
                B(0xa03b6c) = 1;
            }
        }
        if (!to_747 && hover == 6) {
            if (B(0xa03b50)) {
                B(0xb7fd50) = 0; // g_Starmap_TiltUpKeyHeld
                B(0xad4211) = 0; // g_Starmap_TiltDownKeyHeld
                to_747 = true;
            } else {
                hover = I(0x990394);
                if (B(0xa03b6a)) {
                    B(0xb7fd50) = 1;
                    B(0xad4211) = 0;
                }
                if (B(0xa03b5d)) {
                    B(0xb7fd50) = 0;
                    B(0xad4211) = 1;
                }
                B(0xa03b6c) = 1;
                I(0xb82228) = 0;
                I(0xb8222c) = 1;
                I(0xb82230) = 3;
            }
        }
        if (!to_747 && hover == 7) {
            hover = I(0x990394);
            if (!B(0xa03b50)) {
                // the minimap (274, 388, 92 x 65) as the map's -300..300
                F(0xb47cf0) = F(0x992c6c); // g_Starmap_ZoomTarget
                F(0xad4214) = F(0x990b00); // g_Starmap_RotationTarget
                F(0xb80b5c) = F(0x993f00); // g_Starmap_TiltTarget
                B(0xb821e9) = 1;
                I(0xb0e25c) = 4;
                F(0xaffde8) = ((static_cast<float>(I(0xa03b7c)) - 274.0f) / 92.0f - 0.5f) * -600.0f; // g_Starmap_CameraTargetX
                F(0xb0d8cc) = ((static_cast<float>(I(0xa03b78)) - 388.0f) / 65.0f - 0.5f) * -600.0f; // g_Starmap_CameraTargetY
                for (uint32_t a : {0xaffde8u, 0xb0d8ccu}) {
                    if (F(a) <= 300.0f) {
                        if (F(a) < -300.0f)
                            F(a) = bits_float(0xc395f333); // -299.9
                    } else
                        F(a) = bits_float(0x4395f333); // 299.9
                }
                B(0xa03b6c) = 1;
            }
        }
        if (!to_747 && hover == 9 && B(0xb800a1)) // g_TankInfo_Open
            B(0xb800a1) = 0;
    }

    // LAB_005af747: the rest of the panels' buttons (the production panel, the planet
    // list, the close-up)
    production_panel_mouse(hover);

    // the radial menu, open: the command under the mouse (within 30 of an item)
    if (B(0xb47540) && 50.0f <= F(0xb82224)) { // g_Starmap_MenuOpen, g_Starmap_MenuAnim
        for (uint32_t i = 0; i < 0xd; i += 4) {
            const int dy = I(0x70b40c + i) - (I(0xa03b78) - I(0xb768d8));
            const int dx = I(0x70b3f8 + i) - (I(0xa03b7c) - I(0xb768b4));
            if (dy * dy + dx * dx < 0x385)
                I(0xb82204) = I(0xb7fd58 + i);
        }
    }

    if (I(0x990394) == 0x35) { // the map
        if (!B(0xa03b50)) { // g_Mouse_AnyButtonReleased
            if ((!B(0xa03b6a) || I(0x99c430) != 0 || I(0xad45c4) != 0) && !B(0xb47540)) {
                // an order: a right click, or a left one while an order or a redirect is
                // being picked
                if (I(0x999f5c) == 2) {
                    uint8_t* C = game_.fleet(I(0x990c24));
                    if (C[0x15] == player() || I(0x9a3054) != 0 || field<int16_t>(C, 0x16) == 0x1f88) {
                        const float mx = static_cast<float>(I(0xa03b7c)), my = static_cast<float>(I(0xa03b78));
                        // the fleet's own target is not picked again
                        int current = 0;
                        if (field<int16_t>(C, 0x40) > 0) {
                            if (field<int16_t>(C, 0x42) == 1)
                                current = static_cast<int>(-field<float>(C, 0x44));
                            if (field<int16_t>(C, 0x42) == 2)
                                current = static_cast<int>(field<float>(C, 0x44));
                        }
                        if (B(0x992c70)) // Ctrl: attack
                            I(0x99c430) = 2;
                        const int obj = pick_object_at(mx, my, 0.5f, current, &kind, true, I(0x99c430) == 2);
                        bool decide = true; // LAB_005b0d83
                        if (B(0x982d2d)) // Alt: a move to the point
                            kind = 0;
                        else if (I(0x99c430) != 0)
                            decide = false;
                        if (decide) {
                            I(0x99c430) = 1; // move
                            if (kind == 1) {
                                const uint8_t o = m.at<uint8_t>(planet(obj) + 0x20);
                                if (o != 0 && o != player() && m.at<uint8_t>(planet(obj) + 0xbc) == 0 &&
                                    o != game_.fleet(I(0x990c24))[0x15]) { // (g_Planet_StoryFriendly)
                                    I(0x99c430) = 2;
                                    tutorial_signal_event(game_, 0x11);
                                    tutorial_signal_event(game_, 0x1f);
                                }
                            }
                            if (kind == 2) {
                                uint8_t* T = game_.fleet(obj);
                                const uint8_t o = T[0x15];
                                if (o != 0xff && o != player() && (T[0x53] & 2) == 0 && o != game_.fleet(I(0x990c24))[0x15]) {
                                    I(0x99c430) = 2;
                                    tutorial_signal_event(game_, 0x11);
                                    tutorial_signal_event(game_, 0x1f);
                                }
                            }
                        }
                        // LAB_005b0e5c
                        uint8_t* CF = game_.fleet(I(0x990c24));
                        enum { Reset, Target, Point, Waypoint } go = Reset;
                        if ((CF[0x52] & 1) == 0) { // not in a battle
                            const int order = I(0x99c430);
                            if (order == 1) {
                                if (kind == 2)
                                    go = (obj == I(0x990c24) && game_.fleet(obj)[0x15] == player()) ? Reset : Target;
                                else if (kind > 0)
                                    go = Target;
                                else
                                    go = B(0x98fff4) ? Waypoint : Point;
                            } else if (order == 2 && kind == 1) {
                                const uint8_t o = m.at<uint8_t>(planet(obj) + 0x20);
                                go = (o == player() || o == 0) ? Reset : Target;
                            } else if (kind == 2)
                                go = game_.fleet(obj)[0x15] == player() ? Reset : Target;
                        }
                        if (go == Target && B(0x98fff4)) // Shift: a waypoint instead
                            go = Waypoint;
                        if (go != Reset) {
                            int32_t target, target2;
                            if (go == Waypoint) {
                                // a waypoint; on the fleet itself (within a quarter of the
                                // pick radius) the waypoints are cleared
                                I(0x99c430) = 0xd;
                                float r = (F(0x992c6c) / 20.0f) * (F(0x992c6c) / 20.0f);
                                if (r <= 225.0f)
                                    r = 225.0f;
                                const float lim = static_cast<float>(static_cast<double>(r) * 0.25);
                                float sx, sy;
                                map_to_screen(field<float>(CF, 0x30), field<float>(CF, 0x34), sx, sy);
                                const float dy = my - sy, dx = mx - sx;
                                if (dx * dx + dy * dy < lim)
                                    I(0x99c430) = 0xe;
                                go = Point;
                            }
                            if (go == Point) {
                                kind = 0;
                                float w[3];
                                screen_to_world(mx, my, 0.0f, w);
                                F(0xb80138) = w[1]; // g_Starmap_OrderPointX
                                F(0xb8013c) = w[2]; // g_Starmap_OrderPointY
                                if (std::sqrt(static_cast<double>(w[1] * w[1] + w[2] * w[2])) > 600.0) {
                                    float d = static_cast<float>(std::sqrt(static_cast<double>(F(0xb80138) * F(0xb80138) + F(0xb8013c) * F(0xb8013c))));
                                    if (d == 0.0f)
                                        d = 1.0f;
                                    F(0xb80138) = F(0xb80138) / d * 600.0f;
                                    F(0xb8013c) = F(0xb8013c) / d * 600.0f;
                                }
                                target = I(0xb80138);
                                target2 = I(0xb8013c);
                            } else {
                                const float t = static_cast<float>(obj);
                                std::memcpy(&target, &t, 4);
                                target2 = I(0x99c688); // g_Sync_ZeroArg_NeverSet
                            }
                            CommandArg ta(0), tb(0);
                            ta.bytes.assign(reinterpret_cast<uint8_t*>(&target), reinterpret_cast<uint8_t*>(&target) + 4);
                            tb.bytes.assign(reinterpret_cast<uint8_t*>(&target2), reinterpret_cast<uint8_t*>(&target2) + 4);
                            sync_multiplayer_state(game_, 0x15, player(), {I(0x990c24), I(0x99c430), kind, ta, tb});
                            // the order's line on the map (g_Starmap_OrderMessage 0xad4218)
                            const int order = I(0x99c430);
                            if (order == 1 || order == 0xd || order == 0xe) {
                                mem_strcpy(m, 0xad4218, str(2, 4, 10));
                                // PlayRaceSpeech(fleet % 3 + 1, 0) for the player's fleet,
                                // with Shift PlayClickSound
                            }
                            if (order == 2)
                                mem_strcpy(m, 0xad4218, str(2, 4, 0xb)); // PlayRaceSpeech(fleet % 3 + 1, 2)
                            if (kind == 0)
                                mem_strcat(m, 0xad4218, str(2, 4, 0xc));
                            if (kind == 1)
                                mem_strcat(m, 0xad4218, mem_cstr(m, planet(obj), 0x20));
                            else if (kind == 2) {
                                uint8_t* T = game_.fleet(obj);
                                mem_strcat(m, 0xad4218, mem_cstr(m, m.at<uint32_t>(0x9939c8 + static_cast<uint32_t>(T[0x15]) * 4), 100));
                                mem_strcat(m, 0xad4218, str(2, 4, (T[0x53] & 4) ? 0xd : 0xe));
                            }
                            I(0xad3848) = 100;           // g_Starmap_OrderMessageTimer
                            I(0xb7bb74) = I(0x99c430);   // g_Starmap_OrderMessageOrder
                        }
                        I(0x99c430) = 0;
                        B(0xa03b74) = 1; // g_Mouse_InUpdateLoop
                    }
                } else if (I(0x999f5c) == 1 && m.at<uint8_t>(planet(I(0x982960)) + 0x20) == player()) {
                    // the planet's production redirected to an own planet (the same one:
                    // none)
                    int k = 0;
                    int obj = pick_own_planet(static_cast<float>(I(0xa03b7c)), static_cast<float>(I(0xa03b78)), 1.0f, &k);
                    if (k == 1 && m.at<uint8_t>(planet(obj) + 0x20) == player()) {
                        if (obj == I(0x982960))
                            obj = 0;
                        sync_multiplayer_state(game_, 0x400, player(), {I(0x982960), obj});
                    }
                    I(0xad45c4) = 0;
                    B(0xa03b74) = 1;
                }
            } else {
                // a left click: the object there selected and the radial menu opened
                // (Camera_ScreenToWorld's result here is not used)
                if (B(0xa0891c)) { // g_Mouse_ButtonsUpLatch
                    const float mx = static_cast<float>(I(0xa03b7c)), my = static_cast<float>(I(0xa03b78));
                    int current = I(0x990c24);
                    if (I(0x999f5c) != 2)
                        current = -I(0x982960);
                    int k = 0, obj;
                    if (!B(0x9965bc))
                        obj = pick_object_at(mx, my, 1.0f, current, &k, false, false);
                    else
                        obj = pick_own_planet(mx, my, 1.0f, &k);
                    if (k > 0) {
                        I(0x999f5c) = k;
                        if (k == 1) {
                            I(0x982960) = obj;
                            if (B(0x96e31c) && I(0x99658c) / 10 == 2)
                                cancel_text_edit();
                            refresh_production_preview();
                        } else {
                            I(0x990c24) = obj;
                            // PlayRaceSpeech(fleet % 3 + 1, 1) for the player's fleet
                            if (B(0x96e31c) && I(0x99658c) / 10 == 2)
                                cancel_text_edit();
                        }
                        B(0xb47540) = 1;          // g_Starmap_MenuOpen
                        F(0xb82224) = 0;          // g_Starmap_MenuAnim
                        I(0xb82238) = 1;          // g_Starmap_MenuAnimDir
                        I(0xb82274) = I(0x99c550); // g_Starmap_MenuOpenTick_Unused
                    }
                    I(0xb768b4) = I(0xa03b7c) - 0x52; // g_Starmap_MenuX
                    I(0xb768d8) = I(0xa03b78) - 0x54; // g_Starmap_MenuY
                    B(0xa0891c) = 0;
                }
            }
            B(0xa03b6c) = 1;
        } else if (B(0xb47540)) {
            // the button let go: the menu closes on the command under the mouse
            B(0xb47540) = 0;
            I(0xb82238) = 2;
            F(0xb82224) = 0;
            I(0xb82200) = I(0xb82204);
        }
    } else if (I(0x990394) > 9 && I(0x990394) < 0xc) {
        // the transfer (10) and production (11) buttons: commands 1 and 2
        I(0xb82200) = I(0x990394) - 9;
        I(0x990394) = 0;
    }

    starmap_commands();
}

} // namespace ig2::ui
