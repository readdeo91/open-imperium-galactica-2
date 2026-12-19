// Starmap_HandleMouse (0x5af320): the starmap's part of each mouse event, run by
// WinMain's screen switch (app/mainloop.cpp) with g_UI_HoverElement the element under
// the mouse (0: none). The original's sound calls (PlayClickSound, PlayRaceSpeech)
// are marked; the port has no sound yet.
#include "ui/starmap.h"

#include "core/ai_daily.h"
#include "core/designs.h"
#include "core/fleets.h"
#include "core/game.h"
#include "core/starmap_sim.h"
#include "core/story.h"
#include "core/trade.h"
#include "core/memory.h"
#include "ui/elements.h"
#include "ui/outbox.h"
#include "ui/screen.h"
#include "ui/textedit.h"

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
    if (m.at<int16_t>(P + 0x78) > 0) {
        m.at<uint8_t>(0xad6b08) = 1;
        m.at<float>(0xb80740) = 1.0f - static_cast<float>(m.at<int32_t>(P + 0xa0)) /
                                           static_cast<float>(field<int32_t>(design(m.at<int32_t>(0x6d2c68), m.at<int16_t>(P + 0x78)), 0x20));
    }
    if (m.at<int16_t>(P + 0x80) > 0) {
        m.at<uint8_t>(0xb7bba8) = 1;
        m.at<float>(0xaecaf4) = 1.0f - static_cast<float>(m.at<int32_t>(P + 0xa4)) /
                                           static_cast<float>(field<int32_t>(design(m.at<int32_t>(0x6d2c68), m.at<int16_t>(P + 0x80)), 0x20));
    }
}

// Starmap_HandleMouse from LAB_005af747: the build panel's buttons (in the close-up
// only when its own buttons are not hit). All the queue changes are command 0x1d
// {operation, planet, line (0 ships, 1 tanks), slot, the slot's entry id, value}:
// - 0xc / 0xd: the previous / next own planet, the camera gliding there;
// - 0x1a..0x29, the count buttons (line, slot and side from the element): 1 adds,
//   2 takes away, on the press and then every tick from the 8th held, by
//   (held - 8) / 8 + 1, at most 5; the left button's side is x <= 163 for ships,
//   x < 479 for tanks. Designs with +0x37 are skipped.
// - 0xe..0x15: operation 3 (the slot cleared);
// - 0x16..0x19: operation 5 on the tank line;
// - 0x2a..0x31, the design slots: held, the design list opens beside the button
//   (columns of 32, the item under the mouse lit); let go on a design, operation 4
//   sets it (not past 8 designs with +0x37 counting the orbit, unless the design
//   has none or is 0). A design of kind 5 signals the tutorial (6).
// In the close-up, element 8 (held), 9 or 0xb first leave it (close_up_exit, which
// runs the game loop inside).
void Starmap::production_panel_mouse(int hover)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (B(0xad6b00)) { // the close-up: element 8 held, 9 or 0xb leave it (0xb opens the build panel)
        if (hover == 8 && !B(0xa03b6a)) // g_Mouse_LeftButtonDown
            return;
        if (hover == 8 || hover == 0xb || hover == 9) {
            close_up_exit(hover);
            hover = I(0x990394);
        }
    }
    const int player = I(0x6d2c68);
    const int max_planets = I(0x6d2cf4);
    const auto rec = [&](int d) { return design(player, d); };
    const auto zero = [&] { return I(0x99c684); }; // g_Sync_ZeroArg_NeverSet
    // the previous / next own planet
    const auto step_planet = [&](int delta) {
        // PlayClickSound
        do
            I(0x982960) = (I(0x982960) + max_planets + delta) % max_planets + 1;
        while (m.at<uint8_t>(planet(I(0x982960)) + 0x20) != player);
        B(0xb821e9) = 1;
        I(0xb0e25c) = 8;
        F(0xb47cf0) = F(0x992c6c);
        const uint32_t r = planet(I(0x982960));
        F(0xaffde8) = m.at<float>(r + 0x18);
        F(0xb0d8cc) = -m.at<float>(r + 0x1c);
        F(0xad4214) = F(0x990b00);
        F(0xb80b5c) = F(0x993f00);
        refresh_production_preview();
        return I(0x990394);
    };
    if (hover == 0xc)
        hover = step_planet(-2);
    if (hover == 0xd)
        hover = step_planet(0);
    const uint32_t P = planet(I(0x982960));
    const auto entry = [&](int line, int slot) {
        return static_cast<int>(m.at<uint8_t>(P + 0x98 + static_cast<uint32_t>(line) * 4 + static_cast<uint32_t>(slot)));
    };
    const auto slot_design = [&](int line, int slot) {
        return static_cast<int>(m.at<int16_t>(P + 0x78 + static_cast<uint32_t>(line) * 8 + static_cast<uint32_t>(slot) * 2));
    };
    if (hover > 0x19 && hover < 0x2a && !B(0xa03b50)) {
        if (B(0xa03b3b)) { // g_Mouse_AnyButtonPressed
            // PlayClickSound
            I(0xb82270) = 0; // g_Starmap_ProductionHoldTicks
        }
        const int u = hover - 0x1a;
        const int ticks = I(0xb82270) + 1;
        const int r = u % 8;
        I(0x70b448) = u / 8 + r * 2; // g_Starmap_ProductionPressedPart
        if (ticks == 1 || ticks > 7) {
            const int line = r / 4, slot = r % 4;
            int amount = (I(0xb82270) - 7) / 8 + 1;
            if (amount > 5)
                amount = 5;
            const int mx = I(0xa03b7c);
            int op;
            if (line == 0)
                op = mx > 0xa3 ? 2 : 1;
            else
                op = (line == 1 && mx < 0x1df) ? 1 : 2;
            if (!field<uint8_t>(rec(slot_design(line, slot)), 0x37)) {
                I(0xb82270) = ticks;
                sync_multiplayer_state(game_, 0x1d, player, {op, I(0x982960), line, slot, entry(line, slot), amount});
                hover = I(0x990394);
            }
        }
        I(0xb82270) = ticks;
        B(0xa03b6c) = 1; // g_UI_HoverLocked
    }
    if (hover > 0xd && hover < 0x16) {
        // PlayClickSound
        const int u = I(0x990394) - 0xe;
        const int line = u / 4, slot = u % 4;
        sync_multiplayer_state(game_, 0x1d, player, {3, I(0x982960), line, slot, entry(line, slot), zero()});
        hover = I(0x990394);
    }
    if (hover > 0x29 && hover < 0x32) {
        const int u = hover - 0x2a;
        const int line = u / 4, slot = u % 4;
        const int n = I(0x9828f0 + static_cast<uint32_t>(player) * 4); // g_EmpireNumUnitDesigns
        const auto listed = [&](int i) {
            return (field<int16_t>(rec(i), 0x16) == line + 1 && field<uint8_t>(rec(i), 0x18) != 0) || i == 0;
        };
        if (!B(0xa03b50)) {
            int count = 0;
            I(0xb821cc) = 0x14; // g_StarmapPopup_ColumnChars
            for (int i = 0; i <= n; i++)
                if (listed(i))
                    count++;
            if (!B(0x98fffc)) {
                int cols = (count + 0x1f) / 32;
                if (cols < 2)
                    cols = 1;
                I(0xb821d4) = cols;
                I(0xb821d0) = (cols - 1 + count) / cols;
                const int mx = I(0xa03b7c), my = I(0xa03b78);
                I(0x70b39c) = my - 0xe;
                I(0x70b398) = line == 0 ? mx + 0xc : mx + cols * -0x78 - 8;
                if (I(0x70b398) - 6 < 0)
                    I(0x70b398) = 6;
                if (my - 0x10 < 0)
                    I(0x70b39c) = 2;
                if (0x280 < cols * 0x7e - 3 + I(0x70b398))
                    I(0x70b398) = cols * -0x7e + 0x283;
                if (0x1c2 < I(0x70b39c) + 2 + I(0xb821d0) * 0xd)
                    I(0x70b39c) = I(0xb821d0) * -0xd + 0x1c0;
                I(0xb820d0) = entry(line, slot); // g_StarmapPopup_QueueEntryID
            }
            I(0x99c0bc) = slot; // g_StarmapPopup_DesignListSlot
            for (int j = 0; j < 4; j++)
                if (entry(line, j) == I(0xb820d0))
                    I(0x99c0bc) = j;
            I(0xb7bb6c) = -1; // g_StarmapPopup_HoverItem
            const int rows = I(0xb821d0), px = I(0x70b398), py = I(0x70b39c);
            const int mx = I(0xa03b7c), my = I(0xa03b78);
            int idx = 0;
            for (int i = 0; i <= n; i++) {
                if (!listed(i))
                    continue;
                const int col = idx / rows, row = idx % rows;
                if (px + col * 0x7e <= mx && mx <= px + (col * 0x3f + 0x3c) * 2 && py + row * 0xd <= my &&
                    my < row * 0xd + py + 0xd)
                    I(0xb7bb6c) = i;
                idx++;
            }
            B(0x98fffc) = 1; // g_StarmapPopup_DesignListOpen
            B(0xa03b6c) = 1;
            I(0x96f288) = line; // g_StarmapPopup_DesignListKind
            hover = I(0x990394);
        } else {
            int big = I(P + 0x114); // the orbit's count, and the queue's +0x37 designs
            for (int j = 0; j < 4; j++) {
                const int d = slot_design(line, j);
                if (d > 0 && field<uint8_t>(rec(d), 0x37)) {
                    hover = I(0x990394);
                    big++;
                }
            }
            const int item = I(0xb7bb6c);
            if (item >= 0 && (big < 8 || !field<uint8_t>(rec(item), 0x37) || item == 0) &&
                slot_design(line, I(0x99c0bc)) != item) {
                // PlayClickSound
                if (field<int32_t>(rec(item), 0x48) == 5)
                    tutorial_signal_event(game_, 6);
                sync_multiplayer_state(game_, 0x1d, player, {4, I(0x982960), line, slot, I(0xb820d0), item});
                hover = I(0x990394);
            }
            B(0x98fffc) = 0;
        }
    }
    if (hover > 0x15 && hover < 0x1a) {
        // PlayClickSound
        const int slot = (I(0x990394) - 0x16) % 4;
        sync_multiplayer_state(game_, 0x1d, player,
                               {5, I(0x982960), 1, slot, static_cast<int>(m.at<uint8_t>(P + 0x9c + static_cast<uint32_t>(slot))), zero()});
        hover = I(0x990394);
    }
    // the planet list (from 0x5b0d4e): element 0x32 pressed (or the list open). A
    // column is as wide as the longest own planet's name plus the longest production
    // line ("NN%-design"); 32 rows a column at most. Held: the list at the mouse
    // (+12, +6, kept on the screen), the planet under the mouse lit. Released on a
    // planet: it becomes the current one and the camera glides to it (at today's
    // zoom), the production preview refreshed.
    if (hover == 0x32 && (B(0xb7bb68) || B(0xa03b3b))) {
        std::size_t name_max = 0, line_max = 0;
        for (int p = 1; p <= I(0x6d2cf4); p++) { // g_MaxPlanets_Global
            const uint32_t r = planet(p);
            if (m.at<uint8_t>(r + 0x20) != player)
                continue;
            name_max = std::max(name_max, strnlen(reinterpret_cast<const char*>(m.ptr(r, 0x20)), 0x20));
            const int16_t d = m.at<int16_t>(r + 0x78);
            if (d > 0)
                line_max = std::max(line_max, production_line(r, player, d).size());
        }
        if (!B(0xa03b50)) {
            if (!B(0xb7bb68)) {
                I(0x70b398) = I(0xa03b7c) + 0xc; // g_StarmapPopup_X / Y
                I(0x70b39c) = I(0xa03b78) + 6;
            }
            I(0xb821cc) = static_cast<int>(line_max + name_max); // g_StarmapPopup_ColumnChars
            int own = 0;
            for (int p = 1; p <= I(0x6d2cf4); p++)
                if (m.at<uint8_t>(planet(p) + 0x20) == player)
                    own++;
            I(0xb821d4) = (own + 0x1f) / 32; // g_StarmapPopup_Columns
            if (I(0xb821d4) < 2)
                I(0xb821d4) = 1;
            I(0xb821d0) = (I(0xb821d4) - 1 + own) / I(0xb821d4); // g_StarmapPopup_Rows
            if (I(0x70b398) - 6 < 0)
                I(0x70b398) = 6;
            if (I(0x70b39c) - 0x16 < 0)
                I(0x70b39c) = 0x16;
            const int colw = (I(0xb821cc) + 1) * 6;
            if (0x280 < I(0x70b398) - 3 + I(0xb821d4) * colw)
                I(0x70b398) = -(I(0xb821d4) * colw) + 0x283;
            if (0x1e0 < I(0x70b39c) + 2 + I(0xb821d0) * 0xd)
                I(0x70b39c) = I(0xb821d0) * -0xd + 0x1de;
            B(0xb7bb68) = 1;
            I(0xb7bb6c) = -1;
            int idx = 0;
            const int rows = I(0xb821d0), cc = I(0xb821cc), px = I(0x70b398), py = I(0x70b39c);
            const int mx = I(0xa03b7c), my = I(0xa03b78);
            for (int p = 1; p <= I(0x6d2cf4); p++) {
                if (m.at<uint8_t>(planet(p) + 0x20) != player)
                    continue;
                const int col = (idx / rows) * (cc + 1);
                if (px + col * 6 <= mx && mx <= px + (cc + col + 1) * 6 && py + (idx % rows) * 0xd <= my &&
                    my < (idx % rows) * 0xd + py + 0xd)
                    I(0xb7bb6c) = p;
                idx++;
            }
            B(0xa03b6c) = 1; // g_UI_HoverLocked
        } else {
            const int p = I(0xb7bb6c);
            if (p > 0) {
                auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
                const float x = m.at<float>(planet(p) + 0x18), y = m.at<float>(planet(p) + 0x1c);
                I(0x982960) = p; // g_CurrentPlanetID
                if (!B(0xb4a014)) { // g_Starmap_PanelCameraMoved
                    F(0xb15e4c) = F(0x990a5c);
                    F(0xb10510) = F(0x993a24);
                    F(0xb7bb64) = F(0x992c6c);
                    F(0xb101e4) = F(0x990b00);
                    F(0xb80b70) = F(0x992c6c);
                    F(0xad2bbc) = F(0x993f00);
                    B(0x9903b4) = 1;
                    // PlayClickSound
                }
                F(0xb0d8cc) = -y; // g_Starmap_CameraTargetY
                B(0xb821e9) = 1;  // g_Starmap_CameraGliding
                I(0xb0e25c) = 8;
                F(0xb47cf0) = F(0x992c6c); // g_Starmap_ZoomTarget: today's zoom
                F(0xad4214) = F(0x990b00);
                F(0xb80b5c) = F(0x993f00);
                B(0xb4a014) = 0;
                F(0xaffde8) = x;
                refresh_production_preview();
            }
            B(0xb7bb68) = 0;
        }
    }
}

