// The colony screen's keys: Colony_HandleInput (0x458410), Global_HandleInput's call
// in view 3 (key, character, down).
#include "ui/colony.h"
#include "ui/options.h"
#include "ui/outbox.h"

#include "core/designs.h"
#include "core/game.h"
#include "core/grwar.h"
#include "core/memory.h"

namespace ig2::ui {

void Colony::key(int vk, int ch, bool down)
{
    Memory& m = game_.mem;
    auto I = [&](uint32_t a) -> int32_t& { return m.at<int32_t>(a); };
    auto B = [&](uint32_t a) -> uint8_t& { return m.at<uint8_t>(a); };
    auto F = [&](uint32_t a) -> float& { return m.at<float>(a); };
    const int cur = I(0x982960);
    const int player = I(0x6d2c68);
    const bool cheat = B(0x99c68c) != 0;
    const bool shift = B(0x98fff4) != 0, ctrl = B(0x992c70) != 0;
    const auto each = [&](auto&& f) {
        for (int i = 0; i < group_count(); i++)
            if (GroundUnit* g = group(i))
                f(i, *g);
    };
    const auto flags = [](GroundUnit& g) { return g.get<uint32_t>(0x188); };
    const auto first_selected = [&]() -> GroundUnit* {
        for (int i = 0; i < group_count(); i++)
            if (GroundUnit* g = group(i); g && (flags(*g) & 8))
                return g;
        return nullptr;
    };
    // 4..9: with Ctrl the selected units join the key's set (+0x108 + key), without it
    // the key's set is selected
    if (down && vk != 0 && 0x33 < vk && vk < 0x3a) {
        if (!ctrl) {
            each([&](int, GroundUnit& g) {
                if (g.raw[0x108 + vk] == 0)
                    g.set<uint32_t>(0x188, flags(g) & 0xfffffff7u);
                else
                    g.set<uint32_t>(0x188, flags(g) | 8);
            });
        } else {
            each([&](int, GroundUnit& g) { g.raw[0x108 + vk] = static_cast<uint8_t>((flags(g) >> 3) & 1); });
        }
    }
    // the camera's keys, held: numpad + and - (g_ColonyCam_ZoomKeys), the arrows
    // (g_ColonyCam_ArrowKeys: left, right, down, up)
    if (vk == 0x6b)
        B(0x83043c) = down;
    else if (vk == 0x6d)
        B(0x83043d) = down;
    else if (vk == 0x25)
        B(0x830438) = down;
    else if (vk == 0x27)
        B(0x830439) = down;
    else if (vk == 0x26)
        B(0x83043b) = down;
    else if (vk == 0x28)
        B(0x83043a) = down;
    // i: the information panel (closing the placement)
    if ((ch == 'i' || ch == 'I') && down) {
        if (!B(0x808ef2)) {
            B(0x808ef2) = 1;
            I(0x992ccc) = 0; // g_SelectedUnit_Index
            if (B(0x750800))
                B(0x824a60) = 1; // g_Colony_PlacementModelRemove
            B(0x750800) = 0;
        } else {
            B(0x808ef2) = 0;
        }
    }
    // s: the selected tanks stop (GrWar_StopSelectedTanks 0x419bb0: command 0x25 for
    // each selected, live, movable tank of the player's)
    if ((ch == 's' || ch == 'S') && down) {
        each([&](int i, GroundUnit& g) {
            const uint32_t f = flags(g);
            if (!(f & 2) && (f & 8) && g.get<int32_t>(0x194) == player && !(f & 4))
                sync_multiplayer_state(game_, 0x25, player, {cur, i});
        });
    }
    const uint32_t pr = static_cast<uint32_t>(cur) * 0x188;
    const bool own_quiet = !B(0x96f584 + pr) && B(0x96f540 + pr) == static_cast<uint8_t>(player); // no ground war, the player's
    // e: the selected building (or the first selected turret's building) switched off
    // or on (command 0x132)
    if ((ch == 'e' || ch == 'E') && down && own_quiet) {
        int slot = I(0x992ccc);
        bool send = slot != 0;
        if (!send) {
            for (int i = 0; i < group_count(); i++) {
                GroundUnit* g = group(i);
                if (!g || !(flags(*g) & 8))
                    continue;
                if (flags(*g) & 0x4000000) {
                    slot = g->get<int32_t>(0x238);
                    send = true;
                }
                break;
            }
        }
        if (send)
            sync_multiplayer_state(game_, 0x132, player, {cur, slot});
        // PlayClickSound(0): not ported
    }
    // Shift+Delete: the selected building (or the first selected unit's building)
    // demolished (command 0x20)
    if (vk == 0x2e && down && shift && own_quiet) {
        int slot = I(0x992ccc);
        if (slot < 1)
            if (GroundUnit* g = first_selected())
                slot = g->get<int32_t>(0x238);
        if (slot != 0 && m.at<uint8_t>(m.at<uint32_t>(0x99e918 + static_cast<uint32_t>(cur) * 4) + static_cast<uint32_t>(slot) * 0x20)) {
            sync_multiplayer_state(game_, 0x20, player, {cur, slot});
            I(0x760810) = slot; // g_Colony_DemolishedUnit_NeverRead
            I(0x992ccc) = 0;
            game_.crt.rand(); // the blast sound's pick (PlaySoundEffectFile: not ported)
        }
    }
    // r (cheat): retreat when no unit is dropping (command 0x12f)
    if (cheat && (ch == 'r' || ch == 'R') && down) {
        bool all = true;
        each([&](int, GroundUnit& g) {
            if ((g.raw[0x18b] & 8) || !(g.raw[0x278] & 1))
                all = false;
        });
        if (all)
            sync_multiplayer_state(game_, 0x12f, player, {cur});
    }
    // Page Down / Page Up: the next or previous of the player's planets (Shift: any
    // known one), unless the view is locked as for the F-keys
    if (vk == 0x21 || vk == 0x22) {
        const int view = I(0x99c008);
        bool allowed;
        const auto msg_ok = [&] { return !(view == 10 && (I(0x9f3af0) != 0 || !B(0x9e30c4))); };
        if (view == 0xb || (view == 3 && grwar_get_winner(game_, cur) == -1))
            allowed = cheat && msg_ok();
        else if (view != 0xd)
            allowed = msg_ok();
        else if (B(0x96f28c) || B(0x96e464))
            allowed = cheat && msg_ok();
        else
            allowed = msg_ok();
        if (allowed && (I(0x99c5d4 + static_cast<uint32_t>(player) * 4) > 0 || shift) && down) {
            tutorial_signal_event(game_, 0x1b);
            I(0x992ccc) = 0;
            const int max = I(0x6d2cf4);
            const auto known = [&](int p) {
                return m.at<int16_t>(0x96f5f8 + static_cast<uint32_t>(player + p * 0xc4) * 2) > 0 || cheat;
            };
            const auto owned = [&](int p) { return B(0x96f540 + static_cast<uint32_t>(p) * 0x188) == static_cast<uint8_t>(player); };
            int& target = I(0x96df64); // g_Starmap_TargetPlanetID
            if (vk == 0x22) {
                target = cur;
                do
                    target = (max + target) % max + 1;
                while ((!shift && !owned(target)) || !known(target));
            } else {
                int v = max - 2 + cur;
                while (target = v % max + 1, (!shift && !owned(target)) || !known(target))
                    v = max - 2 + target;
            }
            I(0x98fd50) = 3; // g_RequestedViewMode
            if (target == cur) {
                I(0x992ccc) = 0;
                I(0x98fd50) = 0;
                target = 0;
            }
        }
    }
    if (B(0xbca344)) // g_Tutorial_ColonyDisabled
        return;
    if (ch == 'a') {
        // a: every live, placed tank of the player's selected (the others' deselected)
        if (down) {
            I(0x992ccc) = 0;
            each([&](int, GroundUnit& g) {
                const uint32_t f = flags(g);
                if ((f & 2) || (f & 0x40000000) || (g.raw[0x18c] & 4))
                    return;
                if (g.get<int32_t>(0x194) == player && !(f & 0x4000000)) {
                    if (!(f & 8)) {
                        g.set<float>(0xec, 300.0f); // 0x43960000
                        g.set<int32_t>(0xf4, -1);
                        g.set<int32_t>(0xf0, 0);
                    }
                    g.set<uint32_t>(0x188, f | 8);
                    I(0x830424) = g.get<int32_t>(0x194); // g_Colony_SelectionOwner
                } else {
                    g.set<uint32_t>(0x188, f & 0xfffffff7u);
                }
            });
            // PlayRaceSpeech for the first selected tank of the player's: not ported
        }
    } else if (ch == 'c' && down) {
        // c: the next camera preset (the fourth follows the selected unit)
        B(0x8304e2) = 0; // g_ColonyCam_Follow
        I(0x830448)++;   // g_ColonyCam_Preset
        bool ease = true;
        if (I(0x830448) < 4) {
            if (I(0x830448) == 3) {
                B(0x8304e2) = 1;
                ease = false;
            }
        } else {
            I(0x830448) = 0;
        }
        if (ease) {
            const uint32_t k = static_cast<uint32_t>(I(0x830448)) * 4;
            F(0x824a64) = F(0x6a7e00 + k); // g_ColonyCam_ZoomTarget
            F(0x8249e4) = F(0x6a7e0c + k);
            F(0x824c00) = F(0x6a7e18 + k); // g_ColonyCam_PitchTarget
            F(0x8249f4) = 0;               // g_ColonyCam_EaseFrames
            B(0x808f68) = 1;               // g_ColonyCam_Easing
        }
    }
    // End: the building names shown or not
    if (vk == 0x23 && down) {
        B(0x808e90) = B(0x808e90) == 0;
        options_read_switch_values(game_);
        // Options_SaveToRegistry: not ported (no registry)
    }
    if (!cheat)
        return;
    // the cheat's keys (Insert, ~, $, %, j, , . r f A e 9 0 Backspace, Shift+Ctrl...):
    // not ported
    if (down && (vk == 0x2d || vk == 0x6a || vk == 8 || ch != 0))
        game_.not_ported("Colony_HandleInput: the cheat's keys");
}

} // namespace ig2::ui
