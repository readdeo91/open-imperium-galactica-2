#include "core/grwar.h"

#include "core/game.h"
#include "core/globals.h"
#include "core/trade.h"
#include "core/buildings.h"
#include "core/colony.h"
#include "core/designs.h"
#include "core/espionage.h"
#include "core/fleets.h"
#include "core/planets.h"

#include <string>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace ig2 {

int grwar_get_winner(Game& game, int planet)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    const int p = m.at<int32_t>(b + 0x18c);
    bool selected = false;
    if (m.at<int32_t>(0xba13d8) == p) // g_Temp_SelectedID_or_InvalidID
        selected = count_units_of_type_on_planet(game, p, 14, false) || count_units_of_type_on_planet(game, p, 15, false) ||
                   count_units_of_type_on_planet(game, p, 16, false);
    auto owner = [&] { return static_cast<int>(m.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize + 0x20)); };
    if (m.at<int32_t>(b + 0x148) != -1 && !m.at<uint8_t>(0x99c582))
        return -1;
    if (m.at<uint8_t>(b + 0x8cc)) {
        const int c = m.at<int32_t>(b + 0x8c8);
        if (c == owner() || !selected || c == -10)
            return c;
        return -1;
    }
    const bool player_had_units = m.at<uint8_t>(b + 0x8b1 + static_cast<uint32_t>(m.at<int32_t>(0x6d2c68))) != 0;
    for (uint32_t i = 0; i < 18; i++) {
        m.at<uint8_t>(b + 0x8b2 + i) = 0;
        m.at<uint8_t>(b + 0x8d9 + i) = 0;
    }
    // the one empire with live, placed units (-1 when several)
    int w = -10;
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
        const GroundUnit* u = grwar_unit(game, p, i);
        if (!u)
            continue;
        const uint32_t f = u->get<uint32_t>(0x188);
        if (((f & 2) && (f & 0x40000000)) || (u->get<uint32_t>(0x18c) & 4) || (f & 0x20000))
            continue;
        const int e = u->get<int32_t>(0x198);
        w = w == -10 || w == e ? e : -1;
        m.at<uint8_t>(b + 0x8b1 + static_cast<uint32_t>(e)) = 1;
        if (f & 0x800000)
            m.at<uint8_t>(b + 0x8d8 + static_cast<uint32_t>(u->get<int32_t>(0x194))) = 1;
    }
    if (!m.at<uint8_t>(0x99c582) && m.at<int32_t>(b + 0x8c8) == -1 && w != -1 &&
        (owner() == m.at<int32_t>(0x6d2c68) || player_had_units) && !m.at<uint8_t>(b + 0x88c)) {
        if (selected)
            return -1;
        m.at<int32_t>(b + 0x8c8) = w;
        m.at<uint8_t>(b + 0x8cc) = 1;
        m.at<int32_t>(b + 0x148) = 0x50;
        return w;
    }
    m.at<int32_t>(b + 0x8c8) = w;
    m.at<uint8_t>(b + 0x8cc) = 1;
    if (w != owner() && selected && w != -10)
        return -1;
    return w;
}

void update_global_combat_status(Game& game)
{
    auto& m = game.mem;
    for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) {
        const uint32_t rec = g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize;
        if (m.at<uint8_t>(rec + 0x20) == 0) {
            m.at<uint8_t>(rec + 0x64) = 0;
            continue;
        }
        const int w = grwar_get_winner(game, p);
        const bool on = w != -10 && w == -1;
        m.at<uint8_t>(rec + 0x64) = on;
        if (on && m.at<int32_t>(grwar_battle(p) + 0x180) > 0)
            game.not_ported("UpdateGlobalCombatStatus: fleets of ground war units");
    }
}

GroundUnit* grwar_unit(Game& game, int planet, int i)
{
    auto& g = game.ground_units.at(static_cast<std::size_t>(planet - 1));
    if (i < 0 || i >= static_cast<int>(g.used.size()) || !g.used[static_cast<std::size_t>(i)])
        return nullptr;
    return g.units[static_cast<std::size_t>(i)].get();
}

namespace {

int ftol(double v) { return static_cast<int>(v); }

// The ground unit's constructor (inlined in AddTurretToPlanet and AddTankToPlanet):
// one C runtime rand() for the +0x26c (and a third at +0x264, +0x268) number.
std::unique_ptr<GroundUnit> new_ground_unit(Game& game)
{
    auto u = std::make_unique<GroundUnit>();
    u->set<int32_t>(0x278, 1);
    const float f = static_cast<float>(game.crt.rand() % 500 - 0x672);
    u->set<float>(0x26c, f);
    u->set<float>(0x264, static_cast<float>(static_cast<double>(f) / 3.0));
    u->set<float>(0x268, static_cast<float>(static_cast<double>(f) / 3.0));
    for (std::size_t i = 0; i < 14; i++) {
        u->set<float>(0x1f0 + i * 4, 30.0f); // the weapons' reload times
        u->set<int32_t>(0xa8 + i * 4, 0);
    }
    u->set<uint32_t>(0x188, 1);
    for (std::size_t o : {0x1bcu, 0x1e4u, 0x138u, 0x134u})
        u->set<int32_t>(o, -1);
    u->set<int32_t>(0xf0, 0x80);
    u->set<int32_t>(0xfc, 0x80);
    for (std::size_t o : {0x1cu, 0x2cu, 0x3cu, 0x40u, 0x50u, 0x60u, 0x64u, 0x74u, 0x84u})
        u->set<float>(o, 1.0f); // identity matrices
    u->set<int32_t>(0x240, 2);
    u->raw[0x284] = 1;
    u->set<float>(0xec, 40.0f);
    u->set<float>(0xf8, 50.0f);
    u->set<int32_t>(0x27c, 10000);
    u->set<float>(0x108, 3.0f);
    u->set<float>(0x114, 0.5f);
    u->set<float>(0x110, 0.25f);
    u->raw[0x28c] = 1;
    // (everything else is zero)

    return u;
}

// AddTurretToPlanet (0x40d070), thiscall on the planet's battle struct: a turret
// unit in the first free slot (or a new one); returns the slot.
int add_turret_to_planet(Game& game, int planet, int type, int hp, int owner, int building_slot, float x, float y, float z)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    auto& g = game.ground_units.at(static_cast<std::size_t>(planet - 1));
    m.at<uint8_t>(b + 0x8cc) = 0;
    int count = m.at<int32_t>(b + 0x180);
    int slot = 0;
    while (slot < count && g.used[static_cast<std::size_t>(slot)])
        slot++;
    if (slot == count) {
        count++;
        m.at<int32_t>(b + 0x180) = count;
        g.units.resize(static_cast<std::size_t>(count));
        g.used.resize(static_cast<std::size_t>(count));
        game.heap_pointer(b + 0x330, true);
        game.heap_pointer(b + 0x188, true);
    }

    auto u = new_ground_unit(game);
    g.units[static_cast<std::size_t>(slot)] = std::move(u);
    g.used[static_cast<std::size_t>(slot)] = 1;
    GroundUnit& t = *g.units[static_cast<std::size_t>(slot)];
    t.set<int32_t>(0x15c, type);
    t.list154.push_back(1);
    t.list19c.push_back(-1);
    t.set<int32_t>(0x190, static_cast<int32_t>(t.list154.size()));
    t.set<uint32_t>(0x154, 0x48454150u); // heap
    t.set<uint32_t>(0x19c, 0x48454150u);
    t.raw[0x125] = 0;
    t.list154.back() = hp;
    t.set<int32_t>(0x158, hp);
    t.set<int32_t>(0x194, owner);
    t.set<int32_t>(0x198, owner);
    if (t.get<float>(0x1c0) != 0.0f) { // (0 from the constructor)
        t.set<int32_t>(0x1c0, 0);
        t.set<uint32_t>(0x188, t.get<uint32_t>(0x188) | 0x200);
    }
    t.set<int32_t>(0x1c4, 0);
    t.set<int32_t>(0x150, 0);
    t.set<float>(0x108, 2.5f);
    t.set<float>(0x110, 0.15f);
    t.set<float>(0x114, 0.3f);