// Transfer_Close (0x5ade20): the transfer panel shut; an emptied current fleet gives
// way to the other side, and (between two fleets, single player) an emptied own
// fleet is deleted
void Starmap::transfer_close()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    if (!m.at<uint8_t>(0x96f4f0))
        return;
    m.at<uint8_t>(0x96f4f0) = 0;
    m.at<uint8_t>(0xb821dc) = 1; // g_Transfer_GroupsChanged
    m.at<uint8_t>(0xb821da) = 0; // g_Transfer_ModelsReady
    m.at<uint8_t>(0xb821db) = 0; // g_Transfer_GroupsBuilt
    const auto ships = [&](int f) { return field<int32_t>(game_.fleet(f), 0x54); };
    if (ships(I(0x990c24)) < 1 && I(0x990c24) == I(0x99bee8) && I(0x99beec) > 0)
        I(0x990c24) = I(0x99beec);
    if (ships(I(0x990c24)) < 1 && I(0x990c24) == I(0x99beec) && I(0x99bee8) > 0)
        I(0x990c24) = I(0x99bee8);
    if (!m.at<uint8_t>(0x96e3bc) && !m.at<uint8_t>(0x99c582)) { // g_Transfer_WithPlanet
        if (m.at<uint8_t>(0xbc81a4)) // g_TutorialWaitTimer
            tutorial_signal_event(game_, 5);
        const int player = I(0x6d2c68);
        if (game_.fleet(I(0x99beec))[0x15] == player && ships(I(0x99beec)) < 1)
            fleet_delete(game_, I(0x99beec));
        if (game_.fleet(I(0x99bee8))[0x15] == player && ships(I(0x99bee8)) < 1)
            fleet_delete(game_, I(0x99bee8));
    }
}