    // the range: the longest of its weapons' (+2 with flag 0x100000), at least 1
    auto widen = [&](int range) {
        const int bonus = static_cast<int>((t.get<uint32_t>(0x188) >> 20) & 1) * 2;
        const float r = static_cast<float>(ftol(static_cast<double>(static_cast<float>(bonus)) + static_cast<float>(range)));
        if (r > t.get<float>(0x148))
            t.set<float>(0x148, r);
    };
    widen(1);
    t.set<int32_t>(0x1b8, 0);
    t.set<int32_t>(0x25c, 0);
    t.set<int32_t>(0x260, 10000);
    t.set<int32_t>(0x1bc, -1);
    t.set<int32_t>(0x1c8, 0);
    t.set<int32_t>(0x228, 0);
    t.set<float>(0xe0, 0.65f);
    t.set<float>(0xe4, 1.0f);
    t.set<int32_t>(0x280, m.at<int32_t>(b + 0x18c));
    uint32_t weapons = t.get<uint32_t>(0x1d0);
    if (type == 0xa5)
        weapons |= 1;
    else if (type == 0xa6)
        weapons |= 0x100;
    else if (type == 0xa7)
        weapons |= 2;
    else if (type == 0xa8)
        weapons |= 0x400;
    t.set<uint32_t>(0x1d0, weapons);
    // g_GrWar_TurretWeapon*_Range / _Reload
    if (weapons & 1)
        widen(m.at<int32_t>(0x6acdb4));
    if (weapons & 2)
        widen(m.at<int32_t>(0x6ace34));
    if (weapons & 0x100)
        widen(m.at<int32_t>(0x6acdf4));
    if (weapons & 0x400)
        widen(m.at<int32_t>(0x6ace14));
    if (weapons & 1)
        t.set<float>(0x1f0, static_cast<float>(m.at<int32_t>(0x6acdb0)));
    if (weapons & 2)
        t.set<float>(0x210, static_cast<float>(m.at<int32_t>(0x6ace30)));
    if (weapons & 0x100)
        t.set<float>(0x200, static_cast<float>(m.at<int32_t>(0x6acdf0)));
    if (weapons & 0x400)
        t.set<float>(0x208, static_cast<float>(m.at<int32_t>(0x6ace10)));

    t.set<uint32_t>(0x188, t.get<uint32_t>(0x188) | 0x4000000);
    t.set<int32_t>(0x238, building_slot);
    t.set<int32_t>(0x244, slot);
    t.set<int32_t>(0x248, 0);
    t.set<float>(0x1d4, x);
    t.set<float>(0x1d8, y);
    t.set<float>(0x1dc, z);
    t.set<int32_t>(0x11c, 1);
    // its colony grid cell (200 x 200)
    const double w = m.at<float>(0x6aea8c), h = m.at<float>(0x6aea90); // g_PlanetWidth / g_PlanetHeight
    const float gx = static_cast<float>((w / 2.0 - x) * 99.0 / w / 100.0 * 198.0);
    const float gy = static_cast<float>((h / 2.0 + y) * 99.0 / h / 100.0 * 198.0);
    t.set<int32_t>(0x1a0, ftol(std::floor(static_cast<double>(gx))));
    t.set<int32_t>(0x1a4, ftol(std::floor(static_cast<double>(gy))));
    t.set<int32_t>(0x1a8, t.get<int32_t>(0x1a0));
    t.set<int32_t>(0x1ac, t.get<int32_t>(0x1a4));
    t.set<uint32_t>(0x18c, t.get<uint32_t>(0x18c) | 4); // not placed until the building is finished
    t.raw[0x130] = 1;
    if (m.at<int32_t>(0x99c008) == 3 && !m.at<uint8_t>(0x96e40c) && !m.at<uint8_t>(0x990a61) &&
        m.at<int32_t>(0x982960) == planet && !(t.get<uint32_t>(0x188) & 0x10))
        game.not_ported("AddTurretToPlanet: UpdateGroundWarObjects (the colony view)");
    return slot;
}


GroundUnit& unit_at(Game& game, int planet, int i)
{
    return *game.ground_units.at(static_cast<std::size_t>(planet - 1)).units.at(static_cast<std::size_t>(i));
}

bool used_at(Game& game, int planet, int i)
{
    return game.ground_units.at(static_cast<std::size_t>(planet - 1)).used.at(static_cast<std::size_t>(i)) != 0;
}

int design_field(Game& game, int empire, int design, std::size_t off)
{
    int32_t v;
    std::memcpy(&v, game.design(empire, design) + off, sizeof v);
    return v;
}

// A group's member count (+0x190) follows its two lists (CRT_realloc to count * 4).
void set_members(GroundUnit& u, int n)
{
    u.list154.resize(static_cast<std::size_t>(n));
    u.list19c.resize(static_cast<std::size_t>(n));
    u.set<int32_t>(0x190, n);
}

// UnitGroup_AddSlot (0x439620, also inlined): the first member with hit points < 1,
// else a new member at the end.
int unit_group_add_slot(GroundUnit& u)
{
    const int n = u.get<int32_t>(0x190);
    for (int i = 0; i < n; i++)
        if (u.list154[static_cast<std::size_t>(i)] < 1)
            return i;
    set_members(u, n + 1);
    u.raw[0x125] = 0;
    return n;
}

// UnitGroup_DropLastUnit (0x4396a0).
void unit_group_drop_last(GroundUnit& u)
{
    set_members(u, u.get<int32_t>(0x190) - 1);
    u.raw[0x125] = 0;
}

// GrWar_CheckGroupCollision (0x413aa0), thiscall on the unit: puts it on colony grid
// cell (gx, gy): its position from the cell's centre; then GrWar_UpdateUnitPosition
// for units without flags 0x4020000.
void check_group_collision(Game& game, GroundUnit& u, int gx, int gy)
{
    auto& m = game.mem;
    const double w = m.at<float>(0x6aea8c), h = m.at<float>(0x6aea90); // g_PlanetWidth / g_PlanetHeight
    auto cell = [](int g) {
        float v = static_cast<float>(static_cast<double>(g) + 0.5);
        v = static_cast<float>(static_cast<double>(v) / 2.0f);
        return static_cast<float>(static_cast<double>(v) / 99.0 * 100.0);
    };
    const float a = cell(gx), b = cell(gy);
    const float x = static_cast<float>(-(w * a / 99.0 - w / 2.0));
    const float y = static_cast<float>(h * b / 99.0 - h / 2.0);
    // (the cell is computed back from the position, then overwritten with gx, gy)
    const uint32_t flags = u.get<uint32_t>(0x188);
    u.set<uint32_t>(0x18c, u.get<uint32_t>(0x18c) & ~2u);
    u.raw[0x285] = 1;
    u.set<float>(0x1d4, x);
    u.set<float>(0x1d8, y);
    u.set<float>(0xc, x);
    u.set<float>(0x10, y);
    u.set<uint32_t>(0x188, (flags & 0xfffff37fu) | 0x40);
    u.set<int32_t>(0x1a0, gx);
    u.set<int32_t>(0x1a4, gy);
    u.set<int32_t>(0x1a8, gx);
    u.set<int32_t>(0x1ac, gy);
    if (flags & 0x4020000u)
        return;
    // GrWar_UpdateUnitPosition (0x41a360): the height from the terrain of the
    // planet shown (g_CurrentPlanetID - 1), not the unit's.
    if (!(u.get<uint32_t>(0x188) & 0x4000000u)) {
        const float fx = static_cast<float>(49.0 - (w / 2.0 + x) / w * 50.0 * 49.0 / 50.0);
        const float fy = static_cast<float>((h / 2.0 + y) / h * 50.0 * 49.0 / 50.0);
        u.set<float>(0x1dc, colony_get_terrain_height(game, fx, fy, m.at<int32_t>(0x982960) - 1));
        game.not_ported("GrWar_UpdateUnitPosition: the unit's orientation matrices");
    }
    u.raw[0x284] = 0;
}