// the camera's view saved (the first time a panel moves it) and the glide to the
// panel's view of a point (zoom 590); split counts a new fleet between the two
void Starmap::save_camera_and_glide(float x, float y, bool split)
{
    Memory& m = game_.mem;
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    if (!m.at<uint8_t>(0xb4a014)) {
        F(0xb7bb64) = F(0x992c6c);
        F(0xb15e4c) = F(0x990a5c);
        F(0xb80b70) = F(0x992c6c);
        F(0xb10510) = F(0x993a24);
        F(0xb101e4) = F(0x990b00);
        F(0xad2bbc) = F(0x993f00);
        m.at<uint8_t>(0x9903b4) = 1;
        // PlayClickSound
    }
    F(0xad4214) = F(0x990b00);
    F(0xb0d8cc) = -y;
    if (split)
        m.at<int32_t>(0xb821e0)++; // g_NewFleetCreationCounter
    m.at<uint8_t>(0xb821e9) = 1;
    m.at<int32_t>(0xb0e25c) = 8;
    F(0xb47cf0) = bits_float(0x44138000); // 590
    F(0xb80b5c) = F(0x993f00);
    m.at<uint8_t>(0xb4a014) = 1;
    F(0xaffde8) = x;
}

void Starmap::starmap_commands()
{
    // Starmap_HandleMouse from 0x5b16d0: the command chosen (g_Starmap_Command)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int player = I(0x6d2c68);
    const int cmd = I(0xb82200);
    // the camera's view saved before a panel's glide (the first time)
    const auto save_camera = [&](bool glide_start_zoom) {
        if (!B(0xb4a014)) { // g_Starmap_PanelCameraMoved
            F(0xb15e4c) = F(0x990a5c); // g_Starmap_SavedCameraX
            F(0xb10510) = F(0x993a24); // g_Starmap_SavedCameraY
            if (glide_start_zoom)
                F(0xb7bb64) = F(0x992c6c); // g_Starmap_GlideStartZoom
            F(0xb101e4) = F(0x990b00); // g_Starmap_SavedRotation
            F(0xb80b70) = F(0x992c6c); // g_Starmap_SavedZoom
            F(0xad2bbc) = F(0x993f00); // g_Starmap_SavedTilt
            B(0x9903b4) = 1;           // g_Game_InitializationComplete
            // PlayClickSound
        }
    };
    // the glide to a panel's view of a point (zoom 590)
    const auto glide_to = [&](float x, float y) {
        F(0xb0d8cc) = -y;
        B(0xb821e9) = 1;
        I(0xb0e25c) = 8;
        F(0xb47cf0) = bits_float(0x44138000); // 590
        F(0xad4214) = F(0x990b00);
        F(0xb80b5c) = F(0x993f00);
        B(0xb4a014) = 1;
        F(0xaffde8) = x;
    };
    // the glide back to the saved view
    const auto glide_back = [&] {
        if (B(0xb4a014)) {
            F(0xb7bb64) = F(0xb47cf0);
            F(0xaffde8) = F(0xb15e4c);
            F(0xb0d8cc) = F(0xb10510);
            B(0xb821e9) = 1;
            I(0xb0e25c) = 8;
            F(0xb47cf0) = F(0xb80b70);
            F(0xad4214) = F(0xb101e4);
            F(0xb80b5c) = F(0xad2bbc);
            B(0xb4a014) = 0;
            B(0x9903b4) = 1;
            // PlayClickSound
        }
    };
    const auto close_up_off = [&] {
        if (B(0xad6b00)) { // g_Starmap_PlanetCloseUp
            F(0xad556c + static_cast<uint32_t>(I(0x982960)) * 4) = F(0xb80d7c); // the planet's scale back
            F(0xb80b70) = F(0xaebb38); // g_Starmap_SavedZoom = g_Starmap_CloseUpReturnZoom
            B(0xb80141) = 1;           // g_UI_RefreshNeeded
            F(0xb15e4c) = F(0xb80750);
            F(0xb10510) = F(0xb820c0);
            B(0xad6b00) = 0;
        }
    };
    const auto zero_order = [&](int fleet) {
        sync_multiplayer_state(game_, 0x15, player, {fleet, I(0x99c684), I(0x99c684), I(0x99c688), I(0x99c688)});
    };
    const bool build_shown = B(0x9965bc) || (B(0xb821d8) && B(0x70b730));

    if (cmd == 1) {
        // the transfer between the fleet and the planet (or back)
        B(0xb800a1) = 0;
        if (!B(0x96f4f0))
            I(0xad922c) = 0; // g_Transfer_GroupCount
        if (build_shown) {
            I(0xb82244) = 0x11; // g_Starmap_BuildPanelFrame
            B(0xb821d8) = 1;
            B(0x70b730) = 0;
            B(0x9965bc) = 0;
            B(0x9903b4) = 1;
            if (B(0xb0e258))
                B(0xad3e90) = 1;
            if (B(0xb49fe0))
                B(0xb7bb70) = 1;
        }
        if (!B(0x96f4f0) || !B(0x96e3bc)) {
            if (!B(0xb821e8)) {
                if (!B(0x96f4f0)) {
                    float x, y;
                    if (I(0x999f5c) == 2) {
                        uint8_t* C = game_.fleet(I(0x990c24));
                        y = field<float>(C, 0x34);
                        x = field<float>(C, 0x30);
                    } else {
                        x = m.at<float>(planet(I(0x982960)) + 0x18);
                        y = m.at<float>(planet(I(0x982960)) + 0x1c);
                    }
                    save_camera(true);
                    glide_to(x, y);
                } else
                    transfer_close();
            } else {
                B(0xb821e8) = 0;  // g_FleetPanel_Open
                B(0xb821e7) = 1;  // g_FleetPanel_GroupsChanged
                B(0xb821e4) = 0;  // g_FleetPanel_ModelsReady
                B(0xb821e6) = 0;  // g_FleetPanel_GroupsBuilt
            }
            close_up_off();
            I(0x99c430) = 0;
            int other;
            if (I(0x999f5c) == 2) {
                I(0x99beec) = I(0x990c24); // g_Transfer_SideA
                other = find_nearest_planet_to_fleet(game_, I(0x990c24), 20.0f, true, false);
            } else {
                I(0x99beec) = find_nearest_fleet_to_planet(game_, I(0x982960), 20.0f, true, false, false, true, 0);
                other = I(0x982960);
            }
            I(0x99bee8) = -other; // g_Transfer_SideB: the planet
            B(0x96f4f0) = 1;
            F(0xad5bc8) = 1.0f;   // g_Transfer_TanksOpenedOnce
            B(0xb821db) = 0;
            B(0xb821da) = 0;
            B(0x96e3bc) = 1;      // g_Transfer_WithPlanet
            I(0x96e32c) = 1;      // g_Transfer_Recount
            I(0x982d20) = 0;      // g_Transfer_RowCount
            I(0x9965b8) = 0;      // g_FleetPanel_Scroll
            zero_order(I(0x99beec)); // the fleet stops
        } else {
            glide_back();
            transfer_close();
        }
    }
    if (cmd == 2) {
        // the build panel opened or shut
        if (!B(0xbca326)) { // g_Tutorial_ProductionDisabled
            B(0xb800a1) = 0;
            if (build_shown) {
                if (B(0xb0e258))
                    B(0xad3e90) = 1;
                if (B(0xb49fe0))
                    B(0xb7bb70) = 1;
            }
            if (B(0x96f4f0)) {
                glide_back();
                transfer_close();
            }
            if (!B(0x9965bc) && (!B(0xb821d8) || !B(0x70b730))) {
                B(0x70b730) = 1;
                I(0xb82244) = 0;
            } else {
                B(0x70b730) = 0;
                I(0xb82244) = 0x11;
                B(0x9965bc) = 0;
            }
            B(0xb821d8) = 1;
            B(0x9903b4) = 1;
            close_up_off();
        }
    }
    if (cmd == 3) // the production redirect picked (or not)
        I(0xad45c4) = 1 - I(0xad45c4);
    if (cmd == 4) {
        // the colony screen
        if (!B(0xbc968f)) { // g_UI_ScreenLocked_Colony
            if (I(0xbca2b8) == 0x1c) { // the tutorial waits for this planet's colony
                if (mem_cstr(m, planet(I(0x982960)), 0x20) != mem_cstr(m, 0xbca2c0, 0x40)) {
                    tutorial_signal_event(game_, 0x1c);
                    I(0x98fd50) = 3;
                }
            } else
                I(0x98fd50) = 3;
        }
        // (the other commands are in the else of this one)
    } else
        later_commands(cmd);
    starmap_panels();
}

void Starmap::later_commands(int cmd)
{
    // Starmap_HandleMouse from LAB_005b1b18: commands 5 to 0x12 (each returning to
    // LAB_005b204e, the panels, where the original jumps there)
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    const int player = I(0x6d2c68);
    if (cmd == 5 || cmd == 6) {
        // a satellite (5) or spy satellite (6)
        sync_multiplayer_state(game_, 0x18, player, {I(0x982960), cmd == 5 ? 1 : 2});
        tutorial_signal_event(game_, 0x2b);
        B(0xb7bb78) = 1; // g_UI_TerraformProjectActive
    }
    if (cmd == 7 || cmd == 8) {
        // terraform (7) or colonize (8)
        sync_multiplayer_state(game_, 0x16, player, {I(0x982960), cmd == 7 ? 2 : 1});
        B(0xb15e48) = 1; // g_UI_ColonizationFleetActive
    }
    if (cmd == 9) {
        // the tank info panel
        B(0xb800a1) = 1;
        I(0xb80754) = 0; // g_TankInfo_Scroll
        I(0xad5bc4) = 0; // g_TankInfo_Selected
        I(0xb80094) = 0; // g_TankInfo_RowCount
        I(0xb4a018) = -1; // g_TankInfo_SelectedModel
        for (uint32_t i = 0; i < 8; i++)
            I(0xb49ff0 + i * 4) = -1; // g_TankInfo_RowModel
    }
    if (cmd == 0xd) {
        // split: a new fleet (command 0x14) and the fleet panel's view
        if (B(0xbca325) || I(0xb821e0) != 0) // g_Tutorial_SplitFleetDisabled, g_NewFleetCreationCounter
            return; // (to the panels)
        uint8_t* C = game_.fleet(I(0x990c24));
        const float x = field<float>(C, 0x30), y = field<float>(C, 0x34);
        save_camera_and_glide(x, y, true);
        sync_multiplayer_state(game_, 0x14, player, {I(0x990c24)});
    }
    if (cmd == 0xe) {
        // join the nearest own fleet: the transfer between the two, both stopped
        B(0xb800a1) = 0;
        uint8_t* C = game_.fleet(I(0x990c24));
        const float x = field<float>(C, 0x30), y = field<float>(C, 0x34);
        save_camera_and_glide(x, y, false);
        I(0x99c430) = 0;
        B(0x96f4f0) = 1;
        B(0xb821db) = 0;
        B(0xb821da) = 0;
        B(0xb821dc) = 0;
        I(0xad922c) = 0;
        B(0x96e3bc) = 0;
        I(0x96e32c) = 1;
        I(0x99beec) = I(0xad9228); // the join target
        I(0x99bee8) = I(0x990c24);
        I(0x982d20) = 0;
        I(0x9965b8) = 0;
        for (int f : {I(0x990c24), I(0xad9228)})
            sync_multiplayer_state(game_, 0x15, player, {f, I(0x99c684), I(0x99c684), I(0x99c688), I(0x99c688)});
    }
    if (cmd == 0x10) {
        if (B(0x99c582))
            return;
        // PlayClickSound; the virus fleet sent to a planet with an owner, picked at
        // random (Random_WeightedPick(0, 1) over the owned planets; none: no order)
        game_.pick.reset();
        int target = 0;
        for (int p = 1; p <= I(0x6d2cf4); p++)
            if (B(0x96f540 + static_cast<uint32_t>(p) * 0x188) != 0 && game_.pick.pick(game_.rng, 0, 1)) // g_Planet_OwnerID
                target = p;
        if (target > 0) {
            const float t = static_cast<float>(target);
            uint32_t bits;
            std::memcpy(&bits, &t, 4);
            fleet_set_order(game_, I(0x990c24), 1, 1, bits, 0);
        }
    }
    if (cmd == 0x11) {
        // the fleet's first unit of design 0x1c used: PlayClickSound,
        // Story_TriggerSpecialEvent(0x11, fleet) and the unit removed
        if (!B(0x99c582))
            for (int u = 1; u <= I(0x990004); u++) { // g_FleetUnitCount
                int16_t fleet, design;
                std::memcpy(&fleet, game_.fleet_unit(u), 2);
                std::memcpy(&design, game_.fleet_unit(u) + 2, 2);
                if (fleet == I(0x990c24) && design == 0x1c) {
                    story_trigger_special(game_, 0x11, I(0x990c24));
                    fleet_remove_unit(game_, u);
                    break;
                }
            }
    } else if (cmd == 0x12)
        story_trigger_special(game_, 0x12, I(0x982960)); // g_CurrentPlanetID
}

// The planet's position on its orbit at the simulation time: the offset
// (-sin(t / period) * radius, cos(t / period) * radius) from its coordinates, the
// radius and period at g_Starmap_CloseUpReturnZoom 0xaebb38 + planet * 0x14 (+0, +4;
// planet 0's radius slot is the return zoom itself).
static std::pair<float, float> orbit_offset(Memory& m, int p)
{
    const uint32_t o = 0xaebb38 + static_cast<uint32_t>(p) * 0x14;
    const float r = m.at<float>(o);
    const double t = static_cast<double>(static_cast<long double>(m.at<float>(0x993148)) / m.at<float>(o + 4));
    return {static_cast<float>(-(static_cast<long double>(std::sin(t)) * r)),
            static_cast<float>(static_cast<long double>(std::cos(t)) * r)};
}

// Starmap_HandleMouse from 0x5b226e: into the planet close-up. The build panel goes,
// the transfer closes; the zoom, camera and the planet's scale are kept to go back
// to, and the camera zooms in (zoom += (600 - zoom) / 2 a frame, up to 599) onto the
// planet, the planet growing from nothing, each step a whole game-loop frame
// (UpdateGameLogic, Game_DrawFrame). A camera a panel had moved gives its saved view
// as the one to go back to.
void Starmap::close_up_enter()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    B(0x9965bc) = 0;
    if (B(0x96f4f0))
        transfer_close();
    const int p = I(0x982960);
    const uint32_t scale = 0xad556c + static_cast<uint32_t>(p) * 4; // g_Planet_VisualScale_Array
    const float z0 = F(0x992c6c);
    F(0xaebb38) = z0;           // g_Starmap_CloseUpReturnZoom
    F(0xb80d7c) = F(scale);     // g_Starmap_CloseUpPlanetScale
    I(0xb49fd8) = 0;            // g_Starmap_ZoomInTicks
    I(0xb7fd50) = 0;            // g_Starmap_TiltUpKeyHeld
    B(0xad4211) = 0;
    B(0xb7bb5c) = 0;
    B(0xb821c8) = 0;
    B(0xad6b00) = 1;            // g_Starmap_PlanetCloseUp
    B(0xad3f10) = 1;            // g_Starmap_CloseUpAnimating
    const float cx0 = F(0x990a5c), cy0 = F(0x993a24);
    F(0xb80750) = cx0;          // g_Starmap_CloseUpCameraX / Y
    F(0xb820c0) = cy0;
    B(0xb768b0) = 0;
    B(0xb4a01c) = 0;
    B(0xb7bba9) = 0;
    const auto fade = [&] {     // g_Starmap_ZoomFade
        F(0xb18578) = F(0x992c6c) <= 580.0f ? 1.0f : static_cast<float>((599.0L - F(0x992c6c)) / 20.0);
    };
    if (F(0x992c6c) < 599.0f) {
        const float span = 599.0f - z0;
        do {
            fade();
            if (update_game_logic)
                update_game_logic();
            const auto [ox, oy] = orbit_offset(m, I(0x982960));
            F(0x992c6c) = static_cast<float>((600.0L - F(0x992c6c)) / 2.0f + F(0x992c6c));
            if (F(0x992c6c) > 599.0f)
                F(0x992c6c) = 599.0f;
            const float rot = F(0x990b00);
            const double a0 = std::cos(static_cast<double>(rot)) * 0.35 / 1.3;
            const float a = static_cast<float>(a0 - std::sin(static_cast<double>(rot)) * 0.12 / 1.3);
            const double b0 = std::sin(static_cast<double>(rot)) * 0.35 / 1.3;
            const float b = static_cast<float>(std::cos(static_cast<double>(rot)) * 0.12 / 1.3 + b0);
            const uint32_t P = planet(I(0x982960));
            const float fx = static_cast<float>((static_cast<long double>(ox) + m.at<float>(P + 0x18)) - a);
            const float fy = static_cast<float>((-static_cast<long double>(m.at<float>(P + 0x1c)) - oy) - b);
            const float d = F(0x992c6c) - z0;
            F(0x990a5c) = static_cast<float>(((static_cast<long double>(fx) - cx0) * d) / span + cx0);
            F(0x993a24) = static_cast<float>(((static_cast<long double>(fy) - cy0) * d) / span + cy0);
            F(0xad556c + static_cast<uint32_t>(I(0x982960)) * 4) =
                static_cast<float>((1.0f - static_cast<long double>(d) / span) * F(0xb80d7c));
            if (draw_frame)
                draw_frame();
        } while (F(0x992c6c) < 599.0f);
    }
    fade();
    B(0xb80141) = 0;
    B(0xad3f10) = 0;
    if (B(0xb4a014)) { // g_Starmap_PanelCameraMoved
        F(0xaebb38) = F(0xb80b70);
        F(0xb80750) = F(0xb15e4c);
        F(0xb820c0) = F(0xb10510);
        B(0xb4a014) = 0;
    }
}