// UpdatePlanetObjectProperties (0x42c820), thiscall on the battle: the group's
// weapons and special parts from its design's slots (+0x51..), its range (the
// longest weapon's, +2 with flag 0x100000) and reload times (the weapon's / the
// count of such weapons).
void update_unit_properties(Game& game, int planet, int i)
{
    auto& m = game.mem;
    GroundUnit& u = unit_at(game, planet, i);
    u.raw[0x130] = 0;
    const int owner = u.get<int32_t>(0x194);
    const uint8_t* d = game.design(owner, u.get<int32_t>(0x15c));
    int32_t chassis;
    std::memcpy(&chassis, d + 0x44, 4);
    u.set<uint32_t>(0x1d0, 0);
    u.set<int32_t>(0x1cc, 0);
    int n[14] = {};
    u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & 0xff03ffffu);
    u.set<float>(0x148, 1.0f);
    bool special = false;
    auto or8 = [&](std::size_t off, uint8_t bit) { u.raw[off] |= bit; };
    auto or32 = [&](uint32_t bit) { u.set<uint32_t>(0x1d0, u.get<uint32_t>(0x1d0) | bit); };
    for (int k = 1; k <= design_count_slots(game, owner, chassis); k++) {
        const uint8_t c = d[0x50 + k];
        switch (c) {
        case 0x96: or8(0x18a, 4); break;
        case 0x97: or8(0x18a, 8); break;
        case 0x98: or8(0x18a, 0x10); break;
        case 0x99: or8(0x18a, 0x20); break;
        case 0xa9: or8(0x1d1, 0x10); n[9]++; break;
        case 0x9e: u.set<int32_t>(0x1cc, 0x14); break;
        case 0x9f: or8(0x18a, 0x40); break;
        case 0xa0: or8(0x18a, 0x80); break;
        case 0xa1: or8(0x1d1, 1); n[4]++; break;
        case 0xa2: or8(0x1d1, 2); n[5]++; break;
        case 0xa3: or32(2); n[8]++; break;
        case 0xa4: or8(0x1d1, 4); n[6]++; break;
        case 0xa5: or8(0x1d1, 8); n[7]++; break;
        case 0xa6: or32(1); n[0]++; break;
        case 0xa7: or8(0x1d1, 0x20); n[1]++; break;
        case 0xa8: or32(4); n[3]++; break;
        case 0x9a: or32(0x40); n[10]++; break;
        case 0x9b: or8(0x1d0, 0x80); n[11]++; break;
        case 0x9d: or32(8); n[12]++; break;
        case 0x9c: or32(0x20); n[13]++; break;
        case 0xaa: or32(0x4000); special = true; break;
        case 0xab: or32(0x8000); special = true; break;
        case 0xac: or32(0x10000); special = true; break;
        case 0xad: or32(0x20000); special = true; break;
        default: break;
        }
    }
    u.set<int32_t>(0x11c, 0);
    for (int v : n)
        if (u.get<int32_t>(0x11c) < v)
            u.set<int32_t>(0x11c, v);
    if (u.get<int32_t>(0x134) == 4 && special)
        or32(0x10);
    const uint32_t w = u.get<uint32_t>(0x1d0);
    if (w & (0x100 | 0x200 | 2 | 0x400 | 0x800 | 1 | 0x2000 | 4 | 0x1000))
        u.raw[0x130] = 1;
    if (u.get<int32_t>(0x134) == 2)
        u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x200000);
    auto widen = [&](uint32_t range_addr) {
        const float range = static_cast<float>(m.at<int32_t>(range_addr));
        const int bonus = static_cast<int>((u.get<uint32_t>(0x188) >> 20) & 1) * 2;
        const float r = static_cast<float>(ftol(static_cast<double>(static_cast<float>(bonus)) + range));
        if (r > u.get<float>(0x148))
            u.set<float>(0x148, r);
    };
    // g_GrWar_TankWeapon*_Range, in the original's order
    if (w & 1) widen(0x6accd4);
    if (w & 2) widen(0x6acd54);
    if (w & 0x100) widen(0x6acd14);
    if (w & 0x200) widen(0x6acd24);
    if (w & 0x400) widen(0x6acd34);
    if (w & 0x800) widen(0x6acd44);
    if (w & 0x2000) widen(0x6acce4);
    if (w & 4) widen(0x6acd04);
    if (w & 0x1000) widen(0x6acd64);
    // g_GrWar_TankWeapon*_Reload / the number of such weapons
    auto reload = [&](std::size_t off, uint32_t addr, int count) {
        u.set<float>(off, static_cast<float>(m.at<int32_t>(addr) / count));
    };
    if (w & 0x100) reload(0x200, 0x6acd10, n[4]);
    if (u.get<uint32_t>(0x1d0) & 0x200) reload(0x204, 0x6acd20, n[5]);
    if (u.get<uint32_t>(0x1d0) & 2) reload(0x210, 0x6acd50, n[8]);
    if (u.get<uint32_t>(0x1d0) & 1) reload(0x1f0, 0x6accd0, n[0]);
    if (u.get<uint32_t>(0x1d0) & 0x400) reload(0x208, 0x6acd30, n[6]);
    if (u.get<uint32_t>(0x1d0) & 0x2000) reload(0x1f4, 0x6acce0, n[1]);
    if (u.get<uint32_t>(0x1d0) & 4) reload(0x1fc, 0x6acd00, n[3]);
    if (u.get<uint32_t>(0x1d0) & 0x1000) reload(0x214, 0x6acd60, n[9]);
    if (u.get<uint32_t>(0x1d0) & 0x800) reload(0x20c, 0x6acd40, n[7]);
    u.set<int32_t>(0x120, (u.get<uint32_t>(0x1d0) & 0x10) ? u.get<int32_t>(0x190) * 3 : 0);
    u.set<int32_t>(0x288, (u.get<uint32_t>(0x1d0) & 0x28) ? u.get<int32_t>(0x190) : 0);
}