// Starmap_HandleMouse's LAB_005af77a: out of the close-up (tutorial event 0x16), back
// to the zoom and camera it was entered from: zoom -= (600 - zoom) / 2 a frame, down
// to the return zoom, the planet shrinking back to its scale; from element 0xb the
// build panel opens on the way. Then InitGameVariables.
void Starmap::close_up_exit(int hover)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    B(0x9903b4) = 1;
    tutorial_signal_event(game_, 0x16);
    // PlayClickSound(5)
    const float ret = F(0xaebb38), cx0 = F(0xb80750), cy0 = F(0xb820c0), z0 = F(0x992c6c);
    B(0xad3f10) = 1;
    B(0xb80141) = 1;
    if (hover == 0xb) {
        I(0xb82244) = 0;
        B(0xb821d8) = 1;
        B(0x70b730) = 1;
        B(0x9903b4) = 1;
    }
    B(0xb768b0) = 0;
    B(0xb4a01c) = 0;
    B(0xb7bba9) = 0;
    I(0xb49fd8) = 0;
    I(0xb7fd50) = 0;
    B(0xad4211) = 0;
    B(0xb7bb5c) = 0;
    B(0xb821c8) = 0;
    const auto fade = [&] {
        F(0xb18578) = F(0x992c6c) <= 580.0f ? 1.0f : static_cast<float>((600.0L - F(0x992c6c)) / 20.0);
    };
    if (ret < F(0x992c6c)) {
        const float span = ret - z0, back = z0 - ret;
        do {
            fade();
            if (update_game_logic)
                update_game_logic();
            const auto [ox, oy] = orbit_offset(m, I(0x982960));
            F(0x992c6c) = static_cast<float>(F(0x992c6c) - (600.0L - F(0x992c6c)) / 2.0f);
            if (F(0x992c6c) < ret)
                F(0x992c6c) = ret;
            const float rot = F(0x990b00);
            const double a0 = std::cos(static_cast<double>(rot)) * 0.35;
            const float a = static_cast<float>(a0 - std::sin(static_cast<double>(rot)) * 0.12);
            const double b0 = std::sin(static_cast<double>(rot)) * 0.35;
            const float b = static_cast<float>(std::cos(static_cast<double>(rot)) * 0.12 + b0);
            const uint32_t P = planet(I(0x982960));
            const float fx = static_cast<float>((static_cast<long double>(ox) + m.at<float>(P + 0x18)) - a);
            const float fy = static_cast<float>((-static_cast<long double>(m.at<float>(P + 0x1c)) - oy) - b);
            const float d = F(0x992c6c) - z0;
            F(0x990a5c) = static_cast<float>(((static_cast<long double>(cx0) - fx) * d) / span + fx);
            F(0x993a24) = static_cast<float>(((static_cast<long double>(cy0) - fy) * d) / span + fy);
            F(0xad556c + static_cast<uint32_t>(I(0x982960)) * 4) =
                static_cast<float>((1.0f - (static_cast<long double>(F(0x992c6c)) - ret) / back) * F(0xb80d7c));
            if (draw_frame)
                draw_frame();
        } while (ret < F(0x992c6c));
    }
    fade();
    B(0xad6b00) = 0;
    B(0xad3f10) = 0;
    F(0xad556c + static_cast<uint32_t>(I(0x982960)) * 4) = F(0xb80d7c);
    I(0x993e68) = 0; // g_UI_HoverElementID
    I(0x990394) = 0; // g_UI_HoverElement
    init_game_variables(game_);
    B(0x9903b4) = 0;
}