// AddTankToPlanet (0x40c290), thiscall on the planet's battle struct: one tank of
// `design` with hp hit points (0x8000: 1 and flag 0x8000) and source (member list
// +0x19c). With merge, it joins a group of the same design, owner and group hit
// points; else the first free slot (or a new one). A new group is placed on grid
// cell (gx, gy) and gets its properties; returns the slot.
int add_tank_to_planet(Game& game, int planet, int design, int hp, int owner, int source, bool merge, int gx, int gy,
                       uint32_t flags)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    auto& g = game.ground_units.at(static_cast<std::size_t>(planet - 1));
    int count = m.at<int32_t>(b + 0x180);
    m.at<uint8_t>(b + 0x8cc) = 0;
    int i = 0;
    for (; i < count; i++) {
        if (!g.used[static_cast<std::size_t>(i)])
            break;
        const GroundUnit& o = *g.units[static_cast<std::size_t>(i)];
        if (o.get<int32_t>(0x15c) == design && o.get<int32_t>(0x194) == owner && hp == o.get<int32_t>(0x158) && merge)
            break;
    }
    if (i == count) {
        count++;
        m.at<int32_t>(b + 0x180) = count;
        g.units.resize(static_cast<std::size_t>(count));
        g.used.resize(static_cast<std::size_t>(count));
        g.used[static_cast<std::size_t>(i)] = 0;
        game.heap_pointer(b + 0x330, true);
        game.heap_pointer(b + 0x188, true);
    }
    if (!g.used[static_cast<std::size_t>(i)])
        g.units[static_cast<std::size_t>(i)] = new_ground_unit(game);
    GroundUnit& u = *g.units[static_cast<std::size_t>(i)];
    if (u.get<int32_t>(0x138) == -1)
        u.set<int32_t>(0x138, u.get<int32_t>(0x190));
    g.used[static_cast<std::size_t>(i)] = 1;
    u.set<int32_t>(0x15c, design);
    const int n = u.get<int32_t>(0x190) + 1;
    set_members(u, n);
    u.set<uint32_t>(0x154, 0x48454150u); // heap
    u.set<uint32_t>(0x19c, 0x48454150u);
    u.list154.back() = 1;
    u.list19c.back() = -1;
    u.raw[0x125] = 0;
    if (hp == 0x8000) {
        u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x8000);
        hp = 1;
    }
    u.list19c.back() = source;
    u.set<int32_t>(0x158, hp);
    u.list154.back() = hp;
    if (n != 1)
        return i;
    u.set<int32_t>(0x194, owner);
    u.set<int32_t>(0x198, owner);
    if (u.get<float>(0x1c0) != 0.0f) { // (0 from the constructor)
        u.set<int32_t>(0x1c0, 0);
        u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x200);
    }
    u.set<int32_t>(0x1c4, 0);
    u.set<float>(0x150, 3.0f);
    u.set<float>(0x108, 2.5f);
    u.set<float>(0x110, 0.15f);
    u.set<float>(0x114, 0.3f);
    {
        const int bonus = static_cast<int>((u.get<uint32_t>(0x188) >> 20) & 1) * 2;
        const float r = static_cast<float>(ftol(static_cast<double>(static_cast<float>(bonus)) + 1.0f));
        if (r > u.get<float>(0x148))
            u.set<float>(0x148, r);
    }
    u.set<int32_t>(0x1b8, 0);
    u.set<int32_t>(0x1bc, -1);
    u.set<int32_t>(0x280, m.at<int32_t>(b + 0x18c));
    u.set<int32_t>(0x1c8, 0);
    u.set<int32_t>(0x228, 0);
    u.set<int32_t>(0x244, i);
    u.set<float>(0xe0, 0.65f);
    u.set<float>(0xe4, 1.0f);
    u.set<int32_t>(0x248, 0);
    check_group_collision(game, u, gx, gy);
    u.set<int32_t>(0x134, design_field(game, u.get<int32_t>(0x198), u.get<int32_t>(0x15c), 0x44) - 0x13);
    u.set<uint32_t>(0x18c, u.get<uint32_t>(0x18c) | 2);
    for (uint32_t bit : {2u, 4u, 0x8000000u})
        if (flags & bit)
            u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | bit);
    update_unit_properties(game, planet, i);
    const int chassis = u.get<int32_t>(0x134);
    if (chassis >= 0 && chassis < 5) {
        u.set<float>(0x150, static_cast<float>(ftol(m.at<float>(0x6ace9c + static_cast<uint32_t>(chassis) * 4))));
        u.set<float>(0x108, 2.5f);
        u.set<float>(0x110, 0.15f);
        u.set<float>(0x114, 0.3f);
        const float c = m.at<float>(0x6aceb0 + static_cast<uint32_t>(chassis) * 4);
        u.set<float>(0xe0, c);
        u.set<float>(0xe4, static_cast<float>(static_cast<double>(c) * 1.5));
    }
    u.set<int32_t>(0x168, 1);
    const bool anim = m.at<uint8_t>(0x96e40c) != 0; // g_UI_AnimInProgress
    if (m.at<int32_t>(0x99c008) == 3 && !anim) {     // g_CurrentViewMode: the colony
        if (!m.at<uint8_t>(0x990a61) && m.at<int32_t>(0x982960) == planet && !(u.get<uint32_t>(0x188) & 0x10)) {
            u.set<int32_t>(0x168, 0);
            game.not_ported("AddTankToPlanet: UpdateGroundWarObjects (the colony view)");
        }
        return i;
    }
    if (anim && owner == 8)
        u.set<int32_t>(0x168, 2);
    return i;
}

int count_groups(Game& game, int planet, int owner)
{
    auto& m = game.mem;
    int n = 0;
    for (int i = 0; i < m.at<int32_t>(grwar_battle(planet) + 0x180); i++)
        if (used_at(game, planet, i)) {
            const GroundUnit& u = unit_at(game, planet, i);
            if (!(u.get<uint32_t>(0x188) & 0x4028000u) && u.get<int32_t>(0x194) == owner)
                n++;
        }
    return n;
}

// The planet's used units of `owner` without flags 0x4020000 (tanks).
bool is_tank_of(Game& game, int planet, int i, int owner)
{
    if (!used_at(game, planet, i))
        return false;
    const GroundUnit& u = unit_at(game, planet, i);
    return u.get<int32_t>(0x194) == owner && !(u.get<uint32_t>(0x188) & 0x4020000u);
}

// RemoveUnitGroup (0x40d970) for a tank group (not a turret, no flag 0x20000 or
// 0x10): the slot is freed. (Its speech in the colony view is not played while
// g_UI_InteractionLocked.)
void remove_unit_group(Game& game, int planet, int i)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    if (i < 0 || i == 10000)
        return;
    m.at<uint8_t>(b + 0x8cc) = 0;
    auto& g = game.ground_units.at(static_cast<std::size_t>(planet - 1));
    if (!g.used[static_cast<std::size_t>(i)])
        return;
    GroundUnit& u = *g.units[static_cast<std::size_t>(i)];
    if (u.get<uint32_t>(0x188) & (0x4000000u | 0x20000u | 0x10u))
        throw std::logic_error("RemoveUnitGroup for a turret, a mine or a shown unit: not ported");
    if (u.raw[0x125] == 0) {
        int alive = 0;
        for (int32_t hp : u.list154)
            if (hp > 0)
                alive++;
        u.raw[0x125] = 1;
        u.set<int32_t>(0x128, alive);
    }
    if (u.get<int32_t>(0x128) == 0 && m.at<int32_t>(0x99c008) == 3 && m.at<int32_t>(0x982960) == planet &&
        !m.at<uint8_t>(0x830464))
        game.not_ported("RemoveUnitGroup: PlayRaceSpeech");
    g.used[static_cast<std::size_t>(i)] = 0;
    g.units[static_cast<std::size_t>(i)].reset();
}

// GrWar_MergeSmallestUnitGroup (0x4360f0): the owner's smallest tank group that has
// another group of its type (scanning from the end) moves its members into that
// group (the partner with the highest slot) and is removed.
bool merge_smallest_unit_group(Game& game, int planet, int owner)
{
    auto& m = game.mem;
    const int last = m.at<int32_t>(grwar_battle(planet) + 0x180) - 1;
    int src = -1, dst = -1, best = 1000000000;
    for (int i = last; i >= 0; i--) {
        if (!is_tank_of(game, planet, i, owner))
            continue;
        const GroundUnit& a = unit_at(game, planet, i);
        for (int j = last; j >= 0; j--)
            if (is_tank_of(game, planet, j, owner) &&
                a.get<int32_t>(0x15c) == unit_at(game, planet, j).get<int32_t>(0x15c) && i != j &&
                a.get<int32_t>(0x190) < best) {
                src = i;
                dst = j;
                best = a.get<int32_t>(0x190);
            }
    }
    if (src == -1)
        return false;
    GroundUnit& s = unit_at(game, planet, src);
    GroundUnit& t = unit_at(game, planet, dst);
    for (int k = s.get<int32_t>(0x190); k > 0; k--) {
        const int from = s.get<int32_t>(0x190) - 1;
        const int to = unit_group_add_slot(t);
        t.list154[static_cast<std::size_t>(to)] = s.list154[static_cast<std::size_t>(from)];
        t.list19c[static_cast<std::size_t>(to)] = s.list19c[static_cast<std::size_t>(from)];
        unit_group_drop_last(s);
        if (s.get<int32_t>(0x138) != -1 && s.get<int32_t>(0x190) <= s.get<int32_t>(0x138))
            s.set<int32_t>(0x138, -1);
    }
    t.raw[0x125] = 0;
    s.raw[0x125] = 0;
    remove_unit_group(game, planet, src);
    return true;
}