// Starmap_HandleMouse from LAB_005b204e, the selection's info box (element 8):
// - planet view: let go on it (or command 0xf) for the close-up, right-click for the
//   colony screen (not in the tutorial's wait for another planet); both buttons held
//   renames the planet (the text edit). The build panel shuts first.
// - fleet view (a fleet without flags 0x44): both buttons held renames an own fleet;
//   else the fleet panel or the transfer shut, and let go (or 0xf)
//   opens the fleet panel with the camera gliding to the fleet (zoom 590), a
//   right-click splits an own fleet (command 0x14, once a step).
// Held on it otherwise, the hover is locked. The rest, from LAB_005b2c3a, follows.
void Starmap::starmap_panels()
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const bool released = B(0xa03b50) != 0, both = B(0xa03b6a) && B(0xa03b5d);
    const int player = I(0x6d2c68);
    // the camera's glide to a fleet for a panel (the view saved unless already moved)
    const auto glide_to_fleet = [&](uint8_t* f) {
        const float x = field<float>(f, 0x30), y = field<float>(f, 0x34);
        if (!B(0xb4a014)) {
            F(0xb7bb64) = F(0x992c6c); // g_Starmap_GlideStartZoom
            F(0xb15e4c) = F(0x990a5c);
            F(0xb80b70) = F(0x992c6c);
            F(0xb10510) = F(0x993a24);
            F(0xb101e4) = F(0x990b00);
            F(0xad2bbc) = F(0x993f00);
            B(0x9903b4) = 1;
            // PlayClickSound
        }
        F(0xb0d8cc) = -y;
        B(0xb821e9) = 1;
        I(0xb0e25c) = 8;
        F(0xb47cf0) = bits_float(0x44138000); // 590
        F(0xad4214) = F(0x990b00);
        F(0xb80b5c) = F(0x993f00);
        B(0xb4a014) = 1;
        F(0xaffde8) = x;
    };
    const auto glide_back = [&] {
        F(0xb7bb64) = F(0xb47cf0);
        F(0xaffde8) = F(0xb15e4c);
        F(0xb0d8cc) = F(0xb10510);
        B(0xb821e9) = 1;
        I(0xb0e25c) = 8;
        F(0xb47cf0) = F(0xb80b70);
        F(0xad4214) = F(0xb101e4);
        F(0xb80b5c) = F(0xad2bbc);
        B(0xb4a014) = 0;
        B(0x9903b4) = 1;
        // PlayClickSound
    };
    const int cmd = I(0xb82200);
    if (I(0x999f5c) == 1) {
        if (cmd == 0xf || (I(0x990394) == 8 && (released || both))) {
            B(0x9903b4) = 1;
            B(0xb800a1) = 0;
            // PlayClickSound(5)
            if (I(0x990394) == 8 && both) {
                // the planet's name edited (field 0x15) under the selection info, the
                // old name kept to put back; the first key replaces it
                const uint32_t name = planet(I(0x982960));
                B(0x96e31c) = 1;    // g_TextEdit_Active
                I(0x99658c) = 0x15; // g_TextEdit_FieldID
                m.at<uint32_t>(0x996964) = name; // g_TextEdit_Buffer
                start_text_edit(0xf, 0x22);
            } else {
                if (B(0x9965bc) || (B(0xb821d8) && B(0x70b730))) {
                    B(0xb821d8) = 1;
                    B(0x70b730) = 0;
                    I(0xb82244) = 0x11;
                    B(0x9965bc) = 0;
                    B(0x9903b4) = 1;
                    if (B(0xb0e258))
                        B(0xad3e90) = 1;
                    if (B(0xb49fe0))
                        B(0xb7bb70) = 1;
                }
                if (cmd == 0xf || B(0xa08924)) // g_Mouse_LeftButtonReleased
                    close_up_enter();
                else if (!B(0xbc968f)) { // g_UI_ScreenLocked_Colony
                    if (I(0xbca2b8) == 0x1c) { // the tutorial waits for this planet's colony
                        if (mem_cstr(m, planet(I(0x982960)), 0x20) != mem_cstr(m, 0xbca2c0, 0x20))
                            tutorial_signal_event(game_, 0x1c);
                    }
                    I(0x98fd50) = 3; // g_RequestedViewMode: the colony screen
                }
            }
            I(0x993e68) = 0;
            I(0x990394) = 0;
            init_game_variables(game_);
            B(0x9903b4) = 0;
        } else if (I(0x990394) == 8) {
            B(0xa03b6c) = 1;
            return;
        }
    }
    if (I(0x999f5c) == 2) {
        if (cmd == 0xf || (I(0x990394) == 8 && (released || both))) {
            uint8_t* f = game_.fleet(I(0x990c24));
            if ((field<uint8_t>(f, 0x53) & 0x44) == 0) {
                // PlayClickSound
                B(0xb800a1) = 0;
                if (B(0x96e31c) && I(0x99658c) / 10 == 2)
                    cancel_text_edit();
                int closed = 0;
                if (I(0x990394) == 8 && both) {
                    if (field<uint8_t>(f, 0x15) == player) {
                        // the fleet's name (field 0x16), the fleet marked renamed (+0x53 | 8)
                        B(0x96e31c) = 1;
                        I(0x99658c) = 0x16;
                        m.at<uint32_t>(0x996964) = kTextEditFleets + static_cast<uint32_t>(I(0x990c24)) * 0x80;
                        field<uint8_t>(f, 0x53) |= 8;
                        start_text_edit(0x13, 3);
                    }
                } else {
                    if (B(0xb821e8)) { // g_FleetPanel_Open
                        if (B(0xa08924) && B(0xb4a014))
                            glide_back();
                        if (B(0xb80758)) { // g_FleetPanel_CursorModelShown
                            Scene::unregister(fleet_cursor_);
                            B(0xb80758) = 0;
                        }
                        B(0xb821e8) = 0;
                        B(0xb821e7) = 1;
                        B(0xb821e4) = 0;
                        B(0xb821e6) = 0;
                        B(0xa03b74) = 1; // g_Mouse_InUpdateLoop
                        closed = 1;
                    }
                    if (B(0x96f4f0)) { // the transfer
                        // PlayClickSound
                        if (!B(0xa08924) && !B(0x96e3bc) && B(0xb4a014))
                            glide_back();
                        B(0xa03b74) = 1;
                        closed = 2;
                        transfer_close();
                    }
                    if (cmd == 0xf || B(0xa08924)) {
                        radar_update_empire_ranges(game_);
                        f = game_.fleet(I(0x990c24));
                        if ((field<uint8_t>(f, 0x15) == player || B(0x99c68c)) && closed != 1) {
                            if (closed == 0)
                                glide_to_fleet(f);
                            B(0xb821e8) = 1;   // g_FleetPanel_Open
                            I(0x9965b8) = 0;   // g_FleetPanel_Scroll
                            B(0xb80758) = 0;
                            B(0xb821e6) = 0;
                            B(0xb821e4) = 0;
                            B(0xb821e7) = 0;
                            I(0xb768ac) = -1;  // g_FleetPanel_OpenMinus1_Unused
                        }
                    } else {
                        f = game_.fleet(I(0x990c24));
                        if (field<uint8_t>(f, 0x15) == player && !B(0xbca325) && (closed != 2 || B(0x96e3bc)) &&
                            (field<uint8_t>(f, 0x52) & 1) == 0) {
                            if (closed == 0)
                                glide_to_fleet(f);
                            if (I(0xb821e0) == 0) { // g_NewFleetCreationCounter
                                sync_multiplayer_state(game_, 0x14, player, {I(0x990c24)});
                                I(0xb821e0)++;
                            }
                        }
                    }
                }
                I(0x993e68) = 0;
                I(0x990394) = 0;
            }
        } else if (I(0x990394) == 8)
            B(0xa03b6c) = 1;
    }
    // LAB_005b2c3a: element 9 shuts the build panel (unless the tutorial keeps it);
    // then the fleet panel's rows and buttons (0x43..0x57: fleet_rows_mouse,
    // tank_info_rows_mouse, transfer_rows_mouse)
    const int hover = I(0x990394);
    if ((B(0x9965bc) || (B(0xb821d8) && B(0x70b730))) && hover == 9) {
        if (!B(0xbca345)) { // g_Tutorial_ExitButtonDisabled
            // PlayClickSound
            B(0xb821d8) = 1;
            B(0x70b730) = 0;
            I(0xb82244) = 0x11;
            B(0x9965bc) = 0;
            B(0x9903b4) = 1;
            if (B(0xb0e258))
                B(0xad3e90) = 1;
            if (B(0xb49fe0))
                B(0xb7bb70) = 1;
        }
    }
    // LAB_005b2cc3 (the build panel's shutting comes here too)
    fleet_rows_mouse(hover);
    tank_info_rows_mouse(hover);
    transfer_rows_mouse(hover);
    // element 9 shuts the transfer (the camera back) or the fleet panel
    if ((B(0x96f4f0) || B(0xb821e8)) && I(0x990394) == 9) {
        // PlayClickSound
        if (!B(0xb821e8)) {
            if (B(0xb4a014))
                glide_back();
            transfer_close();
        } else {
            B(0xb821e8) = 0;
            B(0xb821e7) = 1;
            B(0xb821e4) = 0;
            B(0xb821e6) = 0;
            if (B(0xb4a014))
                glide_back();
        }
    }
    // the close-up panel's buttons: command 0x19 {planet, operation, value}:
    // 1 0x5c, 2 0x5d, 3 0x62, 4 0x63, 5 0x5b, 6 0x5f, 7 0x61 (the "all" and -/+
    // buttons); the tax (0x5a), autobuild (0x5e) and priority (0x60) lists open
    // while held beside the mouse and give 8, 9, 10 with the item let go on
    int op = 0, value = 0;
    const int h = I(0x990394);
    const bool pressed = B(0xa03b3b) != 0, rel = B(0xa03b50) != 0;
    for (const auto& [e, o] : {std::pair{0x5c, 1}, {0x5d, 2}, {0x62, 3}, {0x63, 4}, {0x5b, 5}, {0x5f, 6}, {0x61, 7}})
        if (h == e)
            op = o; // PlayClickSound
    const auto list = [&](uint8_t& open, int first, int last, int code) {
        if (!open && !pressed)
            return false;
        if (rel) {
            if (I(0xb7bb6c) >= 0) {
                op = code;
                value = I(0xb7bb6c);
            }
            open = 0;
            return false;
        }
        if (!open) {
            I(0x70b398) = I(0xa03b7c) + 0xc;
            I(0x70b39c) = I(0xa03b78) - 0x14;
        }
        I(0xb7bb6c) = -1;
        int yy = I(0x70b39c);
        for (int k = first; k <= last; k++, yy += 0xd)
            if (I(0x70b398) <= I(0xa03b7c) && I(0xa03b7c) <= I(0x70b398) + 0x78 && yy <= I(0xa03b78) && I(0xa03b78) < yy + 0xd)
                I(0xb7bb6c) = k;
        open = 1;
        return true;
    };
    bool lock = false;
    if (h == 0x5a)
        lock = list(B(0xb800a0), 0, 7, 8);
    else {
        if (h == 0x5e)
            lock = list(B(0xb49fe1), 0, (m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(player)) != 5 ? 2 : 0) + 6, 9);
        if (!lock && h == 0x60)
            lock = list(B(0xb80140), 1, 3, 10);
    }
    if (lock)
        B(0xa03b6c) = 1;
    if (op != 0)
        sync_multiplayer_state(game_, 0x19, player, {I(0x982960), op, value});
    // the orbit's units (0x65..0x6e): held, the sell line; let go on it, command 0x17
    if (h > 100 && h < 0x6f && (B(0xb7bb69) || pressed)) {
        if (!rel) {
            if (!B(0xb7bb69)) {
                // PlayClickSound
                I(0x70b39c) = I(0xa03b78) + 0x10;
                I(0x70b398) = I(0xa03b7c) - 0xc;
                if (I(0x70b398) < 6)
                    I(0x70b398) = 6;
            }
            I(0xb7bb6c) = -1;
            const int unit = m.at<int16_t>(0x96f556 + static_cast<uint32_t>(h) * 2 + static_cast<uint32_t>(I(0x982960)) * 0x188);
            const int len = static_cast<int>(sell_line(unit).size());
            if (I(0x70b398) <= I(0xa03b7c) && I(0xa03b7c) <= I(0x70b398) + len * 6 && I(0x70b39c) <= I(0xa03b78) &&
                I(0xa03b78) < I(0x70b39c) + 0xd)
                I(0xb7bb6c) = 1;
            B(0xb7bb69) = 1;
            B(0xa03b6c) = 1;
        } else {
            if (I(0xb7bb6c) > 0)
                sync_multiplayer_state(game_, 0x17, player, {I(0x982960), h - 100}); // PlayClickSound
            B(0xb7bb69) = 0;
        }
    }
    // the fleet view on a fleet the player may not see: the first own fleet not
    // flagged +0x18 & 1, else the first own, else the first seen; else the planet view
    if (I(0x999f5c) == 2) {
        uint8_t* f = game_.fleet(I(0x990c24));
        const bool seer = I(0xba3400) != 0;
        if ((field<uint8_t>(f, 0x53) & 4) == 0 &&
            (field<uint8_t>(f, 0x15) == 0xff ||
             ((field<uint8_t>(f, 0x19 + static_cast<std::size_t>(player)) == 0 || (field<uint8_t>(f, 0x18) & 1) != 0) &&
              !B(0x99c68c) && (field<uint8_t>(f, 0x53) & 1) == 0 && !seer))) {
            const int n = I(0x993a58); // g_FleetCount
            const auto pick = [&](auto ok) {
                for (int i = 1; i <= n; i++)
                    if (ok(game_.fleet(i))) {
                        I(0x990c24) = i;
                        return true;
                    }
                I(0x990c24) = 1;
                return false;
            };
            const bool found =
                pick([&](uint8_t* g) { return field<uint8_t>(g, 0x15) == player && (field<uint8_t>(g, 0x18) & 1) == 0; }) ||
                pick([&](uint8_t* g) { return field<uint8_t>(g, 0x15) == player; }) || pick([&](uint8_t* g) {
                    return field<uint8_t>(g, 0x15) != 0xff &&
                           (field<uint8_t>(g, 0x19 + static_cast<std::size_t>(player)) != 0 || (field<uint8_t>(g, 0x53) & 1) != 0 || seer);
                });
            if (!found)
                I(0x999f5c) = 1;
            if (B(0x96e31c) && I(0x99658c) / 10 == 2)
                cancel_text_edit();
        }
    }
    // the rotation kept in 0..6.283
    if (F(0x990b00) < 0.0f)
        F(0x990b00) = static_cast<float>(F(0x990b00) + 6.283);
    F(0x990b00) = static_cast<float>(std::fmod(static_cast<double>(F(0x990b00)), 6.283));
}

// the rest of a name edit's start (Starmap_HandleMouse 0x5b2140, 0x5b28a5): the text
// saved (199 characters) for Escape, the cursor at its end, at most `max_len`
// characters, drawn at (0x32, 0x1ab) in font 2 and `colour`, the first key replacing
// it; g_Mouse_InUpdateLoop set
void Starmap::start_text_edit(int max_len, int colour)
{
    Memory& m = game_.mem;
    const char* b = text_edit_buffer(game_);
    char saved[200] = {};
    std::strncpy(saved, b, 199);
    std::memcpy(m.ptr(0x990b18, 199), saved, 199); // (strncpy: no NUL past 199)
    m.at<int32_t>(0x993a18) = static_cast<int32_t>(std::strlen(b)); // g_TextEdit_Cursor
    m.at<int32_t>(0x990064) = max_len;                              // g_TextEdit_MaxLen
    m.at<int32_t>(0x992ce0) = 0x32;                                 // g_TextEdit_X
    m.at<int32_t>(0x992ce4) = 0x1ab;                                // g_TextEdit_Y
    m.at<int32_t>(0x993e64) = 2;                                    // g_TextEdit_Font
    m.at<int32_t>(0x990c18) = colour;                               // g_TextEdit_Color
    m.at<uint8_t>(0x9828ec) = 1;                                    // g_TextEdit_ReplaceOnType
    m.at<uint8_t>(0xa03b74) = 1;                                    // g_Mouse_InUpdateLoop
}

void Starmap::cancel_text_edit()
{
    // g_TextEdit_Active off and the field's text (g_TextEdit_Target) back to the text
    // saved when the edit began (0x990b18)
    Memory& m = game_.mem;
    m.at<uint8_t>(0x96e31c) = 0;
    const std::string saved = mem_cstr(m, 0x990b18, 200);
    std::memcpy(text_edit_buffer(game_), saved.c_str(), saved.size() + 1);
}

// Starmap_HandleMouse from 0x5b340c: the transfer panel's rows (elements 0x43..0x52,
// two per row: side A's, side B's). Held on a row, the units of that row go to the
// other side as command 0x1c {from, to, design, unit, count}: on the first tick and
// from the 8th on, (ticks - 7) / 8 + 1 at a time (the right button: all, 1000000);
// pressing again, or another row or side, starts over. The sides are counted again
// first, and the row found again by walking the designs as the panel lists them. In
// the empire screen's starmap between two fleets (g_EmpireUI_StarmapFlag) each plain
// ship is a row of its own (the unit's number goes in the command), then ships with
// +0x36, then tanks. Element 0x57 is the scroll bar (the transfer's when neither the
// fleet panel nor the tank info is open), rounded up to an even row.
// Starmap_HandleMouse's fleet panel rows (0x5b2e2b..0x5b3073): elements 0x43..0x52,
// two per row, with the panel open and a button pressed (or the unit menu open)
// pick the row: g_FleetPanel_ClickedRow (FleetPanel_DrawGroups makes it the
// selection), the cursor group (when it is a group) and its model, twice the group's
// scale, at (150, -150) in view space. On the player's fleet (or with the cheat) and
// no ship selling disabled by the tutorial, the unit menu opens.
void Starmap::fleet_rows_mouse(int hover)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (!(hover > 0x42 && hover < 0x53 && B(0xb821e8) && (B(0xb01d38) || B(0xa03b3b))))
        return;
    I(0x70b444) = (hover - 0x43) / 2; // g_FleetPanel_ClickedRow
    if (I(0x70b444) + I(0x9965b8) < I(0xb82214))
        I(0xb821f0) = I(0x70b444) + I(0x9965b8); // g_FleetPanel_CursorGroup
    const int g = I(0xb821f0);
    if (B(0xb80758)) { // g_FleetPanel_CursorModelShown
        Scene::unregister(fleet_cursor_);
        B(0xb80758) = 0;
    }
    if (I(0xb82214) != 0) {
        const std::size_t k = static_cast<std::size_t>(g);
        const float scale = k < fleet_scales_.size() ? fleet_scales_[k] : 0.04f;
        fleet_cursor_ = scene_.create_scaled(k < fleet_models_.size() ? fleet_models_[k] : nullptr, scene_.world_model(), scale + scale);
        B(0xb80758) = 1;
        Scene::set_rotation(fleet_cursor_, 1.57075f, 0, 0);
        Scene::set_world(fleet_cursor_, false);
        Scene::set_position(fleet_cursor_, 150.0f, -150.0f, -600.0f);
        const float axis[3] = {1, 0, 0};
        Scene::rotate_local(fleet_cursor_, axis, -0.5f);
    }
    // (PlayClickSound on a press)
    if (!B(0xbca331) && // g_Tutorial_ShipSellDisabled
        (game_.fleet(I(0x990c24))[0x15] == I(0x6d2c68) || B(0x99c68c))) {
        const int player = I(0x6d2c68);
        const int e = game_.fleet(I(0x990c24))[0x15];
        const int d = static_cast<std::size_t>(g) < fleet_groups_.size() ? fleet_groups_[static_cast<std::size_t>(g)].design : 0;
        if (!B(0xa03b50)) { // g_Mouse_AnyButtonReleased: the menu follows, the row under the mouse lit
            const int w = fleet_unit_menu_width();
            const int rows = fleet_unit_menu_rows();
            if (!B(0xb01d38)) {
                I(0x70b398) = I(0xa03b7c) + 0xe; // g_StarmapPopup_X / Y
                I(0x70b39c) = I(0xa03b78) - 6;
            }
            if (0x27f < w * 6 + 4 + I(0x70b398))
                I(0x70b398) = (0x6a - w) * 6;
            I(0xb7bb6c) = -1;
            int yy = I(0x70b39c);
            for (int k = 1; k <= rows; k++, yy += 0xd)
                if (I(0x70b398) <= I(0xa03b7c) && I(0xa03b7c) <= I(0x70b398) + w * 6 && yy <= I(0xa03b78) && I(0xa03b78) < yy + 0xd)
                    I(0xb7bb6c) = k;
            B(0xb01d38) = 1;
            B(0xa03b6c) = 1; // g_UI_HoverLocked
        } else {
            // a release on a row that can be done: selling (command 0x34 (design, 2,
            // the fleet)) or the refit (0x35 (design, the fleet)); a story design
            // sends story event 0x19 instead
            const int item = I(0xb7bb6c);
            if (item > 0 && fleet_can_do_unit_action(item, e, d)) {
                if (unit_sell_divisor(e, d) >= 0.0f) {
                    if (item < 2)
                        sync_multiplayer_state(game_, 0x34, player, {d, item + 1, I(0x990c24)});
                    else
                        sync_multiplayer_state(game_, 0x35, player, {d, I(0x990c24)});
                } else
                    story_trigger_special(game_, 0x19, I(0x990c24), d);
            }
            B(0xb01d38) = 0;
        }
    }
}