// GrWar_FindSmallestGroupOfType (0x439560).
int find_smallest_group_of_type(Game& game, int planet, int owner, int type)
{
    int best = -1, size = 100000000;
    for (int i = 0; i < game.mem.at<int32_t>(grwar_battle(planet) + 0x180); i++)
        if (is_tank_of(game, planet, i, owner)) {
            const GroundUnit& u = unit_at(game, planet, i);
            if (u.get<int32_t>(0x15c) == type && u.get<int32_t>(0x190) < size) {
                best = i;
                size = u.get<int32_t>(0x190);
            }
        }
    return best;
}

// GrWar_EvenOutGroupsOfType (0x4395c0): per design (in order of first appearance),
// members move from the largest group of the owner (flags not checked) to the
// smallest tank group until they differ by at most one.
void even_out_groups_of_type(Game& game, int planet, int owner)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    std::vector<int> types;
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++)
        if (is_tank_of(game, planet, i, owner)) {
            const int t = unit_at(game, planet, i).get<int32_t>(0x15c);
            if (std::find(types.begin(), types.end(), t) == types.end())
                types.push_back(t);
        }
    for (std::size_t k = 0; k < types.size();) {
        int big = -1, size = 0;
        for (int i = 0; i < m.at<int32_t>(b + 0x180); i++)
            if (used_at(game, planet, i)) {
                const GroundUnit& u = unit_at(game, planet, i);
                if (u.get<int32_t>(0x194) == owner && u.get<int32_t>(0x15c) == types[k] && size < u.get<int32_t>(0x190)) {
                    size = u.get<int32_t>(0x190);
                    big = i;
                }
            }
        const int small = find_smallest_group_of_type(game, planet, owner, types[k]);
        if (big != -1 && small != -1 && big != small) {
            GroundUnit& s = unit_at(game, planet, small);
            GroundUnit& l = unit_at(game, planet, big);
            const int ns = s.get<int32_t>(0x190), nl = l.get<int32_t>(0x190);
            int move = (nl + ns) / 2 - ns;
            if (nl < move)
                move = nl;
            if (move > 0) {
                for (; move != 0; move--) {
                    const int from = l.get<int32_t>(0x190) - 1;
                    const int to = unit_group_add_slot(s);
                    s.list154[static_cast<std::size_t>(to)] = l.list154[static_cast<std::size_t>(from)];
                    s.list19c[static_cast<std::size_t>(to)] = l.list19c[static_cast<std::size_t>(from)];
                    unit_group_drop_last(l);
                }
                s.raw[0x125] = 0;
                l.raw[0x125] = 0;
                continue; // the same design again
            }
        }
        k++;
    }
}

// GrWar_LargestGroupSize (0x439500).
int largest_group_size(Game& game, int planet, int owner)
{
    int size = 0;
    for (int i = 0; i < game.mem.at<int32_t>(grwar_battle(planet) + 0x180); i++)
        if (is_tank_of(game, planet, i, owner) && size < unit_at(game, planet, i).get<int32_t>(0x190))
            size = unit_at(game, planet, i).get<int32_t>(0x190);
    return size;
}

// GrWar_SplitOffLastUnit (0x439850): the group's last member becomes a group of
// its own on a free spot (near 120, 120 for a unit not of the planet's owner). It
// gets the group's hit points (+0x158), not the member's own.
void split_off_last_unit(Game& game, int planet, int i)
{
    auto& m = game.mem;
    int x = 0, y = i;
    bool found = false;
    if (static_cast<uint32_t>(unit_at(game, planet, i).get<int32_t>(0x194)) != g::Planet_Owner(m, planet))
        found = colony_find_tank_spot(game, planet, x, y, 0x78, 0x78);
    if (!found && !colony_find_tank_spot(game, planet, x, y, -1, -1))
        throw std::logic_error("GrWar_SplitOffLastUnit: no free spot (the original uses its stale x, y)");
    GroundUnit* old = &unit_at(game, planet, i);
    const int k = add_tank_to_planet(game, planet, old->get<int32_t>(0x15c), old->get<int32_t>(0x158),
                                     old->get<int32_t>(0x194), old->list19c.back(), false, x, y,
                                     old->get<uint32_t>(0x188));
    old = &unit_at(game, planet, i); // (the list may have grown)
    GroundUnit& u = unit_at(game, planet, k);
    const uint32_t prev = u.get<uint32_t>(0x188);
    uint32_t f = old->get<uint32_t>(0x188);
    u.set<uint32_t>(0x18c, old->get<uint32_t>(0x18c));
    u.set<int32_t>(0x278, old->get<int32_t>(0x278));
    f = (prev & 0x10) ? (f | 0x10) : (f & ~0x10u);
    f = (prev & 0x20) ? (f | 0x20) : (f & ~0x20u);
    u.set<uint32_t>(0x188, f);
    if (!(f & 0x20000000u)) {
        u.set<uint32_t>(0x188, f & 0xfffff27fu);
        u.set<int32_t>(0x1b8, 0);
        u.set<int32_t>(0x1bc, -1);
        u.set<int32_t>(0x23c, 10000);
        u.set<int32_t>(0x1b0, u.get<int32_t>(0x1a0));
        u.set<int32_t>(0x1b4, u.get<int32_t>(0x1a4));
    }
    unit_group_drop_last(*old);
}
} // namespace

void building_add_turrets(Game& game, int type, int owner, int slot, int planet)
{
    if (type < 0x1c || type > 0x23)
        return;
    auto& m = game.mem;
    const BuildingRecord& rec = game.buildings.at(static_cast<std::size_t>(planet)).at(static_cast<std::size_t>(slot));
    const int ix = ftol(rec.get<float>(0xc)), iy = ftol(rec.get<float>(0x10));
    auto scale = [](int i) {
        float v = static_cast<float>(i);
        v = v / 2.0f;
        return static_cast<float>(static_cast<double>(v) / 99.0 * 100.0);
    };
    const float bx = scale(ix), by = scale(iy);
    const double w = m.at<float>(0x6aea8c), h = m.at<float>(0x6aea90); // g_PlanetWidth / g_PlanetHeight
    float x = static_cast<float>(-(w * bx / 99.0 - w / 2.0));
    float y = static_cast<float>(h * by / 99.0 - h / 2.0);
    const float fy4 = static_cast<float>(static_cast<double>(iy) / 4.0);
    const float fx4 = static_cast<float>(static_cast<double>(ix) / 4.0);
    float z = 0.0f;
    if (fx4 <= 200.0f && fy4 <= 200.0f)
        z = colony_get_terrain_height(game, fx4, fy4, planet - 1);
    int hp = m.at<int32_t>(0x6a2290 + static_cast<uint32_t>(type) * 0x24); // g_BuildingType_HitPoints
    const int ttype = type + 0x85;
    auto add = [&](int part, double px, double py) {
        add_turret_to_planet(game, planet, ttype, part, owner, slot, static_cast<float>(px), static_cast<float>(py), z);
        hp -= part;
    };
    auto sub = [](float v, double d) { return static_cast<double>(v) - d; };
    if (type <= 0x1f) {
        z = static_cast<float>(sub(z, 20.0));
        add(hp, sub(x, 20.0), sub(y, 20.0));
    } else if (type == 0x20) {
        z = static_cast<float>(sub(z, 133.0));
        add(hp, x, y);
    } else if (type == 0x21) { // 4 turrets 50 apart
        z = static_cast<float>(sub(z, 65.0));
        const float x1 = static_cast<float>(x + 50.0), y1 = static_cast<float>(y + 50.0);
        const float x2 = static_cast<float>(sub(x, 50.0)), y2 = static_cast<float>(sub(y, 50.0));
        add(hp / 4, x1, y1);
        add(hp / 3, x2, y1);
        add(hp / 2, x2, y2);
        add(hp, x1, y2);
    } else if (type == 0x22) { // 4 turrets, shifted
        z = static_cast<float>(sub(z, 60.0));
        const float x1 = static_cast<float>(x + 70.0 - 25.0), y1 = static_cast<float>(y + 70.0 - 25.0);
        const float x2 = static_cast<float>(sub(x, 70.0) - 25.0 + 10.0), y2 = static_cast<float>(sub(y, 70.0) - 25.0 + 10.0);
        add(hp / 4, x1, y1);
        add(hp / 3, x2, y1);
        add(hp / 2, x2, y2);
        add(hp, x1, y2);
    } else { // 0x23: 6 turrets
        z = static_cast<float>(sub(z, 68.0));
        const float x1 = static_cast<float>(x + 75.0), y1 = static_cast<float>(y + 75.0);
        const float x2 = static_cast<float>(sub(x, 75.0)), y2 = static_cast<float>(sub(y, 75.0));
        add(hp / 6, x1, y1);
        add(hp / 5, x2, y1);
        add(hp / 4, x2, y2);
        add(hp / 3, x1, y2);
        add(hp / 2, x + 110.0, y);
        add(hp, sub(x, 110.0), y);
    }
}

void reset_planet_unit_states(Game& game, int planet, int slot)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    const int count = m.at<int32_t>(b + 0x180);
    for (int i = 0; i < count; i++) {
        GroundUnit* u = grwar_unit(game, planet, i);
        if (u && u->get<int32_t>(0x238) == slot) {
            u->set<uint32_t>(0x18c, u->get<uint32_t>(0x18c) & ~4u);
            m.at<uint8_t>(b + 0x8cc) = 0;
        }
    }
}

void update_planet_unit_counts(Game& game, int design, int planet)
{
    auto& m = game.mem;
    int x = 0, y = planet;
    if (!colony_find_tank_spot(game, planet, x, y, -1, -1))
        throw std::logic_error("UpdatePlanetUnitCounts: no free spot (the original uses its stale x, y)");
    const int owner = static_cast<int>(g::Planet_Owner(m, planet));
    const int chassis = design_field(game, owner, design, 0x44);
    const int hp = m.at<int32_t>(0x6ace88 + static_cast<uint32_t>(chassis - 0x13) * 4); // g_GrWar_ChassisHitPoints
    const int i = add_tank_to_planet(game, planet, design, hp, owner, -planet, true, x, y, 0);
    GroundUnit& u = unit_at(game, planet, i);
    u.set<float>(0x150, 3.0f);
    u.set<float>(0x108, 2.5f);
    u.set<float>(0x110, 0.15f);
    u.set<float>(0x114, 0.3f);
}

void rearrange_tank_groups(Game& game, int planet, int owner)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    m.at<uint8_t>(0x830464) = 1; // g_UI_InteractionLocked
    while (count_groups(game, planet, owner) >= 20 && merge_smallest_unit_group(game, planet, owner) &&
           merge_smallest_unit_group(game, planet, owner) && merge_smallest_unit_group(game, planet, owner)) {
    }
    for (;;) {
        even_out_groups_of_type(game, planet, owner);
        if (count_groups(game, planet, owner) >= 20 || largest_group_size(game, planet, owner) < 2)
            break;
        int big = -1, size = 0;
        for (int i = 0; i < m.at<int32_t>(b + 0x180); i++)
            if (used_at(game, planet, i) && unit_at(game, planet, i).get<int32_t>(0x194) == owner &&
                size < unit_at(game, planet, i).get<int32_t>(0x190)) {
                size = unit_at(game, planet, i).get<int32_t>(0x190);
                big = i;
            }
        if (unit_at(game, planet, big).get<int32_t>(0x190) == 1)
            return; // (g_UI_InteractionLocked stays set)
        split_off_last_unit(game, planet, big);
    }
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
        if (!used_at(game, planet, i))
            continue;
        GroundUnit& u = unit_at(game, planet, i);
        u.set<int32_t>(0x138, -1);
        if (u.get<uint32_t>(0x18c) & 2) {
            u.set<float>(0x150, 3.0f);
            u.set<float>(0x108, 2.5f);
            u.set<float>(0x110, 0.15f);
            u.set<float>(0x114, 0.3f);
            u.set<uint32_t>(0x18c, u.get<uint32_t>(0x18c) & ~2u);
        }
    }
    m.at<uint8_t>(0x830464) = 0;
}

void grwar_forget_group_as_target(Game& game, int planet, int i)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    if (i == 10000)
        return;
    for (int k = 0; k < m.at<int32_t>(b + 0x180); k++) {
        if (!used_at(game, planet, k))
            continue;
        GroundUnit& u = unit_at(game, planet, k);
        const int target = (u.get<uint32_t>(0x188) & 0x100) ? u.get<int32_t>(0x23c) : 10000;
        if (target == i) {
            u.raw[0x285] = 1;
            u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & 0xfffff6ffu);
        }
        if (u.get<int32_t>(0x27c) == i) {
            u.set<int32_t>(0x27c, 10000);
            u.raw[0x285] = 1;
        }
    }
    if (m.at<int32_t>(b + 0xe0) > 0 || m.at<int32_t>(b + 0xe4) > 0)
        throw std::logic_error("GrWar_ForgetGroupAsTarget: the battle's shots (+0xd4, +0xdc) are not ported");
}

void grwar_remove_unit_group(Game& game, int planet, int i)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    if (i < 0 || i == 10000)
        return;
    m.at<uint8_t>(b + 0x8cc) = 0;
    if (!used_at(game, planet, i))
        return; // LogError: removing a group that does not exist
    const auto colony_view = [&] { return m.at<int32_t>(0x99c008) == 3 && m.at<int32_t>(0x982960) == planet; };
    const auto ui_free = [&] { return !m.at<uint8_t>(0x96e40c) && !m.at<uint8_t>(0x990a61); }; // no animation, no view switch
    GroundUnit& u = unit_at(game, planet, i);
    const uint32_t flags = u.get<uint32_t>(0x188);
    if ((flags & 0x4000000) && !m.at<uint8_t>(0x83045c)) { // a turret, not during GrWar_RemoveBuildingTurrets
        u.set<uint32_t>(0x188, flags | 2);
        const int slot = u.get<int32_t>(0x238);
        u.list154.at(0) = 0;
        int alive = 0;
        for (int k = 0; k < m.at<int32_t>(b + 0x180); k++)
            if (used_at(game, planet, k)) {
                const GroundUnit& t = unit_at(game, planet, k);
                const uint32_t f = t.get<uint32_t>(0x188);
                if ((f & 0x4000000) && t.get<int32_t>(0x238) == slot && !(f & 2))
                    alive++;
            }
        if (alive)
            return;
        if (game.buildings.at(static_cast<std::size_t>(planet)).at(static_cast<std::size_t>(slot)).type() == 0)
            return;
        remove_building_from_planet(game, planet, slot);
        if (slot == m.at<int32_t>(0x992ccc) && colony_view()) // g_SelectedUnit_Index
            m.at<int32_t>(0x992ccc) = 0;
        grwar_forget_group_as_target(game, planet, -slot);
        return;
    }
    const float x = u.get<float>(0x1d4), y = u.get<float>(0x1d8);
    if (flags & 0x10) {
        game.not_ported("RemoveUnitGroup: UnregisterObject (the colony view)");
        u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & ~0x10u);
    }
    int alive_members;
    if (!u.raw[0x125]) {
        alive_members = 0;
        for (int k = 0; k < u.get<int32_t>(0x190); k++)
            if (u.list154.at(static_cast<std::size_t>(k)) > 0)
                alive_members++;
        u.raw[0x125] = 1;
        u.set<int32_t>(0x128, alive_members);
    } else
        alive_members = u.get<int32_t>(0x128);
    if (alive_members == 0 && colony_view() && !m.at<uint8_t>(0x830464) && ui_free() && !m.at<uint8_t>(b + 0x88c))
        game.not_ported("RemoveUnitGroup: PlayRaceSpeech (a group lost)");
    auto& g = game.ground_units.at(static_cast<std::size_t>(planet - 1));
    g.used[static_cast<std::size_t>(i)] = 0;
    if (u.get<uint32_t>(0x188) & 0x20000) { // it explodes
        for (int k = 0; k < m.at<int32_t>(b + 0x180); k++)
            if (used_at(game, planet, k)) {
                GroundUnit& t = unit_at(game, planet, k);
                if (t.get<int32_t>(0x254) == u.get<int32_t>(0x1a0) && t.get<int32_t>(0x258) == u.get<int32_t>(0x1a4)) {
                    t.set<int32_t>(0x254, 0);
                    t.set<int32_t>(0x258, 0);
                }
            }
        if (colony_view() && ui_free())
            throw std::logic_error("RemoveUnitGroup: an explosion in the colony view (its effects draw rand(): not ported)");
        game.crt.rand(); // the explosion sound, one of five
        for (int k = 0; k < m.at<int32_t>(b + 0x180); k++) {
            if (!used_at(game, planet, k) || k == i)
                continue;
            const GroundUnit& t = unit_at(game, planet, k);
            const uint32_t f = t.get<uint32_t>(0x188);
            if ((f & 2) || (f & 0x40000000) || (t.raw[0x18c] & 4))
                continue;
            const float dy = t.get<float>(0x1d8) - y, dx = t.get<float>(0x1d4) - x;
            const float d2 = static_cast<float>(static_cast<double>(dx) * dx + static_cast<double>(dy) * dy);
            if (!(d2 < 10000.0f))
                continue;
            const float near = static_cast<float>(100.0 - std::sqrt(static_cast<double>(d2)));
            const int damage = static_cast<int32_t>(static_cast<double>(near) * 500.0);
            if (grwar_damage_target(game, planet, k, damage, 10000)) {
                grwar_remove_unit_group(game, planet, k);
                grwar_forget_group_as_target(game, planet, k);
            }
        }
    }
    g.units[static_cast<std::size_t>(i)].reset();
}