// Starmap_HandleMouse's tank info rows (from 0x5b3073): elements 0x43..0x52 with the
// panel open and a button pressed (or the stack menu open) select the row when it is
// one; on the player's planet (or with the cheat) the stack menu (sell, refit) follows
// the mouse, and a release on its row sends command 0x34 or 0x35.
void Starmap::tank_info_rows_mouse(int hover)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    if (!(hover > 0x42 && hover < 0x53 && B(0xb800a1) && (B(0xad4210) || B(0xa03b3b))))
        return;
    const int row = (hover - 0x43) / 2 + I(0xb80754);
    if (row < I(0xb80094))
        I(0xad5bc4) = row; // g_TankInfo_Selected
    // (PlayClickSound on a press)
    const int st = tank_menu_stack();
    const int e = m.at<uint8_t>(planet(I(0x982960)) + 0x20);
    if (!(e == I(0x6d2c68) || B(0x99c68c)))
        return;
    const int d = m.at<int16_t>(0x999fa0 + static_cast<uint32_t>(st) * 8 + 2);
    if (!B(0xa03b50)) { // the menu follows, the row under the mouse lit
        const int w = tank_stack_menu_width();
        const int rows = tank_stack_menu_rows();
        if (!B(0xad4210)) {
            I(0x70b398) = I(0xa03b7c) + 0xe;
            I(0x70b39c) = I(0xa03b78) - 6;
        }
        if (0x27f < w * 6 + 4 + I(0x70b398))
            I(0x70b398) = (0x6a - w) * 6;
        I(0xb7bb6c) = -1;
        int yy = I(0x70b39c);
        for (int k = 1; k <= rows; k++, yy += 0xd)
            if (I(0x70b398) <= I(0xa03b7c) && I(0xa03b7c) <= w * 6 + I(0x70b398) && yy <= I(0xa03b78) && I(0xa03b78) < yy + 0xd)
                I(0xb7bb6c) = k;
        B(0xad4210) = 1;
        B(0xa03b6c) = 1;
        return;
    }
    // a release on a row: the refit only when the player can pay; selling is command
    // 0x34 (design, 2, -planet), the refit 0x35 (design, -planet); nothing for a story
    // design
    const int item = I(0xb7bb6c);
    if (item > 0) {
        const int cost = item != 1 ? refit_cost(e, -I(0x982960), d) : 0;
        const bool unpaid = item != 1 && get_empire_money(game_, I(0x6d2c68), 0) < static_cast<double>(cost) && cost > 0;
        if (!unpaid && unit_sell_divisor(e, d) >= 0.0f) {
            if (item < 2) {
                sync_multiplayer_state(game_, 0x34, I(0x6d2c68), {d, item + 1, -I(0x982960)});
                B(0xad4210) = 0;
                return;
            }
            sync_multiplayer_state(game_, 0x35, I(0x6d2c68), {d, -I(0x982960)});
        }
    }
    B(0xad4210) = 0;
}

void Starmap::transfer_rows_mouse(int hover)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    int ticks = I(0xb82278); // g_Transfer_HoldTicks
    if (hover > 0x42 && hover < 0x53 && !B(0xa03b50) && B(0x96f4f0)) {
        if (I(0xbca2b8) == 5) // g_Tutorial_WaitEvent
            B(0xbc81a4) = 1;  // g_TutorialWaitTimer
        const int row = (hover - 0x43) / 2 + 1 + I(0x9965b8);
        const bool right = (hover - 0x43) % 2 == 1;
        if (B(0xa03b3b) || I(0x70bcc0) != row || (B(0xb8227c) != 0) != right)
            I(0xb82278) = 0;
        ticks = I(0xb82278) + 1;
        I(0x70bcc0) = row; // g_Transfer_HoldRow
        B(0xb8227c) = right;
        if (ticks == 1 || ticks > 7) {
            int count = (I(0xb82278) - 7) / 8 + 1;
            if (!B(0xa03b6a)) // g_Mouse_LeftButtonDown
                count = 1000000;
            const int a = I(0x99beec), b = I(0x99bee8);
            const int from = right ? b : a, to = right ? a : b;
            const int player = I(0x6d2c68);
            const int n = I(0x9828f0 + static_cast<uint32_t>(player) * 4);
            I(0xb82278) = ticks;
            transfer_count_sides();
            const auto A = [&](int d) { return transfer_a_[static_cast<std::size_t>(d)]; };
            const auto Bc = [&](int d) { return transfer_b_[static_cast<std::size_t>(d)]; };
            int found = 0, d = 0, unit = 0;
            if (!B(0x993a20) || B(0x96e3bc)) {
                for (int kind = 1; kind < 4 && found < row; kind++)
                    for (d = 0; d < n && found < row;) {
                        d++;
                        if ((A(d) > 0 || Bc(d) > 0) && transfer_row_kind(d) == kind)
                            found++;
                    }
            } else {
                for (d = 0; d < n && found < row;) {
                    d++;
                    const int ca = A(d);
                    if (!(ca > 0 || Bc(d) > 0))
                        continue;
                    uint8_t* r = const_cast<uint8_t*>(design(player, d));
                    if (field<int16_t>(r, 0x16) == 1 && !field<uint8_t>(r, 0x36) && (ca > 0 || Bc(d) != 0))
                        for (int i = 1; i <= I(0x990004) && found < row; i++) {
                            int16_t uf, ud;
                            std::memcpy(&uf, game_.fleet_unit(i), 2);
                            std::memcpy(&ud, game_.fleet_unit(i) + 2, 2);
                            if (ud != 0x7fff && ud == d && (uf == a || uf == b)) {
                                found++;
                                unit = i;
                            }
                        }
                }
                for (int kind = 1; kind < 4 && found < row; kind++)
                    for (d = 0; d < n && found < row;) {
                        d++;
                        if (!(A(d) > 0 || Bc(d) > 0))
                            continue;
                        uint8_t* r = const_cast<uint8_t*>(design(player, d));
                        const int16_t ck = field<int16_t>(r, 0x16);
                        if ((kind == 1 && ck == 1 && field<uint8_t>(r, 0x36)) || (kind == 2 && ck == 2))
                            found++;
                    }
            }
            if (found == row)
                sync_multiplayer_state(game_, 0x1c, player, {from, to, d, unit, count});
            ticks = I(0xb82278);
        }
    }
    I(0xb82278) = ticks;
    if (hover == 0x57) {
        if (B(0xb821e8)) {
            // the fleet panel's scroll bar, as the transfer's
            const int rows = I(0xb82214); // g_FleetPanel_GroupCount
            int& scroll = I(0x9965b8);
            if (rows > 8) {
                const int span = rows - 8;
                const int h = static_cast<int>(0xa48LL / rows);
                const int track = 0x149 - h;
                scroll = (((I(0xa03b78) - h / 2) - 0x1e) * span + track / 2) / track;
                if (scroll < 0)
                    scroll = 0;
                if (span <= scroll)
                    scroll = span;
                scroll = static_cast<int>(std::ceil(static_cast<double>(scroll) / 2.0) * 2.0); // (__ftol)
            } else
                scroll = 0;
        } else if (B(0xb800a1)) {
            // the tank info's, as the fleet panel's
            const int rows = I(0xb80094); // g_TankInfo_RowCount
            int& scroll = I(0xb80754);    // g_TankInfo_Scroll
            if (rows > 8) {
                const int span = rows - 8;
                const int h = static_cast<int>(0xa48LL / rows);
                const int track = 0x149 - h;
                scroll = (((I(0xa03b78) - h / 2) - 0x1e) * span + track / 2) / track;
                if (scroll < 0)
                    scroll = 0;
                if (span <= scroll)
                    scroll = span;
                scroll = static_cast<int>(std::ceil(static_cast<double>(scroll) / 2.0) * 2.0); // (__ftol)
            } else
                scroll = 0;
        } else {
            const int rows = I(0x982d20);
            int& scroll = I(0x9965b8);
            if (rows > 8) {
                const int span = rows - 8;
                const int h = static_cast<int>(0xa48LL / rows);
                const int track = 0x149 - h;
                scroll = (((I(0xa03b78) - h / 2) - 0x1e) * span + track / 2) / track;
                if (scroll < 0)
                    scroll = 0;
                if (span <= scroll)
                    scroll = span;
                scroll = static_cast<int>(std::ceil(static_cast<double>(scroll) / 2.0) * 2.0); // (__ftol)
            } else
                scroll = 0;
        }
        B(0xa03b6c) = 1; // g_UI_HoverLocked
    }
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
                                mem_strcat(m, 0xad4218, T[0x15] == 0 ? std::string() : game_.text.get(0x11, 1, T[0x15] + 0x21)); // g_Empire_RaceNames_Array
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