void grwar_remove_building_turrets(Game& game, int planet, int slot)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    m.at<uint8_t>(0x83045c) = 1; // g_GrWar_RemovingBuildingTurrets
    m.at<uint8_t>(b + 0x8cc) = 0;
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++)
        if (used_at(game, planet, i)) {
            const GroundUnit& u = unit_at(game, planet, i);
            if ((u.get<uint32_t>(0x188) & 0x4000000) && u.get<int32_t>(0x238) == slot) {
                grwar_remove_unit_group(game, planet, i);
                grwar_forget_group_as_target(game, planet, i);
            }
        }
    m.at<uint8_t>(0x83045c) = 0;
}

bool grwar_damage_target(Game&, int, int target, int damage, int attacker)
{
    throw std::logic_error("GrWar_DamageTarget (not ported): target " + std::to_string(target) + " damage " +
                           std::to_string(damage) + " attacker " + std::to_string(attacker));
}

bool grwar_remove_one_tank(Game& game, int planet, int design, int owner)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    int found = -1;
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++)
        if (used_at(game, planet, i)) {
            const GroundUnit& u = unit_at(game, planet, i);
            if (u.get<int32_t>(0x15c) == design && u.get<int32_t>(0x194) == owner && !(u.get<uint32_t>(0x188) & 0x8000))
                found = i;
        }
    if (found < 0)
        return false;
    GroundUnit& u = unit_at(game, planet, found);
    if (u.get<int32_t>(0x190) != 1) {
        u.set<int32_t>(0x190, u.get<int32_t>(0x190) - 1); // (the lists keep their size)
        u.list154.resize(static_cast<std::size_t>(u.get<int32_t>(0x190)));
        u.list19c.resize(static_cast<std::size_t>(u.get<int32_t>(0x190)));
        u.raw[0x125] = 0;
        return true;
    }
    if ((u.get<uint32_t>(0x188) & 0x10) && m.at<int32_t>(0x99c008) == 3 && !m.at<uint8_t>(0x96e40c) &&
        !m.at<uint8_t>(0x990a61) && m.at<int32_t>(0x982960) == planet)
        game.not_ported("GrWar_RemoveOneTank: UnregisterObject (the colony view)");
    grwar_forget_group_as_target(game, planet, found);
    auto& g = game.ground_units.at(static_cast<std::size_t>(planet - 1));
    g.used[static_cast<std::size_t>(found)] = 0;
    g.units[static_cast<std::size_t>(found)].reset();
    return true;
}

void grwar_initialize_invasion_effect(Game& game, int fleet, int planet, bool simulated)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    m.at<uint8_t>(0x83043e) = 1;              // (g_ColonyCam_ZoomKeys + 2)
    m.at<int32_t>(b + 0x338) = fleet;         // the invading fleet
    const int owner = game.fleet(fleet)[0x15];
    int x = 0, y = 0; // the original's are not set before the first spot is found
    for (int s = 1; s <= m.at<int32_t>(0x96df60); s++) { // g_TankStackCount
        const uint32_t S = 0x999fa0 + static_cast<uint32_t>(s) * 8;
        const int16_t design = m.at<int16_t>(S + 2);
        if (design == 0x7fff || m.at<int16_t>(S) != fleet || field<int16_t>(game.design(owner, design), 0x16) != 2)
            continue;
        for (int k = 0; k < m.at<int32_t>(S + 4); k++) {
            // (GameYield(1) between tanks)
            if (simulated) {
                x = 100;
                y = 100;
            } else if (!colony_find_tank_spot(game, planet, x, y, 0x78, 0x78) &&
                       !colony_find_tank_spot(game, planet, x, y, -1, -1))
                throw std::logic_error("GrWar_InitializeInvasionEffect: no free spot (the original keeps its old x, y)");
            const int chassis = design_field(game, owner, design, 0x44);
            const int hp = m.at<int32_t>(0x6ace88 + static_cast<uint32_t>(chassis - 0x13) * 4); // g_GrWar_ChassisHitPoints
            const int i = add_tank_to_planet(game, planet, design, hp, owner, fleet, true, x, y, 0);
            if (!m.at<uint8_t>(0x99c582)) {
                GroundUnit& u = unit_at(game, planet, i);
                u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x8000002u);
            }
            if (m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(owner)) != 1) { // the computer lands them at once
                GroundUnit& u = unit_at(game, planet, i);
                check_group_collision(game, u, x, y);
                u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & ~2u);
                u.set<uint32_t>(0x278, (u.get<uint32_t>(0x278) & ~0x25u) | 0x1a);
            }
            if (unit_at(game, planet, i).get<uint32_t>(0x188) & 0x400000u) {
                // a second unit tied to it (flag 0x400000 from the design)
                if (!colony_find_tank_spot(game, planet, x, y, -1, -1))
                    throw std::logic_error("GrWar_InitializeInvasionEffect: no free spot (the original keeps its old x, y)");
                const int j = add_tank_to_planet(game, planet, design, 0x8000, owner, -1, true, x, y, 0);
                GroundUnit& v = unit_at(game, planet, j);
                check_group_collision(game, v, x, y);
                unit_at(game, planet, i).set<int32_t>(0x1e4, j);
                v.set<int32_t>(0x1e0, i);
                v.set<float>(0x150, 3.0f);
                v.set<float>(0x108, 2.5f);
                v.set<float>(0x110, 0.15f);
                v.set<float>(0x114, 0.3f);
                v.set<uint32_t>(0x188, v.get<uint32_t>(0x188) | 0x8000002u);
            }
        }
        tanks_remove(game, fleet, design, m.at<int32_t>(S + 4));
    }
    rearrange_tank_groups(game, planet, game.fleet(fleet)[0x15]);
}

namespace {

// GrWar_ResetMinesAndPods (0x439c40), thiscall on the planet's battle: mines are
// removed; Repair pods (+0x1d0 bit 0x10) get 3 charges per member (+0x120), air and
// laser strike pods (bits 0x8, 0x20) one per member (+0x288).
void grwar_reset_mines_and_pods(Game& game, int planet)
{
    auto& m = game.mem;
    for (int i = 0; i < m.at<int32_t>(grwar_battle(planet) + 0x180); i++) {
        if (!used_at(game, planet, i))
            continue;
        GroundUnit& u = unit_at(game, planet, i);
        if (u.get<uint32_t>(0x188) & 0x20000u)
            throw std::logic_error("GrWar_ResetMinesAndPods: a mine (RemoveUnitGroup, then the freed unit is read)");
        const int members = u.get<int32_t>(0x190);
        if (u.raw[0x1d0] & 0x10)
            u.set<int32_t>(0x120, members * 3);
        u.set<int32_t>(0x288, (u.raw[0x1d0] & 0x28) ? members : 0);
    }
}

// FinalizeGroundBattleOutcome (0x425950), thiscall on the planet's battle: every
// living member of every group (not turrets) is back at full hit points (+0x158).
void finalize_ground_battle_outcome(Game& game, int planet)
{
    for (int i = 0; i < game.mem.at<int32_t>(grwar_battle(planet) + 0x180); i++) {
        if (!used_at(game, planet, i))
            continue;
        GroundUnit& u = unit_at(game, planet, i);
        if (u.get<uint32_t>(0x188) & 0x4000000u)
            continue;
        for (int32_t& hp : u.list154)
            if (hp > 0)
                hp = u.get<int32_t>(0x158);
    }
}

} // namespace

void end_colony_ground_battle(Game& game, int planet, int winner, bool simulated)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    const uint32_t rec = g::kPlanetRecords + static_cast<uint32_t>(planet) * g::kPlanetRecordSize;
    grwar_reset_mines_and_pods(game, planet);
    const int invader = m.at<int32_t>(b + 0x338);
    if (invader > 0)
        game.fleet(invader)[0x52] &= 0xfe;
    m.at<uint8_t>(rec + 0x64) = 0; // g_Planet_GroundWarOn
    if (winner == -10)
        winner = m.at<uint8_t>(rec + 0x20);
    if (!simulated)
        throw std::logic_error("EndColonyGroundBattle after a played battle: not ported");
    if (winner == m.at<int32_t>(0x6d2c68) && m.at<int32_t>(0xbca2b8) == 0x21) { // Tutorial_SignalEvent(0x21)
        m.at<int32_t>(0xbca2b8) = 0;
        if (m.at<uint8_t>(0xbc8198))
            throw std::logic_error("Tutorial_SignalEvent: the tutorial's click wait (not ported)");
    }
    if (m.at<uint8_t>(0x750800) && m.at<int32_t>(0x99c008) == 3 && !m.at<uint8_t>(0x990a61) && !m.at<uint8_t>(0x96e40c) &&
        m.at<int32_t>(0x982960) == planet) {
        m.at<uint8_t>(0x750800) = 0; // g_Colony_Placing
        m.at<uint8_t>(0x824a60) = 1; // g_Colony_PlacementModelRemove
    }
    for (uint32_t a : {0x7f8ab0u, 0x824a58u, 0x779758u, 0x824fc0u}) // the colony screen's lists close
        m.at<uint8_t>(a) = 0;

    // The other empires' surviving tanks go back to their fleet when it has room,
    // else to a fleet of theirs with room within 20 (measured from fleet 0, then from
    // each fleet found: a bug), else they are lost.
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
        if (!used_at(game, planet, i))
            continue;
        const GroundUnit& u = unit_at(game, planet, i);
        const int owner = u.get<int32_t>(0x198);
        if (owner == m.at<uint8_t>(rec + 0x20) || (u.get<uint32_t>(0x188) & 0x28000u))
            continue;
        const int members = u.get<int32_t>(0x190), design = u.get<int32_t>(0x15c);
        int f = u.list19c.empty() ? 0 : u.list19c[0];
        if (f < 0 || game.fleet(f)[0x15] != owner)
            f = 0;
        const auto has_room = [&](int g) { return field<int32_t>(game.fleet(g), 0x5c) < field<int32_t>(game.fleet(g), 0x78); };
        if (!has_room(f) || f == 0) {
            f = 0;
            int ref = 0;
            for (int g = 1; g <= m.at<int32_t>(0x993a58); g++) {
                uint8_t* G = game.fleet(g);
                if (G[0x15] != owner || !has_room(g))
                    continue;
                uint8_t* R = game.fleet(ref);
                const double d = std::fabs(static_cast<double>(field<float>(R, 0x30)) - field<float>(G, 0x30)) +
                                 std::fabs(static_cast<double>(field<float>(R, 0x34)) - field<float>(G, 0x34));
                if (d <= 20.0) {
                    f = g;
                    ref = g;
                }
            }
        }
        if (f != 0)
            add_unit_to_fleet(game, f, design, members);
        const int partner = unit_at(game, planet, i).get<int32_t>(0x1e4);
        if (partner != -1) {
            remove_unit_group(game, planet, partner);
            grwar_forget_group_as_target(game, planet, partner);
        }
        remove_unit_group(game, planet, i);
        grwar_forget_group_as_target(game, planet, i);
    }
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++)
        if (used_at(game, planet, i) && (unit_at(game, planet, i).get<uint32_t>(0x188) & 0x8000u)) {
            grwar_forget_group_as_target(game, planet, i);
            remove_unit_group(game, planet, i);
        }
    // (after a played battle the winner takes the planet here)
    if (g::Planet_BuildingCount(m, planet) == 0)
        planet_change_owner(game, planet, 0);
    // the colony view's terrain grid and object lists are freed
    const uint32_t c = 0x76cac0 + static_cast<uint32_t>(planet) * 0xc0; // g_ColonyGround_Records
    colony_free_proximity_map(game, planet);
    if (m.at<uint8_t>(c + 0xa8)) {
        m.at<int32_t>(c + 0xb0) = 0;
        m.at<int32_t>(c + 0xac) = 0;
        for (uint32_t k = 0; k < 14; k++) {
            m.at<int32_t>(c + 0x38 + k * 4) = 0;
            m.at<int32_t>(c + 0x70 + k * 4) = 0;
        }
        m.at<uint8_t>(c + 0xa8) = 0;
    }
    for (uint32_t k = 0; k < 16; k++) // g_GrWar_RetreatE1.. (18 bytes)
        m.at<uint8_t>(b + 0x89f + k) = 0;
    m.at<uint16_t>(b + 0x8af) = 0;
    finalize_ground_battle_outcome(game, planet);
    // A bug: the tank groups rearranged are those of the owner of planet - 1.
    rearrange_tank_groups(game, planet, m.at<uint8_t>(rec - g::kPlanetRecordSize + 0x20));
    if (planet == m.at<int32_t>(0x982960))
        game.not_ported("RefreshCurrentPlanetUI");
    m.at<int32_t>(0x99ec70) = 0; // g_Net_GroundBattleActive
}

void simulate_ground_battle(Game& game, int planet)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    m.at<int32_t>(0x830460) = 0; // g_GrWarSim_Step
    m.at<uint8_t>(b + 0x88c) = 1;
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
        if (!used_at(game, planet, i))
            continue;
        GroundUnit& u = unit_at(game, planet, i);
        uint32_t f = u.get<uint32_t>(0x188) & 0xfffff6ffu;
        u.set<uint32_t>(0x188, f);
        if (!(f & 0x20000000u)) {
            u.set<int32_t>(0x1b8, 0);
            u.set<uint32_t>(0x188, f & 0xfffff27fu);
            u.set<int32_t>(0x1b0, u.get<int32_t>(0x1a0));
            u.set<int32_t>(0x1bc, -1);
            u.set<int32_t>(0x23c, 10000);
            u.set<int32_t>(0x1b4, u.get<int32_t>(0x1a4));
        }
    }
    if (grwar_get_winner(game, planet) == -1)
        throw std::logic_error("SimulateGroundBattle: the fight itself is not ported yet");
    // (the battle report goes to the game log)
    end_colony_ground_battle(game, planet, grwar_get_winner(game, planet), true);
    m.at<uint8_t>(b + 0x88c) = 0;
}

} // namespace ig2
