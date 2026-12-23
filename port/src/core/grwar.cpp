#include "core/notify.h"
#include "core/grwar.h"
#include "core/x87vec.h"
#include "core/starmap_sim.h"
#include "core/battles.h"
#include "core/session.h"

#include "core/game.h"
#include "core/globals.h"
#include "core/trade.h"
#include "core/buildings.h"
#include "core/colony.h"
#include "core/economy.h"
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
        // while it is fought, each attacking group (not a turret (+0x188 & 2), not dying
        // (& 0x40000000, & 0x1028000), not held (+0x18c & 4), not the owner's) marks the
        // fleet of its first unit (+0x19c list) as in a ground war (+0x52 |= 1)
        if (!on)
            continue;
        for (int i = 0; i < m.at<int32_t>(grwar_battle(p) + 0x180); i++) {
            const GroundUnit* u = grwar_unit(game, p, i);
            if (!u)
                continue;
            const uint32_t f = u->get<uint32_t>(0x188);
            if ((f & 2) || (f & 0x40000000) || (u->get<uint8_t>(0x18c) & 4) || u->get<uint32_t>(0x194) == m.at<uint8_t>(rec + 0x20) ||
                (f & 0x1028000) || u->list19c.empty() || u->list19c[0] <= 0)
                continue;
            game.fleet(u->list19c[0])[0x52] |= 1;
        }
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

int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); }

} // namespace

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

namespace {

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
        game.ground_war_objects ? game.ground_war_objects(t) : game.not_ported("AddTurretToPlanet: UpdateGroundWarObjects (the colony view)");
    return slot;
}


GroundUnit& unit_at(Game& game, int planet, int i)
{
    auto& u = game.ground_units.at(static_cast<std::size_t>(planet - 1)).units.at(static_cast<std::size_t>(i));
    // After a load of the original's save an unused slot has no object: the original
    // keeps the saving game's pointer there, which points at nothing in the new run.
    if (!u)
        throw std::logic_error("a ground group slot without its object read (after a load of an original save, "
                               "the original reads through the saving game's stale pointer)");
    return *u;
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

void update_unit_position(Game& game, GroundUnit& u); // grwar_engine.inc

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
    update_unit_position(game, u);
}

// GrWar_PlaceMine (0x4291e0)(x, y, owner, damage, hit points, weapon), thiscall on the
// planet's battle struct: a mine (a one-member group with flag 0x20000) on grid cell
// (x, y), unless one is there already (-1). The damage argument is never read: the
// Mine-layer's roll is thrown away. The mine's weapon bit goes to +0x1d0 (0x4000,
// 0x8000, 0x100 the machine gun, 2 the laser), with that weapon's range and reload.
int place_mine(Game& game, int planet, int x, int y, int owner, int hp, uint32_t weapon)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    auto& g = game.ground_units.at(static_cast<std::size_t>(planet - 1));
    int count = m.at<int32_t>(b + 0x180);
    for (int i = 0; i < count; i++) {
        if (!g.used[static_cast<std::size_t>(i)])
            continue;
        const GroundUnit& o = *g.units[static_cast<std::size_t>(i)];
        if ((o.get<uint32_t>(0x188) & 0x20000) && o.get<int32_t>(0x1a0) == x && o.get<int32_t>(0x1a4) == y)
            return -1;
    }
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
    g.units[static_cast<std::size_t>(slot)] = new_ground_unit(game);
    g.used[static_cast<std::size_t>(slot)] = 1;
    GroundUnit& t = *g.units[static_cast<std::size_t>(slot)];
    t.list154.push_back(hp);
    t.list19c.push_back(-1);
    t.set<int32_t>(0x190, static_cast<int32_t>(t.list154.size()));
    t.set<uint32_t>(0x154, 0x48454150u); // heap
    t.set<uint32_t>(0x19c, 0x48454150u);
    t.raw[0x125] = 0;
    t.set<int32_t>(0x158, hp);
    t.set<int32_t>(0x194, owner);
    t.set<int32_t>(0x198, owner);
    t.set<int32_t>(0x1b8, 0);
    t.set<int32_t>(0x1bc, -1);
    t.set<int32_t>(0x1c4, 0);
    t.set<uint32_t>(0x188, t.get<uint32_t>(0x188) | 0x20000);
    t.set<int32_t>(0x280, m.at<int32_t>(b + 0x18c));
    t.set<int32_t>(0x244, slot);
    t.set<int32_t>(0x11c, 1);
    t.set<int32_t>(0x150, 0);
    t.set<float>(0x108, 2.5f);
    t.set<float>(0x110, 0.15f);
    t.set<float>(0x114, 0.3f);
    t.set<float>(0xe0, 0.0f);
    t.set<float>(0xe4, 0.0f);
    t.set<uint32_t>(0x1d0, t.get<uint32_t>(0x1d0) | weapon);
    auto widen = [&](int range) {
        const int bonus = static_cast<int>((t.get<uint32_t>(0x188) >> 20) & 1) * 2;
        const float r = static_cast<float>(ftol(static_cast<double>(static_cast<float>(bonus)) + static_cast<float>(range)));
        if (r > t.get<float>(0x148))
            t.set<float>(0x148, r);
    };
    // g_GrWar_TankWeapon8_Range / 4_Range, 4_Reload / 8_Reload
    if (t.get<uint32_t>(0x1d0) & 2)
        widen(m.at<int32_t>(0x6acd54));
    if (t.get<uint32_t>(0x1d0) & 0x100)
        widen(m.at<int32_t>(0x6acd14));
    if (t.get<uint32_t>(0x1d0) & 0x100)
        t.set<float>(0x200, static_cast<float>(m.at<int32_t>(0x6acd10)));
    if (t.get<uint32_t>(0x1d0) & 2)
        t.set<float>(0x210, static_cast<float>(m.at<int32_t>(0x6acd50)));
    check_group_collision(game, t, x, y);
    t.raw[0x130] = 0;
    t.raw[0x28c] = 0;
    if (m.at<int32_t>(0x99c008) == 3 && !m.at<uint8_t>(0x96e40c) && !m.at<uint8_t>(0x990a61) &&
        m.at<int32_t>(0x982960) == planet)
        game.ground_war_objects ? game.ground_war_objects(t) : game.not_ported("GrWar_PlaceMine: UpdateGroundWarObjects (the colony view)");
    return slot;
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
            game.ground_war_objects ? game.ground_war_objects(u) : game.not_ported("AddTankToPlanet: UpdateGroundWarObjects (the colony view)");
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
    grwar_remove_unit_group(game, planet, src);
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
    // the colony battle's shots and attack effects aimed at it
    auto& g = game.ground_units.at(static_cast<std::size_t>(planet - 1));
    const auto field = [](std::vector<uint8_t>& o, std::size_t off) -> int32_t& {
        return *reinterpret_cast<int32_t*>(o.data() + off);
    };
    for (int k = 0; k < m.at<int32_t>(b + 0xe0); k++)
        if (auto& o = g.shots_d4.at(static_cast<std::size_t>(k)); !o.empty()) {
            if (field(o, 0x24) == i)
                field(o, 0x24) = 10000;
            if (field(o, 0x30) == i)
                field(o, 0x30) = 10000;
        }
    for (int k = 0; k < m.at<int32_t>(b + 0xe4); k++)
        if (auto& o = g.shots_dc.at(static_cast<std::size_t>(k)); !o.empty() && field(o, 0x30) == i)
            field(o, 0x30) = 10000;
    for (int k = 0; k < m.at<int32_t>(b + 0xe8); k++)
        if (auto& o = g.effects_d8.at(static_cast<std::size_t>(k)); !o.empty()) {
            if (field(o, 0x34) == i && field(o, 0x38) != 1)
                field(o, 0x34) = 10000;
            if (field(o, 0x40) == i && field(o, 0x38) != 1)
                field(o, 0x40) = 10000;
        }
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
        if (colony_view() && ui_free()) {
            // the blast on screen (CreateVisualEffect, one rand() for its size, and 16
            // DrawParticle, as for a fortress); then a wreck (vtable 0x67e3c0, its tick draws stream 0)
            // unless it is a turret
            { game.crt.skip(1); grwar_draw_particles(game, planet, 16, 1.5); }
            if (!(u.get<uint32_t>(0x188) & 0x4000000))
                colony_add_wreck_marker(game, planet);
        }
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
    // (the group is deleted; its pointer stays and is read again by some callers)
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

namespace {

// __ftol on the x87: values out of the int range give 0x80000000.
int32_t ftol_x87(double v)
{
    if (!(v > -2147483649.0 && v < 2147483648.0))
        return INT32_MIN;
    return static_cast<int32_t>(v);
}

// The colony view shows this planet, with no animation or view switch going on.
bool colony_view_of(Game& game, int planet)
{
    auto& m = game.mem;
    return m.at<int32_t>(0x982960) == planet && m.at<int32_t>(0x99c008) == 3 && !m.at<uint8_t>(0x96e40c) &&
           !m.at<uint8_t>(0x990a61);
}

int planet_owner(Game& game, int planet)
{
    return game.mem.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(planet) * g::kPlanetRecordSize + 0x20);
}

BuildingRecord& building_at(Game& game, int planet, int slot)
{
    return game.buildings.at(static_cast<std::size_t>(planet)).at(static_cast<std::size_t>(slot));
}

// GrBattle_CountLoss (0x466040), thiscall on the battle's loss list (+0x8c4).
void count_loss(Game& game, int planet, int kind, int owner, int type)
{
    auto& losses = game.ground_units.at(static_cast<std::size_t>(planet - 1)).losses;
    for (auto& n : losses)
        if (n[0] == kind && n[1] == owner && n[2] == type) {
            n[3]++;
            return;
        }
    losses.insert(losses.begin(), {kind, owner, type, 1});
    game.heap_pointer(grwar_battle(planet) + 0x8c4, true);
}

// GrWar_RemoveUnitFromGroup (0x412120), thiscall on the group: member k leaves (the
// lists close up and shrink), unless it is the only one. +0x120 (mines) loses 3,
// not below 0, and +0x288 (strike charges) 1.
void remove_unit_from_group(GroundUnit& u, int k)
{
    const int n = u.get<int32_t>(0x190);
    if (n == 1)
        return;
    for (int j = k; j < n - 1; j++) {
        u.list154[static_cast<std::size_t>(j)] = u.list154[static_cast<std::size_t>(j + 1)];
        u.list19c[static_cast<std::size_t>(j)] = u.list19c[static_cast<std::size_t>(j + 1)];
    }
    set_members(u, n - 1);
    u.set<int32_t>(0x120, std::max(0, u.get<int32_t>(0x120) - 3));
    if (u.get<int32_t>(0x288) > 0)
        u.set<int32_t>(0x288, u.get<int32_t>(0x288) - 1);
}

// ApplyDamageToUnit (0x4121f0)(damage, attacker), thiscall on group i: the first
// living member takes the damage, and what is left over goes to the next one. Each
// round draws a member from stream 2 that is never used. A member that dies
// releases the group it carries (+0x1e4, which takes 1 damage) and leaves the
// group; the tanks it stood for are taken from their stack (Tanks_Remove), but the
// stack is read after the member left: the next member's (a bug). True when no
// member lives: the carrier (+0x1e0) of a carried group forgets it, and a hit by an
// attacker other than 10000 counts as a loss.
bool apply_damage_to_unit(Game& game, int planet, int i, int damage, int attacker)
{
    GroundUnit& u = unit_at(game, planet, i);
    for (;;) {
        const int n = u.get<int32_t>(0x190);
        game.rng.draw(2, 0, n - 1);
        if (n < 1)
            return true;
        int k = -1;
        for (int j = 0; j < n; j++)
            if (u.list154[static_cast<std::size_t>(j)] > 0) {
                k = j;
                break;
            }
        if (k < 0)
            return true;
        const int32_t left = static_cast<int32_t>(static_cast<uint32_t>(u.list154[static_cast<std::size_t>(k)]) -
                                                  static_cast<uint32_t>(damage));
        u.list154[static_cast<std::size_t>(k)] = left;
        int32_t overflow = static_cast<int32_t>(0u - static_cast<uint32_t>(left));
        if (overflow < 0)
            overflow = 0;
        if (damage > 0) {
            u.set<int32_t>(0x25c, 10000);
            u.set<int32_t>(0x260, attacker);
        }
        if (left <= 0) {
            const int carried = u.get<int32_t>(0x1e4);
            if (carried != -1 && grwar_damage_target(game, planet, carried, 1, 10000)) {
                grwar_remove_unit_group(game, planet, carried);
                grwar_forget_group_as_target(game, planet, carried);
            }
            const int members = u.get<int32_t>(0x190);
            const int source = u.list19c.at(static_cast<std::size_t>(k + 1 < members ? k + 1 : k));
            remove_unit_from_group(u, k);
            if (!(u.get<uint32_t>(0x188) & 0x4008000u) && source < 0)
                tanks_remove(game, source, u.get<int32_t>(0x15c), 1);
        }
        bool all_dead = true;
        for (int j = 0; j < u.get<int32_t>(0x190); j++)
            if (u.list154[static_cast<std::size_t>(j)] > 0)
                all_dead = false;
        if (all_dead) {
            const uint32_t f = u.get<uint32_t>(0x188);
            if (f & 0x8000u)
                unit_at(game, planet, u.get<int32_t>(0x1e0)).set<int32_t>(0x1e4, -1);
            else if (colony_view_of(game, planet))
                // its blast on screen: CreateVisualEffect (one rand() for its size), 16
                // DrawParticle, then the sound (one rand())
                { game.crt.skip(1); grwar_draw_particles(game, planet, 16, 1.5); game.crt.skip(1); }
            if (attacker != 10000)
                count_loss(game, planet, 0, u.get<int32_t>(0x194), u.get<int32_t>(0x15c));
            u.raw[0x125] = 0;
            if (colony_view_of(game, planet) && !(f & 0x4000000u)) {
                colony_add_wreck_marker(game, planet);
            }
            return true;
        }
        if (overflow == 0)
            return false;
        damage = overflow;
    }
}

// DistributeDamageToGroup (0x40f7d0)(planet, slot, damage, attacker), thiscall on
// the planet's battle: only fortresses (building types 0x1c-0x23). Damage is shared
// out among the building's living turrets (each takes what is left / the turrets
// left); a building without one is removed. Healing (damage < 0) is shared among
// the turrets below full hit points, or revives the last dead one. Then the
// building's damage is its hit points less its turrets' first members' hit points.
void distribute_damage_to_group(Game& game, int planet, int slot, int damage, int attacker)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    const int type = building_at(game, planet, slot).type();
    if (type <= 0x1b || type >= 0x24)
        return;
    std::vector<int> turrets;
    if (damage < 0) {
        const int heal = -damage;
        int dead = -1;
        for (int k = 0; k < m.at<int32_t>(b + 0x180); k++) {
            if (!used_at(game, planet, k))
                continue;
            const GroundUnit& t = unit_at(game, planet, k);
            const uint32_t f = t.get<uint32_t>(0x188);
            if (f & 2) {
                if (t.get<int32_t>(0x238) == slot)
                    dead = k;
            } else if ((f & 0x4000000) && t.get<int32_t>(0x238) == slot && t.list154.at(0) != t.get<int32_t>(0x158))
                turrets.push_back(k);
        }
        if (turrets.size() > 10)
            throw std::logic_error("DistributeDamageToGroup: more than 10 turrets (the original's list overflows)");
        if (turrets.empty()) {
            if (dead != -1) {
                GroundUnit& t = unit_at(game, planet, dead);
                const int hp = t.get<int32_t>(0x158);
                t.list154.at(0) = heal;
                if (hp != heal && hp <= heal)
                    t.list154.at(0) = hp;
                t.set<uint32_t>(0x188, t.get<uint32_t>(0x188) & ~2u);
            }
        } else {
            int left = heal, n = static_cast<int>(turrets.size());
            for (int k : turrets) {
                GroundUnit& t = unit_at(game, planet, k);
                t.list154.at(0) += left / n;
                t.set<int32_t>(0x25c, 10000);
                t.set<int32_t>(0x260, attacker);
                if (t.get<int32_t>(0x158) < t.list154.at(0))
                    t.list154.at(0) = t.get<int32_t>(0x158);
                left -= left / n;
                n--;
            }
        }
    } else {
        for (int k = 0; k < m.at<int32_t>(b + 0x180); k++) {
            if (!used_at(game, planet, k))
                continue;
            const GroundUnit& t = unit_at(game, planet, k);
            const uint32_t f = t.get<uint32_t>(0x188);
            if (!(f & 2) && (f & 0x4000000) && t.get<int32_t>(0x238) == slot)
                turrets.push_back(k);
        }
        if (turrets.size() > 10)
            throw std::logic_error("DistributeDamageToGroup: more than 10 turrets (the original's list overflows)");
        if (turrets.empty()) {
            remove_building_from_planet(game, planet, slot);
            if (slot == m.at<int32_t>(0x992ccc) && planet == m.at<int32_t>(0x982960) && m.at<int32_t>(0x99c008) == 3)
                m.at<int32_t>(0x992ccc) = 0; // g_SelectedUnit_Index
            grwar_forget_group_as_target(game, planet, -slot);
            return;
        }
        int left = damage, n = static_cast<int>(turrets.size());
        for (int k : turrets) {
            if (apply_damage_to_unit(game, planet, k, left / n, attacker)) {
                grwar_remove_unit_group(game, planet, k);
                grwar_forget_group_as_target(game, planet, k);
            }
            left -= left / n;
            n--;
        }
    }
    int alive = 0;
    for (int k = 0; k < m.at<int32_t>(b + 0x180); k++) {
        if (!used_at(game, planet, k))
            continue;
        const GroundUnit& t = unit_at(game, planet, k);
        const uint32_t f = t.get<uint32_t>(0x188);
        if (!(f & 2) && (f & 0x4000000) && t.get<int32_t>(0x238) == slot)
            alive += t.list154.at(0);
    }
    // the type read again (asm 0x40fb1b): a building its turrets' loss removed above is
    // a free slot (type 0) by now, so its leftover damage is type 0's hit points
    // (10000) less the turrets left
    BuildingRecord& r = building_at(game, planet, slot);
    r.set<int32_t>(4, g::BuildingType_HitPoints(m, r.type()) - alive);
}

// AdjustUnitHealth (0x521010)(planet, slot, damage, skip, attacker): the building's
// damage (+4) changes by `damage`, not below 0; without skip the turrets share it.
void adjust_unit_health(Game& game, int planet, int slot, int damage, bool skip, int attacker)
{
    BuildingRecord& r = building_at(game, planet, slot);
    int32_t v = static_cast<int32_t>(static_cast<uint32_t>(r.get<int32_t>(4)) + static_cast<uint32_t>(damage));
    r.set<int32_t>(4, v < 0 ? 0 : v);
    if (!skip)
        distribute_damage_to_group(game, planet, slot, damage, attacker);
}

bool building_wrecked(Game& game, int planet, int slot)
{
    const BuildingRecord& r = building_at(game, planet, slot);
    return r.get<int32_t>(4) >= g::BuildingType_HitPoints(game.mem, r.type());
}

} // namespace

void grwar_adjust_unit_health(Game& game, int planet, int slot, int damage, bool skip, int attacker)
{
    adjust_unit_health(game, planet, slot, damage, skip, attacker);
}

bool grwar_damage_target(Game& game, int planet, int target, int damage, int attacker)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    m.at<uint8_t>(b + 0x8cc) = 0;
    if (target == 10000)
        return false;
    if (target >= 0 && !used_at(game, planet, target))
        return false;
    if (attacker != 10000 && used_at(game, planet, attacker) &&
        unit_at(game, planet, attacker).get<int32_t>(0x194) == m.at<int32_t>(0x6d2c68) && !m.at<uint8_t>(0x99c582)) {
        const int32_t bonus = m.at<int32_t>(0xba140c) + m.at<int32_t>(0xba1408) + 100; // g_StoryBonus_GroundDamage2, GroundDamage
        damage = ftol_x87(static_cast<double>(static_cast<int32_t>(static_cast<uint32_t>(bonus) * static_cast<uint32_t>(damage))) / 100.0);
    }
    if (target >= 0 && game.crt.rand() % 15 == 0 && colony_view_of(game, planet) && !m.at<uint8_t>(b + 0x88c))
        game.not_ported("GrWar_DamageTarget: PlayRaceSpeech (a hit)");
    if (target < 0) {
        const int slot = -target;
        adjust_unit_health(game, planet, slot, damage, false, attacker);
        if (!building_wrecked(game, planet, slot))
            return false;
        count_loss(game, planet, 0, planet_owner(game, planet), -static_cast<int>(building_at(game, planet, slot).type()));
        if (colony_view_of(game, planet))
            // its blast on screen: CreateVisualEffect (one rand() for its size) and 24
            // DrawParticle, their velocities not divided
            { game.crt.skip(1); grwar_draw_particles(game, planet, 24, 1.0); }
        remove_building_from_planet(game, planet, slot);
        if (slot == m.at<int32_t>(0x992ccc) && planet == m.at<int32_t>(0x982960) && m.at<int32_t>(0x99c008) == 3)
            m.at<int32_t>(0x992ccc) = 0; // g_SelectedUnit_Index
        grwar_forget_group_as_target(game, planet, target);
        return true;
    }
    GroundUnit& u = unit_at(game, planet, target);
    if (!(u.get<uint32_t>(0x188) & 0x4000000))
        return apply_damage_to_unit(game, planet, target, damage, attacker);
    // a fortress turret: the building takes the damage first
    const int slot = u.get<int32_t>(0x238);
    adjust_unit_health(game, planet, slot, damage, true, attacker);
    if (!building_wrecked(game, planet, slot))
        return apply_damage_to_unit(game, planet, target, damage, attacker);
    if (colony_view_of(game, planet))
        // its blast: CreateVisualEffect (one rand() for its size) and 16 DrawParticle
        { game.crt.skip(1); grwar_draw_particles(game, planet, 16, 1.5); }
    count_loss(game, planet, 1, planet_owner(game, planet), -static_cast<int>(building_at(game, planet, slot).type()));
    if (slot == m.at<int32_t>(0x992ccc) && planet == m.at<int32_t>(0x982960) && m.at<int32_t>(0x99c008) == 3)
        m.at<int32_t>(0x992ccc) = 0;
    remove_building_from_planet(game, planet, slot);
    grwar_forget_group_as_target(game, planet, slot); // a bug: the slot, not -slot
    return true;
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

void grwar_switch_groups_to_design(Game& game, int planet, int owner, int from, int to)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
        if (!used_at(game, planet, i))
            continue;
        GroundUnit& u = unit_at(game, planet, i);
        if ((u.get<uint32_t>(0x188) & 0x4020000) || u.get<int32_t>(0x194) != owner || u.get<int32_t>(0x15c) != from)
            continue;
        u.set<int32_t>(0x15c, to);
        update_unit_properties(game, planet, i);
    }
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
        if (unit_at(game, planet, i).get<uint32_t>(0x188) & 0x20000u) { // a mine
            grwar_remove_unit_group(game, planet, i);
            grwar_forget_group_as_target(game, planet, i);
        }
        GroundUnit& u = unit_at(game, planet, i); // (a removed mine is read after it is deleted)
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
        story_on_ground_battle_end(game, invader, planet, winner != m.at<uint8_t>(rec + 0x20));
    if (winner == m.at<int32_t>(0x6d2c68))
        tutorial_signal_event(game, 0x21);
    if (!simulated) { // the screen the battle came from comes back
        int& previous = m.at<int32_t>(0x76a46c); // g_PreviousViewMode
        if (previous == 0xb)
            previous = 2;
        if (m.at<int32_t>(0x99c008) == 3 && m.at<int32_t>(0x982960) == planet && previous > 0) {
            set_game_paused(game, m.at<uint8_t>(0x827f10) != 0, false); // g_GamePausedState
            m.at<int32_t>(0x98fd50) = previous;                       // g_RequestedViewMode
            m.at<int32_t>(0x96df64) = m.at<int32_t>(0x803088);        // g_Starmap_TargetPlanetID
            previous = 0;
        }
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
            grwar_remove_unit_group(game, planet, partner);
            grwar_forget_group_as_target(game, planet, partner);
        }
        grwar_remove_unit_group(game, planet, i);
        grwar_forget_group_as_target(game, planet, i);
    }
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++)
        if (used_at(game, planet, i) && (unit_at(game, planet, i).get<uint32_t>(0x188) & 0x8000u)) {
            grwar_forget_group_as_target(game, planet, i);
            grwar_remove_unit_group(game, planet, i);
        }
    if (!simulated && m.at<uint8_t>(rec + 0x20) != winner) { // after a played battle the winner takes it
        const int player = m.at<int32_t>(0x6d2c68);
        if (m.at<uint8_t>(rec + 0x20) == player)
            add_game_message(game, 0xb, planet_name(game, planet), true, false);
        if (winner == player && planet != m.at<int32_t>(0xba13d8)) // g_Temp_SelectedID_or_InvalidID
            add_game_message(game, 0xc, planet_name(game, planet), true, false);
        planet_change_owner(game, planet, winner);
        m.at<int32_t>(0x962080 + static_cast<uint32_t>(winner) * 4)++; // g_Empire_BattlesWon (from empire 1)
    }
    if (g::Planet_BuildingCount(m, planet) == 0)
        planet_change_owner(game, planet, 0);
    if (!simulated)
        show_combat_started_message(game);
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

namespace {

// GrWar_FindEnemyUnit_Preferred (0x42f170)(owner), thiscall on the planet's battle:
// the first group of another owner that is not paralysed (0x10000), not a dead
// turret, not a turret of a building that is off (+0x19 bit 1 clear or bit 0x20
// set) and has no Missile jammer (0x40000). 10000: none.
int find_enemy_unit_preferred(Game& game, int planet, int owner)
{
    const uint32_t b = grwar_battle(planet);
    for (int k = 0; k < game.mem.at<int32_t>(b + 0x180); k++) {
        if (!used_at(game, planet, k))
            continue;
        const GroundUnit& u = unit_at(game, planet, k);
        const uint32_t f = u.get<uint32_t>(0x188);
        if ((f & 0x10000) || ((f & 2) && (f & 0x4000000)))
            continue;
        if (f & 0x4000000) {
            const uint8_t on = building_at(game, game.mem.at<int32_t>(b + 0x18c), u.get<int32_t>(0x238)).raw[0x19];
            if (!(on & 1) || (on & 0x20))
                continue;
        }
        if (u.get<int32_t>(0x194) != owner && !(f & 0x40000))
            return k;
    }
    return 10000;
}

// GrWar_FindEnemyUnit (0x42f0c0)(owner): the preferred target, else the first group
// of another owner that is not paralysed and not a dead turret, else the first that
// is not a dead turret. 10000: none.
int find_enemy_unit(Game& game, int planet, int owner)
{
    const int preferred = find_enemy_unit_preferred(game, planet, owner);
    if (preferred != 10000)
        return preferred;
    const int n = game.mem.at<int32_t>(grwar_battle(planet) + 0x180);
    for (int pass = 0; pass < 2; pass++)
        for (int k = 0; k < n; k++) {
            if (!used_at(game, planet, k))
                continue;
            const GroundUnit& u = unit_at(game, planet, k);
            const uint32_t f = u.get<uint32_t>(0x188);
            if ((pass == 0 && (f & 0x10000)) || ((f & 2) && (f & 0x4000000)))
                continue;
            if (u.get<int32_t>(0x194) != owner)
                return k;
        }
    return 10000;
}

// The next group after `from` of another owner (inlined in SimulateGroundBattle).
int next_enemy(Game& game, int planet, int from, int owner)
{
    const int n = game.mem.at<int32_t>(grwar_battle(planet) + 0x180);
    for (int k = from + 1; k < n; k++)
        if (used_at(game, planet, k) && unit_at(game, planet, k).get<int32_t>(0x194) != owner)
            return k;
    return 10000;
}

// GrWar_SetTankTarget (0x41fe90)(target), thiscall on group i: not its own slot
// (+0x244), not its own building, not with flags 0xa0000000, not 10000. A new
// target resets the attack state; flag 0x100 is set. For a building the attack
// distance (+0x14c) is the range plus half the building's width; a group of the
// same owner that was taken over (+0x194 != +0x198) has its paralysis count cleared.
void set_tank_target(Game& game, int planet, int i, int target)
{
    auto& m = game.mem;
    GroundUnit& u = unit_at(game, planet, i);
    const uint32_t f = u.get<uint32_t>(0x188);
    if (target == u.get<int32_t>(0x244) || ((f & 0x4000000) && u.get<int32_t>(0x238) == -target) ||
        (f & 0xa0000000u) || target == 10000)
        return;
    if (u.get<int32_t>(0x23c) != target) {
        u.set<int32_t>(0x1b8, 0);
        u.set<int32_t>(0x1bc, -1);
        u.set<float>(0xf8, 300.0f);
        u.set<int32_t>(0x100, -1);
        u.set<int32_t>(0xfc, 0);
    }
    u.set<int32_t>(0x23c, target);
    u.set<uint32_t>(0x188, f | 0x100);
    const int p = u.get<int32_t>(0x280);
    if (target < 0) {
        const float half = static_cast<float>(g::BuildingModel_CellsX(m, building_at(game, p, -target).type()) / 2);
        u.set<float>(0x14c, static_cast<float>(static_cast<double>(half) + u.get<float>(0x148)));
    } else {
        GroundUnit& t = unit_at(game, p, target);
        if (t.get<int32_t>(0x194) != t.get<int32_t>(0x198) && t.get<int32_t>(0x194) == u.get<int32_t>(0x194))
            t.set<int32_t>(0x1e8, 0);
    }
}

// One hit; a destroyed group leaves. True when it was destroyed.
bool hit(Game& game, int planet, int target, int damage, int attacker)
{
    if (!grwar_damage_target(game, planet, target, damage, attacker))
        return false;
    grwar_remove_unit_group(game, planet, target);
    grwar_forget_group_as_target(game, planet, target);
    return true;
}

// The automatic battle's weapon table (16 bytes a weapon: min, max, every step, -).
namespace sim {
constexpr uint32_t kRocket = 0x6acbe8, kRocket2 = 0x6acbf8, kMine = 0x6acc08, kParalyser = 0x6acc18,
                   kMachineGun = 0x6acc28, kLight = 0x6acc38, kHeavy = 0x6acc48, kMega = 0x6acc58,
                   kLaser = 0x6acc68, kManipulator = 0x6acc78, kDetonator = 0x6acc88, kDevastator = 0x6acc98,
                   kBigStrike = 0x6acca8, kFighters = 0x6accb8;
}

// A pod strike of empire e (Air strike pod 0x20, Laser strike pod 8): when one of
// its groups has the pod and charges left (+0x288, never used up here), every
// `every` steps the first enemy group, the next and the one after it take
// rand(min, max) x (1 + 0.2 x the target's unit flag bit 0). The attacker passed
// is group 0 (a bug: its owner decides the player's story bonus).
bool pod_strikes(Game& game, int planet, int e, uint8_t pod, uint32_t weapon)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    bool armed = false;
    for (int k = 0; k < m.at<int32_t>(b + 0x180) && !armed; k++) {
        if (!used_at(game, planet, k))
            continue;
        const GroundUnit& u = unit_at(game, planet, k);
        armed = !(u.get<uint32_t>(0x188) & 2) && (u.raw[0x1d0] & pod) && u.get<int32_t>(0x194) == e &&
                u.get<int32_t>(0x288) > 0;
    }
    if (!armed || m.at<int32_t>(0x830460) % m.at<int32_t>(weapon + 8) != 0)
        return false;
    bool killed = false;
    const auto strike = [&](int t) {
        if (t == 10000)
            return;
        const int r = game.rng.draw(2, m.at<int32_t>(weapon), m.at<int32_t>(weapon + 4));
        const double bit = static_cast<double>(unit_at(game, planet, t).get<uint32_t>(0x188) & 1);
        killed |= hit(game, planet, t, ftol_x87((bit * 0.2 + 1.0) * static_cast<double>(r)), 0);
    };
    strike(find_enemy_unit(game, planet, e));
    strike(next_enemy(game, planet, find_enemy_unit(game, planet, e), e));
    strike(next_enemy(game, planet, next_enemy(game, planet, find_enemy_unit(game, planet, e), e), e));
    return killed;
}

// One step of group i (see simulate_ground_battle). Returns false when the group
// died of the step's 10 damage (the step's other groups then wait).
bool group_step(Game& game, int planet, int i, bool& changed)
{
    auto& m = game.mem;
    const int step = m.at<int32_t>(0x830460); // g_GrWarSim_Step
    const auto every = [&](uint32_t weapon) { return step % m.at<int32_t>(weapon + 8) == 0; };
    if (used_at(game, planet, i)) {
        const uint32_t f = unit_at(game, planet, i).get<uint32_t>(0x188);
        if (!((f & 2) && (f & 0x4000000))) {
            changed = true;
            if (hit(game, planet, i, 10, 10000))
                return false;
        }
    }
    if (!used_at(game, planet, i))
        return true;
    {
        GroundUnit& a = unit_at(game, planet, i);
        const uint32_t f = a.get<uint32_t>(0x188);
        if ((f & 2) && (f & 0x4000000))
            return true;
        if (f & 0x4000000) {
            const uint8_t on = building_at(game, planet, a.get<int32_t>(0x238)).raw[0x19];
            if (!(on & 1) || (on & 0x20))
                return true;
        }
        if (f & 0x10000) { // paralysed
            a.set<int32_t>(0x1e8, a.get<int32_t>(0x1e8) - 1);
            if (a.get<int32_t>(0x1e8) == 0)
                a.set<uint32_t>(0x188, a.get<uint32_t>(0x188) & ~0x10000u);
            return true;
        }
        if (f & 0x1000000) { // taken over
            a.set<int32_t>(0x1ec, a.get<int32_t>(0x1ec) - 1);
            if (a.get<int32_t>(0x1ec) == 0) {
                a.set<uint32_t>(0x188, a.get<uint32_t>(0x188) & ~0x1000000u);
                grwar_forget_group_as_target(game, planet, i);
                a.set<int32_t>(0x194, a.get<int32_t>(0x198));
            }
        }
    }
    {
        GroundUnit& a = unit_at(game, planet, i);
        const uint32_t f = a.get<uint32_t>(0x188);
        const int target = a.get<int32_t>(0x23c);
        if (!(f & 0x100) || target == 10000 || (unit_at(game, planet, target).get<uint32_t>(0x188) & 0x10000))
            set_tank_target(game, planet, i, find_enemy_unit(game, planet, a.get<int32_t>(0x194)));
    }
    GroundUnit& a = unit_at(game, planet, i);
    if (!(a.get<uint32_t>(0x188) & 0x1000000)) { // repair, up to half the hit points
        const int half = a.get<int32_t>(0x158) / 2;
        for (int j = 0; j < a.get<int32_t>(0x190); j++) {
            int32_t& hp = a.list154.at(static_cast<std::size_t>(j));
            if (hp < half) {
                hp += a.get<int32_t>(0x1cc);
                if (hp > half)
                    hp = half;
            }
        }
    }
    if (!(a.get<uint32_t>(0x188) & 0x100) || a.get<int32_t>(0x23c) == 10000 || (a.get<uint32_t>(0x188) & 0x8000))
        return true;
    const int t = a.get<int32_t>(0x23c);
    const uint32_t w = a.get<uint32_t>(0x1d0);
    // rand(min, max) x 1.2 (unit flag bit 0) x the group's members x its most copies of one weapon
    const auto fire = [&](uint32_t weapon, bool per_member, bool per_copy) {
        const int r = game.rng.draw(2, m.at<int32_t>(weapon), m.at<int32_t>(weapon + 4));
        const GroundUnit& g = unit_at(game, planet, i);
        double d = (static_cast<double>(g.get<uint32_t>(0x188) & 1) * 0.2 + 1.0) * static_cast<double>(r);
        if (per_member)
            d *= static_cast<double>(g.get<int32_t>(0x190));
        if (per_copy)
            d *= static_cast<double>(g.get<int32_t>(0x11c));
        changed |= hit(game, planet, t, ftol_x87(d), 0);
    };
    if ((w & 0x100) && every(sim::kMachineGun))
        fire(sim::kMachineGun, true, true);
    if ((w & 0x200) && every(sim::kLight))
        fire(sim::kLight, true, true);
    if ((w & 2) && every(sim::kLaser))
        fire(sim::kLaser, true, true);
    if ((w & 0x800) && every(sim::kMega))
        fire(sim::kMega, true, true);
    if ((w & 0x400) && every(sim::kHeavy))
        fire(sim::kHeavy, true, true);
    if ((w & 0x10) && every(sim::kMine))
        fire(sim::kMine, false, false);
    // Paralyser and Tank manipulator: 1,000 per member, then (if the target lived) a
    // chance of members x 40 / the target's members percent.
    const auto special = [&](uint32_t weapon) {
        if (!every(weapon))
            return false;
        if (hit(game, planet, t, unit_at(game, planet, i).get<int32_t>(0x190) * 1000, 10000))
            return false;
        const int chance = ftol_x87(static_cast<double>(unit_at(game, planet, i).get<int32_t>(0x190)) * 40.0 /
                                    static_cast<double>(unit_at(game, planet, t).get<int32_t>(0x190)));
        return chance >= game.rng.draw(2, 0, 100);
    };
    if ((w & 4) && special(sim::kParalyser)) {
        GroundUnit& g = unit_at(game, planet, t);
        g.set<uint32_t>(0x188, g.get<uint32_t>(0x188) | 0x10000);
        g.set<int32_t>(0x1e8, 2);
    }
    if ((w & 0x1000) && special(sim::kManipulator)) {
        GroundUnit& g = unit_at(game, planet, t);
        g.set<uint32_t>(0x188, g.get<uint32_t>(0x188) | 0x1000000);
        g.set<int32_t>(0x1ec, 2);
        grwar_forget_group_as_target(game, planet, t);
        unit_at(game, planet, t).set<int32_t>(0x194, unit_at(game, planet, i).get<int32_t>(0x194));
    }
    // Rocket turret: a target with a Missile jammer (0x40000) dodges when rand(0, 1) is 1.
    if ((w & 1) && every(sim::kRocket) &&
        !(unit_at(game, planet, t).get<uint32_t>(0x188) & (static_cast<uint32_t>(game.rng.draw(2, 0, 1)) << 18)))
        fire(sim::kRocket, true, false);
    if ((w & 0x2000) && every(sim::kRocket2))
        fire(sim::kRocket2, true, false);
    // Detonator and Devastator: a 0.5 % chance each step to blow up, hitting the
    // target with rand(min, max), the next enemies with half and a third of it. When
    // a later hit destroys its group, the first target is removed instead (a bug).
    const auto blow_up = [&](uint32_t weapon, int extra) {
        hit(game, planet, t, game.rng.draw(2, m.at<int32_t>(weapon), m.at<int32_t>(weapon + 4)), 0);
        for (int x = 1; x <= extra; x++) {
            const int e = unit_at(game, planet, i).get<int32_t>(0x194);
            int k = find_enemy_unit(game, planet, e);
            for (int s = 0; s < x; s++)
                k = next_enemy(game, planet, k, e);
            const int d = game.rng.draw(2, m.at<int32_t>(weapon) / (x + 1), m.at<int32_t>(weapon + 4) / (x + 1));
            if (grwar_damage_target(game, planet, k, d, 0)) {
                grwar_remove_unit_group(game, planet, t);
                grwar_forget_group_as_target(game, planet, t);
            }
        }
        grwar_remove_unit_group(game, planet, i);
        grwar_forget_group_as_target(game, planet, i);
        changed = true;
    };
    if ((w & 0x40) && game.rng.draw(2, 0, 10000) < 50)
        blow_up(sim::kDetonator, 1);
    if (used_at(game, planet, i) && (w & 0x80) && game.rng.draw(2, 0, 10000) < 50)
        blow_up(sim::kDevastator, 2);
    return true;
}

} // namespace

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
    while (grwar_get_winner(game, planet) == -1) {
        for (;;) {
            bool changed = false;
            // (GameYield(1): the sound)
            for (int e = 1; e <= g::EmpireCount(m); e++) {
                if (planet_owner(game, planet) == e)
                    continue;
                changed |= pod_strikes(game, planet, e, 0x20, sim::kFighters);
                changed |= pod_strikes(game, planet, e, 0x08, sim::kBigStrike);
            }
            for (int i = 0; i < m.at<int32_t>(b + 0x180); i++)
                if (!group_step(game, planet, i, changed))
                    break;
            const int step = ++m.at<int32_t>(0x830460);
            if (step % 10 == 0) {
                m.at<uint8_t>(b + 0x8cc) = 0;
                break;
            }
            if (changed)
                break;
        }
    }
    // (the battle report goes to the game log)
    end_colony_ground_battle(game, planet, grwar_get_winner(game, planet), true);
    m.at<uint8_t>(b + 0x88c) = 0;
}

namespace {

// GrWar_TrimObjectLists (0x438980), thiscall on a planet's battle struct: each
// list shrinks to its last used entry + 1 with CRT_realloc. Shrinking to 0 bytes
// frees a block (the pointer becomes 0) but allocates one when the pointer is 0, so
// an empty list's pointer flips at every trim. The unit list's last used slot is by
// the used flags (+0x188), the others' by their pointers. The +0xdc shots are not
// trimmed. The list at +0 (+4/+8 counts) is only filled by the colony view's battle,
// which the port does not run.
void trim_object_lists(Game& game, int planet)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    if (m.at<int32_t>(b + 4) > 0)
        throw std::logic_error("GrWar_TrimObjectLists: the colony battle's object list at +0 (not ported)");
    auto& g = game.ground_units.at(static_cast<std::size_t>(planet - 1));
    // CRT_realloc(p, n): with n = 0 a block is freed (0), and 0 gets a new block
    const auto realloc_ptr = [&](uint32_t at, int n) { game.heap_pointer(b + at, n > 0 || m.at<uint32_t>(b + at) == 0); };
    const auto trim = [&](std::vector<std::vector<uint8_t>>& list, uint32_t ptr, uint32_t count) {
        int last = -1;
        for (int i = 0; i < m.at<int32_t>(b + count); i++)
            if (!list.at(static_cast<std::size_t>(i)).empty())
                last = i;
        list.resize(static_cast<std::size_t>(last + 1));
        realloc_ptr(ptr, last + 1);
        m.at<int32_t>(b + count) = last + 1;
    };
    trim(g.effects_d8, 0xd8, 0xe8);
    int last = -1;
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++)
        if (g.used.at(static_cast<std::size_t>(i)))
            last = i;
    const int count = last + 1;
    g.units.resize(static_cast<std::size_t>(count));
    g.used.resize(static_cast<std::size_t>(count));
    realloc_ptr(0x330, count);
    realloc_ptr(0x188, count);
    m.at<int32_t>(b + 0x180) = count;
    trim(g.shots_d4, 0xd4, 0xe0);
    realloc_ptr(0x0, 0);
    m.at<int32_t>(b + 4) = 0;
    m.at<int32_t>(b + 8) = 0;
}

} // namespace

// From ProcessDesignMessages (0x47ca69..0x47caf3): after a design is rewritten in
// place, every used ground unit of the empire built from it (not flagged 0x4020000)
// takes the design again (+0x15c) and its weapons and range anew
// (UpdatePlanetObjectProperties).
void grwar_refresh_design_units(Game& game, int empire, int design)
{
    auto& m = game.mem;
    for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) { // g_MaxPlanets_Global
        const uint32_t b = grwar_battle(p);
        for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
            if (!used_at(game, p, i))
                continue;
            GroundUnit& u = unit_at(game, p, i);
            if ((u.get<uint32_t>(0x188) & 0x4020000) || u.get<int32_t>(0x194) != empire || u.get<int32_t>(0x15c) != design)
                continue;
            u.set<int32_t>(0x15c, design);
            update_unit_properties(game, p, i);
        }
    }
}

// ---- the played battle's computer players (GrWarAI_Update and its helpers). They
// run on the colony screen of the battle's planet only (GrWar_Tick). An empire's AI
// record is battle + e * 0x40: +0x33c tactic (0 none, 1..5 attacker formations, 6 the
// owner's posts), +0x340 how it started (1, or 3 when the owner had no tanks),
// +0x344 phase (1 forming up, 2 holding, 3 attacking), +0x348/+0x34c the front point,
// +0x350/+0x354 the second point (tactic 2's third group), +0x358/+0x35c the enemy's
// centre at the start, +0x360 a countdown, +0x364 tactic 4/5's step count,
// +0x368.. per group (1..4) the attacker a post group answers (tactic 6).
// A group's members: +0x248 its AI group (0..4), +0x24c its post (> 0 a group,
// <= 0 minus a building slot), +0x25c the hits it took, +0x260 the last attacker.
namespace {

// Live, not dead, not leaving, not of the 0x18c byte bit 4 (the test every loop of
// GrWarAI makes), and with none of `mask`.
bool ai_alive(const GroundUnit& u, uint32_t mask)
{
    const uint32_t f = u.get<uint32_t>(0x188);
    return !(f & 2) && !(f & mask) && !(u.raw[0x18c] & 4);
}

// UpdateTankPosition (0x419570)(x, y), thiscall on the group: a move order to grid
// cell (x, y) (clamped to 10..190; nothing outside 0..199, nor for turrets, buildings'
// groups (0x20000), groups with 0x28000000 or +0x278 bit 8). A new goal restarts the
// path (+0x1b8 0, +0x1bc -1); the target is dropped; flag 0x400 replaces 0x900.
void update_tank_position(GroundUnit& u, int x, int y)
{
    const uint32_t f = u.get<uint32_t>(0x188);
    if ((f & 0x4020000) || x < 0 || x >= 200 || y < 0 || y >= 200 || (f & 0x28000000) || (u.raw[0x278] & 8))
        return;
    x = std::clamp(x, 10, 190);
    y = std::clamp(y, 10, 190);
    if (x != u.get<int32_t>(0x1b0) || y != u.get<int32_t>(0x1b4)) {
        u.set<int32_t>(0x1b8, 0);
        u.set<int32_t>(0x1bc, -1);
    }
    u.set<int32_t>(0x1b0, x);
    u.set<int32_t>(0x1b4, y);
    u.set<int32_t>(0x23c, 10000);
    u.set<uint32_t>(0x188, (f & 0xfffff6ffu) | 0x400);
}

// GrWar_FindEnemyInRange (0x439fe0)(battle), thiscall on group i: the enemy group with
// the lowest score: the distance (at least the range, +0x148) plus the target's
// member hit points / 500, halved for the current target (always: the flags without
// 0x100 are never 0), / 1000 when the current target's path counter is 499, x 1000
// for a turret of a building that is off, / 3 within range. Groups of buildings
// (0x20000) only when visible (+0x28c) or spotted by the owner (battle +0x8d8 + e).
// The hit points read are the target's member at the index of the searching group's
// last member (its count - 1), over the target's own count when it has fewer: a read
// past the target's list. 10000: none. The port does not have that memory: it takes
// the recording's values (Game::stray_members), else picks with the value as 0 and as
// 0x7fffffff and stops when the two picks differ.
template <class Past> static int find_enemy_in_range_with(Game& game, int p, int i, Past past);
int find_enemy_in_range(Game& game, int p, int i)
{
    if (game.stray_members_known)
        return find_enemy_in_range_with(game, p, i, [&](int k, int count) {
            if (game.stray_members.empty() || game.stray_members.front()[0] != k || game.stray_members.front()[2] != count)
                throw std::logic_error("GrWar_FindEnemyInRange: a read past a member list that the recording does not have");
            const int32_t v = game.stray_members.front()[1];
            game.stray_members.pop_front();
            return v;
        });
    const int a = find_enemy_in_range_with(game, p, i, [](int, int) { return 0; });
    if (a == find_enemy_in_range_with(game, p, i, [](int, int) { return 0x7fffffff; }))
        return a;
    throw std::logic_error("GrWar_FindEnemyInRange: reads past a smaller target's member list (heap memory)");
}

template <class Past> static int find_enemy_in_range_with(Game& game, int p, int i, Past past)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(p);
    GroundUnit& u = unit_at(game, p, i);
    const int owner = u.get<int32_t>(0x194);
    float best = 1.0e10f;
    int result = 10000;
    for (int k = 0; k < m.at<int32_t>(b + 0x180); k++) {
        if (!used_at(game, p, k))
            continue;
        GroundUnit& t = unit_at(game, p, k);
        const uint32_t f = t.get<uint32_t>(0x188);
        if (!ai_alive(t, 0x40000000) || t.get<int32_t>(0x194) == owner)
            continue;
        if ((f & 0x20000) && !t.raw[0x28c] && !m.at<uint8_t>(b + 0x8d8 + static_cast<uint32_t>(owner)))
            continue;
        const int count = u.get<int32_t>(0x190);
        if (count - 1 < 0)
            continue;
        const int hp = (count > static_cast<int>(t.list154.size()) ? past(k, count) : t.list154[static_cast<std::size_t>(count - 1)]) / count;
        const float dx = static_cast<float>(u.get<int32_t>(0x1a0) - t.get<int32_t>(0x1a0));
        const float dy = static_cast<float>(u.get<int32_t>(0x1a4) - t.get<int32_t>(0x1a4));
        float d = static_cast<float>(std::sqrt(static_cast<double>(dx) * dx + static_cast<double>(dy) * dy));
        const float range = u.get<float>(0x148);
        if (d <= range)
            d = range;
        float score = static_cast<float>(hp / 500) + d;
        if (u.get<int32_t>(0x23c) == k) {
            if (u.get<uint32_t>(0x188) & 0xfffffeffu)
                score = score / 2.0f;
            if (u.get<int32_t>(0x1b8) == 499)
                score = score / 1000.0f;
        }
        if (f & 0x4000000) {
            const uint8_t on = building_at(game, t.get<int32_t>(0x280), t.get<int32_t>(0x238)).raw[0x19];
            if (!(on & 1) || (on & 0x20))
                score = score * 1000.0f;
        }
        if (d <= range)
            score = score / 3.0f;
        if (score < best) {
            best = score;
            result = k;
        }
    }
    return result;
}

// The groups of AI group g of empire e that take orders (not turrets: 0x4000000, nor
// buildings' groups, nor those with 0x40000000).
template <class F> void for_ai_group(Game& game, int p, int e, int g, F f)
{
    for (int i = 0; i < game.mem.at<int32_t>(grwar_battle(p) + 0x180); i++) {
        if (!used_at(game, p, i))
            continue;
        GroundUnit& u = unit_at(game, p, i);
        if (ai_alive(u, 0x44020000) && u.get<int32_t>(0x194) == e && u.get<int32_t>(0x248) == g)
            f(i, u);
    }
}

// SetUnitGroupTarget (0x43aa30)(e, g, target): each group's own nearest enemy
// (10000), else `target` when it is a live group of another empire.
void set_unit_group_target(Game& game, int p, int e, int g, int target)
{
    for_ai_group(game, p, e, g, [&](int i, GroundUnit&) {
        if (target == 10000) {
            set_tank_target(game, p, i, find_enemy_in_range(game, p, i));
            return;
        }
        if (target < 0)
            throw std::logic_error("SetUnitGroupTarget: a building as the target (reads before the group table)");
        if (!used_at(game, p, target))
            return;
        const GroundUnit& t = unit_at(game, p, target);
        if (ai_alive(t, 0x40000000) && t.get<int32_t>(0x194) != e)
            set_tank_target(game, p, i, target);
    });
}

// SetUnitGroupPosition (0x43a460)(e, g, x, y, enemy x, enemy y, -): the group's
// members in a line through (x, y) across the direction to the enemy, 2 cells apart,
// alternating sides. A member within 4 cells of its place that has walked 10 steps
// stops there (unless 0x20000000).
void set_unit_group_position(Game& game, int p, int e, int g, float x, float y, float ex, float ey)
{
    const float a = -(ex - x);
    float b = ey - y;
    const int a1 = std::abs(ftol(a));
    if (static_cast<double>(std::abs(ftol(b)) + a1) < 0.1)
        b = 1.0f;
    const int b1 = std::abs(ftol(b));
    const float d = static_cast<float>(b1 < a1 ? a1 : b1);
    const float px = (b + b) / d, py = (a + a) / d;
    int n = 0;
    for_ai_group(game, p, e, g, [&](int, GroundUnit& u) {
        n++;
        const double h = static_cast<float>(n / 2);
        int tx, ty;
        if (n % 2 == 0) {
            tx = ftol(h * px + x);
            ty = ftol(h * py + y);
        } else {
            tx = ftol(x - h * px);
            ty = ftol(y - h * py);
        }
        if (std::abs(u.get<int32_t>(0x1a4) - ty) + std::abs(u.get<int32_t>(0x1a0) - tx) <= 4 &&
            u.get<int32_t>(0x1b8) >= 10) {
            const uint32_t f = u.get<uint32_t>(0x188);
            if (!(f & 0x20000000)) {
                u.set<uint32_t>(0x188, f & 0xfffff27fu);
                u.set<int32_t>(0x1b8, 0);
                u.set<int32_t>(0x1bc, -1);
                u.set<int32_t>(0x23c, 10000);
                u.set<int32_t>(0x1b0, u.get<int32_t>(0x1a0));
                u.set<int32_t>(0x1b4, u.get<int32_t>(0x1a4));
            }
        } else
            update_tank_position(u, tx, ty);
    });
}

// GrWarAI_ReturnGroupToPost (0x43a940)(e, g): each member back to its post: the
// post group's cell, or the post building's centre (+0xc, +0x10). The post group is
// read whether or not its slot is in use.
void return_group_to_post(Game& game, int p, int e, int g)
{
    for_ai_group(game, p, e, g, [&](int, GroundUnit& u) {
        const int post = u.get<int32_t>(0x24c);
        if (post > 0) {
            const GroundUnit& t = unit_at(game, p, post);
            update_tank_position(u, t.get<int32_t>(0x1a0), t.get<int32_t>(0x1a4));
        } else {
            const BuildingRecord& r = building_at(game, p, -post);
            update_tank_position(u, ftol(r.get<float>(0xc)), ftol(r.get<float>(0x10)));
        }
    });
}

// The members of group g of empire e, turrets included (mask 0x40020000).
template <class F> void for_ai_members(Game& game, int p, int e, int g, F f)
{
    for (int i = 0; i < game.mem.at<int32_t>(grwar_battle(p) + 0x180); i++) {
        if (!used_at(game, p, i))
            continue;
        GroundUnit& u = unit_at(game, p, i);
        if (ai_alive(u, 0x40020000) && u.get<int32_t>(0x194) == e && u.get<int32_t>(0x248) == g)
            f(i, u);
    }
}

// GrWarAI_GroupHitCounter (0x43ab60)(e, g, amount): the largest positive hit count
// of the group's members (0: none); each count drops by `amount` (not below 0) and
// the last attacker is forgotten.
int group_hit_counter(Game& game, int p, int e, int g, int amount)
{
    int most = 0;
    for_ai_members(game, p, e, g, [&](int, GroundUnit& u) {
        const int c = u.get<int32_t>(0x25c);
        if (c > 0 && most <= c)
            most = c;
        u.set<int32_t>(0x25c, std::max(c - amount, 0));
        u.set<int32_t>(0x260, 10000);
    });
    return most;
}

// GrWarAI_TakeGroupAttacker (0x43ac40)(e, g, amount): like the hit counter, but
// returns the last attacker of the last member whose count was exactly 10000 and
// whose attacker is a live group of another empire (10000: none).
int take_group_attacker(Game& game, int p, int e, int g, int amount)
{
    int result = 10000;
    for_ai_members(game, p, e, g, [&](int, GroundUnit& u) {
        const int a = u.get<int32_t>(0x260);
        if (u.get<int32_t>(0x25c) == 10000 && a != 10000) {
            if (a < 0)
                throw std::logic_error("GrWarAI_TakeGroupAttacker: a building as the attacker (reads before the group table)");
            if (used_at(game, p, a)) {
                const GroundUnit& t = unit_at(game, p, a);
                if (ai_alive(t, 0x40000000) && t.get<int32_t>(0x194) != e)
                    result = a;
            }
        }
        u.set<int32_t>(0x25c, std::max(u.get<int32_t>(0x25c) - amount, 0));
        u.set<int32_t>(0x260, 10000);
    });
    return result;
}

// GrWar_AIGroupIsNearTarget (0x43ae80)(e, g, target, extra, turrets only): whether a
// member (a turret, with `turrets`) is within the target's range (+0x148, truncated)
// + extra of it. The target's slot is not checked.
bool ai_group_near_target(Game& game, int p, int e, int g, int target, int extra, bool turrets)
{
    if (target == 10000)
        return false;
    const GroundUnit& t = unit_at(game, p, target);
    const int tx = t.get<int32_t>(0x1a0), ty = t.get<int32_t>(0x1a4);
    const float reach = static_cast<float>(ftol(t.get<float>(0x148)) + extra);
    bool near = false;
    for_ai_members(game, p, e, g, [&](int, GroundUnit& u) {
        if (near || (turrets && !(u.get<uint32_t>(0x188) & 0x4000000)))
            return;
        const float dx = static_cast<float>(tx - u.get<int32_t>(0x1a0));
        const float dy = static_cast<float>(ty - u.get<int32_t>(0x1a4));
        if (static_cast<float>(std::sqrt(static_cast<double>(dx) * dx + static_cast<double>(dy) * dy)) <= reach)
            near = true;
    });
    return near;
}

// AI_AssignUnitsToGroups (0x43b0a0), thiscall on the battle: the posts are the
// first four finished (+8 word 0) defence buildings (types 0x20..0x23), the best one
// the first of the highest type. Every computer player's ungrouped tank goes to an
// AI group by its tactic and its class (from its design flags +0x1d0); the owner's
// (tactic 6) go to the post with the fewest, or with 1 chance in 2 all to the best
// post. Then the owner's turrets go to the group of their building's post (0 when
// their building is not a post, whose post is then read from an unset stack word,
// seen as 0).
void assign_units_to_groups(Game& game, int p)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(p);
    const int n = m.at<int32_t>(b + 0x180);
    // posts[0] ([esp+0x2c]) is never written: it holds what deeper calls left 0x3f0
    // bytes below GrWarAI_Update's return address. Taken as 0, what the freegame
    // recording shows at tick 112,103 (turrets of a non-post building: +0x24c 0).
    int posts[5] = {0, 0, 0, 0, 0};
    int count = 0, best_slot = 0, best = 0;
    const int slots = m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(p) * 4); // g_Planet_BuildingSlotsUsed
    for (int s = 1; s <= slots; s++) {
        const BuildingRecord& r = building_at(game, p, s);
        const int type = r.type();
        if (type <= 0 || r.get<int16_t>(8) != 0 || type < 0x20 || type > 0x23 || count >= 4)
            continue;
        posts[++count] = s;
        if (best_slot == 0 || type > building_at(game, p, best_slot).type()) {
            best_slot = s;
            best = count;
        }
    }
    const bool all_to_best = game.rng.draw(13, 0, 1) != 0 && best > 0;
    const uint32_t owner_tactic = b + static_cast<uint32_t>(planet_owner(game, p)) * 0x40 + 0x33c;
    if (count == 0 && m.at<int32_t>(owner_tactic) == 6)
        m.at<int32_t>(owner_tactic) = 1;
    int groups[19][5] = {};
    int classes[19][8] = {};
    auto post_of = [&](int k) {
        if (k > count)
            throw std::logic_error("AI_AssignUnitsToGroups: a post read past the found ones (stale stack)");
        return posts[k];
    };
    for (int i = 0; i < n; i++) {
        if (!used_at(game, p, i))
            continue;
        GroundUnit& u = unit_at(game, p, i);
        if (!ai_alive(u, 0x44028000) || u.get<int32_t>(0x248) != 0)
            continue;
        const int e = u.get<int32_t>(0x194);
        if (m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(e)) == 1) // g_EmpireControllerType_Array: a player
            continue;
        if (e < 1 || e > 18)
            throw std::logic_error("AI_AssignUnitsToGroups: a group of empire " + std::to_string(e));
        const uint32_t c = u.get<uint32_t>(0x1d0);
        const int cls = (c & 0x10) ? 6 : (c & 0x2001) ? 1 : (c & 0xf02) ? 2 : (c & 4) ? 3 : (c & 0x1000) ? 4
                                                                                   : (c & 0xc0) ? 5 : 7;
        classes[e][cls]++;
        const int total = ++classes[e][0];
        const int tactic = m.at<int32_t>(b + static_cast<uint32_t>(e) * 0x40 + 0x33c);
        int g = 0;
        const int* gr = groups[e];
        if (tactic == 1 || tactic == 3)
            g = cls == 1 ? 1 : cls == 2 ? 2 : 0;
        else if (tactic == 2)
            g = total == 1 ? 3 : (gr[2] <= gr[1]) + 1;
        else if (tactic == 4 || tactic == 5) {
            g = gr[2] < gr[1] ? 2 : 1;
            if (gr[3] < gr[g])
                g = 3;
            if (gr[4] < gr[g])
                g = 4;
        } else if (tactic == 6) {
            g = 1;
            for (int k = 2; k <= count; k++)
                if (gr[k] < gr[g])
                    g = k;
            if (all_to_best)
                g = best;
            u.set<int32_t>(0x24c, -post_of(g));
        }
        u.set<int32_t>(0x248, g);
        groups[e][g]++;
    }
    for (int i = 0; i < n; i++) {
        if (!used_at(game, p, i))
            continue;
        GroundUnit& u = unit_at(game, p, i);
        if (!ai_alive(u, 0x40000000) || !(u.get<uint32_t>(0x188) & 0x4000000) || u.get<int32_t>(0x248) != 0)
            continue;
        const int e = u.get<int32_t>(0x194);
        if (m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(e)) == 1 ||
            m.at<int32_t>(b + static_cast<uint32_t>(e) * 0x40 + 0x33c) != 6)
            continue;
        int g = 0;
        for (int k = 1; k <= 4; k++)
            if (k <= count ? u.get<int32_t>(0x238) == posts[k] : false)
                g = k;
        // (the stack words past the posts found are stale: taken not to match)
        u.set<int32_t>(0x248, g);
        u.set<int32_t>(0x24c, -post_of(g));
        groups[e][g]++;
    }
}

// FireSpecialWeapon (0x430d30): in grwar_engine.inc.
void fire_special_weapon(Game& game, int p, int x, int y, int kind, int e);

// The angles of GrWarAI_Update's formations (the doubles as the code has them).
double ai_angle(uint64_t bits)
{
    double v;
    std::memcpy(&v, &bits, sizeof v);
    return v;
}
const double kAiRight = ai_angle(0x3ff921cac083126full), kAiLeft = ai_angle(0xbff921cac083126full),
             kAiBack = ai_angle(0x400921cac083126full), kAiWingR = ai_angle(0x3ff656ed1ce64946ull),
             kAiWingL = ai_angle(0xbff656ed1ce64946ull);

// One formation place of GrWarAI_Update (inlined 23 times): `dist` cells from
// (px, py) towards the enemy's centre (ex, ey), turned by `angle`; group g goes there.
void ai_place(Game& game, int p, int e, int g, float px, float py, double angle, float dist, float ex, float ey)
{
    float dx = ex - px, dy = ey - py;
    float d = static_cast<float>(std::sqrt(static_cast<double>(dy) * dy + static_cast<double>(dx) * dx));
    const float c = static_cast<float>(std::cos(angle)), s = static_cast<float>(std::sin(angle));
    if (d < 0.05) {
        dy = 0.0f;
        dx = 1.0f;
        d = 1.0f;
    }
    const float k = dist / d;
    const float vx = k * dx, vy = k * dy;
    const int y = ftol(static_cast<double>(c) * vy + static_cast<double>(s) * vx + py);
    const int x = ftol(static_cast<double>(c) * vx + px - static_cast<double>(s) * vy);
    set_unit_group_position(game, p, e, g, static_cast<float>(x), static_cast<float>(y), ex, ey);
}

// A formation angle of `deg` degrees (an int), as the code converts it.
double ai_degrees(int deg)
{
    return static_cast<double>(static_cast<float>(deg)) * 3.1415 / 180.0;
}

// Moves a point `step` cells towards (ex, ey): along the longer axis by `step`, the
// other in proportion (the axes' lengths truncated).
void ai_step_point(Game& game, uint32_t px, uint32_t py, int step, float ex, float ey)
{
    auto& m = game.mem;
    const float s = static_cast<float>(step);
    const float dy = ey - m.at<float>(py);
    float dx = ex - m.at<float>(px);
    const int ay = std::abs(ftol(dy));
    if (static_cast<double>(std::abs(ftol(dx)) + ay) < 0.1)
        dx = 1.0f;
    const int ax = std::abs(ftol(dx));
    const float d = static_cast<float>(ax < ay ? ay : ax);
    const float mx = s * dx / d, my = dy * s / d;
    m.at<float>(px) = mx + m.at<float>(px);
    m.at<float>(py) = my + m.at<float>(py);
}

// GrWarAI_Update (0x43b5a0), thiscall on the battle of the planet on the colony
// screen: each computer player's ground tactic. See docs (ground battle AI).
void grwar_ai_update(Game& game, int p)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(p);
    const int n = m.at<int32_t>(b + 0x180);
    // per empire 1..18 and AI group 0..4 (0: all): own and enemy counts (all, and
    // without turrets) and centres
    int cnt[19][5] = {}, cnt_nt[19][5] = {}, ecnt[19][5] = {}, ecnt_nt[19][5] = {};
    float sx[19][5] = {}, sy[19][5] = {}, esx[19][5] = {}, esy[19][5] = {};
    for (int i = 0; i < n; i++) {
        if (!used_at(game, p, i))
            continue;
        const GroundUnit& u = unit_at(game, p, i);
        if (!ai_alive(u, 0x40020000))
            continue;
        const int e = u.get<int32_t>(0x194), g = u.get<int32_t>(0x248);
        if (e < 1 || e > 18 || g < 0 || g > 4)
            throw std::logic_error("GrWarAI_Update: a group of empire " + std::to_string(e) + ", AI group " +
                                   std::to_string(g));
        const bool nt = !(u.get<uint32_t>(0x188) & 0x4000000);
        const float x = static_cast<float>(u.get<int32_t>(0x1a0)), y = static_cast<float>(u.get<int32_t>(0x1a4));
        auto add = [&](int gg) {
            cnt[e][gg]++;
            if (nt)
                cnt_nt[e][gg]++;
            sx[e][gg] += x;
            sy[e][gg] += y;
            for (int k = 1; k <= 18; k++) {
                if (k == e)
                    continue;
                ecnt[k][gg]++;
                if (nt)
                    ecnt_nt[k][gg]++;
                esx[k][gg] += x;
                esy[k][gg] += y;
            }
        };
        add(0);
        if (g > 0)
            add(g);
    }
    for (int e = 1; e <= 18; e++)
        for (int g = 0; g < 5; g++) {
            if (cnt[e][g] > 0) {
                const float c = static_cast<float>(cnt[e][g]);
                sx[e][g] = sx[e][g] / c;
                sy[e][g] = sy[e][g] / c;
            }
            if (ecnt[e][g] > 0) {
                const float c = static_cast<float>(ecnt[e][g]);
                esx[e][g] = esx[e][g] / c;
                esy[e][g] = esy[e][g] / c;
            }
        }
    for (int e = 1; e <= 18; e++) {
        const uint32_t r = b + static_cast<uint32_t>(e) * 0x40;
        int32_t& tactic = m.at<int32_t>(r + 0x33c);
        if (m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(e)) == 1 || cnt[e][0] < 1 || ecnt[e][0] < 1) {
            tactic = 0; // a player's, or nobody to fight
            continue;
        }
        const float ex = esx[e][0], ey = esy[e][0];
        int32_t& timer = m.at<int32_t>(r + 0x360);
        bool first = false;
        int phase = m.at<int32_t>(r + 0x344);
        if (tactic == 0) {
            m.at<int32_t>(r + 0x340) = 1;
            const int owner = planet_owner(game, p);
            if (owner == e) {
                tactic = 6;
                if (cnt_nt[e][0] > ecnt_nt[e][0] || game.rng.draw(13, 1, 3) == 1)
                    tactic = game.rng.draw(13, 1, 5);
            } else {
                tactic = game.rng.draw(13, 1, 5);
                if (tactic == 2)
                    tactic = 3;
                if (owner < 1 || owner > 18)
                    throw std::logic_error("GrWarAI_Update: a planet without an owner (reads below the counts)");
                if (cnt_nt[owner][0] < 1) {
                    tactic = 3;
                    m.at<int32_t>(r + 0x340) = 3;
                }
            }
            m.at<int32_t>(r + 0x344) = 1;
            m.at<float>(r + 0x348) = sx[e][0];
            m.at<float>(r + 0x34c) = sy[e][0];
            m.at<float>(r + 0x350) = sx[e][0];
            m.at<float>(r + 0x354) = sy[e][0];
            m.at<float>(r + 0x358) = ex;
            m.at<float>(r + 0x35c) = ey;
            timer = -1;
            m.at<int32_t>(r + 0x364) = 0;
            for (uint32_t k = 0; k < 5; k++)
                m.at<int32_t>(r + 0x368 + k * 4) = 10000;
            for (int i = 0; i < n; i++) {
                if (!used_at(game, p, i))
                    continue;
                GroundUnit& u = unit_at(game, p, i);
                if (ai_alive(u, 0x40000000)) {
                    u.set<int32_t>(0x248, 0);
                    u.set<int32_t>(0x25c, 0);
                    u.set<int32_t>(0x260, 10000);
                }
            }
            assign_units_to_groups(game, p);
            first = true;
        }
        // which of the empire's AI groups have a member that has just set off
        bool moving[5] = {};
        for (int i = 0; i < n; i++) {
            if (!used_at(game, p, i))
                continue;
            const GroundUnit& u = unit_at(game, p, i);
            if (!ai_alive(u, 0x44020000) || !(u.get<uint32_t>(0x188) & 0x500) || u.get<int32_t>(0x194) != e)
                continue;
            const int dx = u.get<int32_t>(0x1b0) - u.get<int32_t>(0x1a0), dy = u.get<int32_t>(0x1b4) - u.get<int32_t>(0x1a4);
            const float d2 = static_cast<float>(static_cast<int32_t>(static_cast<uint32_t>(dy) * static_cast<uint32_t>(dy) +
                                                                     static_cast<uint32_t>(dx) * static_cast<uint32_t>(dx)));
            if (ftol(static_cast<float>(std::sqrt(static_cast<double>(d2)))) >= 1 && u.get<int32_t>(0x1b8) <= 1) {
                moving[0] = true;
                if (u.get<int32_t>(0x248) > 0)
                    moving[u.get<int32_t>(0x248)] = true;
            }
        }
        if (timer > 0) {
            timer -= m.at<int32_t>(0x96e434); // g_BattleSpeedMultiplier
            if (timer < 0)
                timer = 0;
        }
        if (!first) {
            const float fx = ex - m.at<float>(r + 0x348), fy = ey - m.at<float>(r + 0x34c);
            const float d2 = static_cast<float>(static_cast<double>(fy) * fy + static_cast<double>(fx) * fx);
            const int start = m.at<int32_t>(r + 0x340);
            int step = 0, step2 = 0;
            auto hits = [&](int g, int amount) { return group_hit_counter(game, p, e, g, amount); };
            if (tactic == 1 || tactic == 3) {
                bool hold = false, attack = false;
                if (phase == 1) {
                    if (!moving[0]) {
                        if (d2 <= 225.0f) {
                            phase = 2;
                            timer = 0x8c;
                            (start == 3 ? attack : hold) = true;
                        } else {
                            step = 3;
                            if (d2 > 625.0f)
                                step = 6;
                            if (d2 > 1225.0f)
                                step = 10;
                        }
                    }
                } else if (phase == 2)
                    hold = true;
                if (hold) {
                    if (d2 > 256.0f)
                        phase = 1;
                    if (start == 1 && timer <= 0)
                        attack = true;
                }
                if (attack)
                    phase = 3;
                if (d2 <= 121.0f)
                    phase = 3;
                if (hits(1, 10000))
                    phase = 3;
                if (hits(2, 10000))
                    phase = 3;
            }
            if (tactic == 2) {
                bool on = false;
                if (phase == 1) {
                    if (!moving[0]) {
                        if (d2 <= 484.0f)
                            phase = 2;
                        else {
                            step = step2 = 3;
                            if (d2 > 900.0f)
                                step = step2 = 6;
                            if (d2 > 1600.0f)
                                step = step2 = 10;
                            timer = 0;
                        }
                    }
                    if (hits(1, 10000) || hits(2, 10000)) {
                        phase = 3;
                        on = true;
                    }
                }
                if (!on)
                    on = phase == 2 || phase == 3;
                if (on) {
                    if (!moving[3]) {
                        const float gx = ex - m.at<float>(r + 0x350), gy = ey - m.at<float>(r + 0x354);
                        const float e2 = static_cast<float>(static_cast<double>(gy) * gy + static_cast<double>(gx) * gx);
                        const int h = hits(3, 100);
                        if (e2 > 144.0f && h == 0)
                            step2 = 1;
                        if (e2 < 81.0f || h == 10000)
                            step2 = -3;
                    }
                    if (phase == 2) {
                        if (d2 <= 81.0f)
                            phase = 3;
                        if (cnt[e][3] == 0)
                            phase = 3;
                        if (hits(1, 10000) || hits(2, 10000))
                            phase = 3;
                    }
                }
            }
            if (tactic == 3) {
                bool hold = false;
                if ((phase == 1 || phase == 2) && ecnt_nt[e][0] * 2 < cnt_nt[e][0])
                    phase = 3;
                else if (phase == 1) {
                    if (!moving[0]) {
                        if (d2 <= 225.0f) {
                            timer = 0x8c;
                            phase = 2;
                            hold = true;
                        } else {
                            step = 5;
                            if (d2 > 625.0f)
                                step = 7;
                            if (d2 > 1225.0f)
                                step = 10;
                        }
                    }
                } else if (phase == 2)
                    hold = true;
                if (hold) {
                    if (d2 > 256.0f)
                        phase = 1;
                    if (start == 1 && timer <= 0)
                        phase = 3;
                }
                if (d2 <= 121.0f)
                    phase = 3;
                if (hits(1, 10000))
                    phase = 3;
                if (hits(2, 10000))
                    phase = 3;
            }
            if (tactic == 4 || tactic == 5) {
                bool count = false;
                if (phase == 1) {
                    if (!moving[0]) {
                        if (d2 <= 225.0f) {
                            phase = 2;
                            m.at<int32_t>(r + 0x364) = 0;
                            count = true;
                        } else {
                            step = 3;
                            if (d2 > 625.0f)
                                step = 6;
                            if (d2 > 1225.0f)
                                step = 10;
                        }
                    }
                } else if (phase == 2 && !moving[0])
                    count = true;
                if (count && ++m.at<int32_t>(r + 0x364) > 10)
                    phase = 3;
                if (d2 <= 64.0f)
                    phase = 3;
                for (int g = 1; g <= 4; g++)
                    if (hits(g, 10000))
                        phase = 3;
            }
            if (tactic == 6)
                for (int g = 1; g <= 4; g++) {
                    const int a = take_group_attacker(game, p, e, g, 10000);
                    int32_t& slot = m.at<int32_t>(r + 0x368 + static_cast<uint32_t>(g) * 4);
                    if (a != 10000 && slot == 10000)
                        slot = a;
                }
            if (step != 0) {
                if (timer == -1)
                    timer = 0;
                else if (timer == 0) {
                    ai_step_point(game, r + 0x348, r + 0x34c, step, ex, ey);
                    timer = -1;
                }
            }
            if (step2 != 0)
                ai_step_point(game, r + 0x350, r + 0x354, step2, ex, ey);
            m.at<int32_t>(r + 0x344) = phase;
        }
        phase = m.at<int32_t>(r + 0x344);
        const float fx = m.at<float>(r + 0x348), fy = m.at<float>(r + 0x34c);
        auto place = [&](int g, double angle, float dist) { ai_place(game, p, e, g, fx, fy, angle, dist, ex, ey); };
        auto attack = [&](int groups) {
            for (int g = 0; g < groups; g++)
                set_unit_group_target(game, p, e, g, 10000);
        };
        const int k = m.at<int32_t>(r + 0x364);
        switch (tactic) {
        case 1:
            if (phase == 1 || phase == 2) {
                place(1, kAiRight, 10.0f);
                place(2, kAiLeft, 10.0f);
            }
            if (phase == 3)
                attack(3);
            break;
        case 2:
            if (phase == 1 || phase == 2) {
                place(1, kAiRight, 10.0f);
                place(2, kAiLeft, 10.0f);
                ai_place(game, p, e, 3, m.at<float>(r + 0x350), m.at<float>(r + 0x354), kAiBack, 0.0f, ex, ey);
            }
            if (phase == 3)
                attack(4);
            break;
        case 3:
            if (phase == 1 || phase == 2) {
                place(1, kAiBack, 3.0f);
                place(2, kAiBack, 0.0f);
            }
            if (phase == 3)
                attack(3);
            break;
        case 4:
        case 5: {
            const double side = tactic == 4 ? kAiRight : kAiBack, other = tactic == 4 ? kAiLeft : kAiBack;
            const float near = tactic == 4 ? 10.0f : 3.0f, near2 = tactic == 4 ? 10.0f : 0.0f;
            if (phase == 1) {
                place(1, side, near);
                place(2, other, near2);
                place(3, kAiWingR, 18.0f);
                place(4, kAiWingL, 18.0f);
            } else if (phase == 2) {
                place(1, side, near);
                place(2, other, near2);
                place(3, ai_degrees((16 - k) * 5), static_cast<float>(k + 18));
                place(4, ai_degrees(k * 5 - 80), static_cast<float>(k + 18));
            } else if (phase == 3)
                attack(5);
            break;
        }
        default:
            break;
        }
        if (tactic == 6) {
            for (int g = 1; g <= 4; g++) {
                bool turret = false; // (0x43add0 inlined: buildings' groups count too)
                for (int i = 0; i < n; i++)
                    if (used_at(game, p, i)) {
                        const GroundUnit& u = unit_at(game, p, i);
                        if (ai_alive(u, 0x40000000) && u.get<int32_t>(0x194) == e && u.get<int32_t>(0x248) == g &&
                            (u.get<uint32_t>(0x188) & 0x4000000))
                            turret = true;
                    }
                if (!turret) {
                    set_unit_group_target(game, p, e, g, 10000);
                    continue;
                }
                int32_t& slot = m.at<int32_t>(r + 0x368 + static_cast<uint32_t>(g) * 4);
                const int a = slot;
                if (a < 1) {
                    set_unit_group_target(game, p, e, g, a);
                    continue;
                }
                if (a == 10000) {
                    return_group_to_post(game, p, e, g);
                    continue;
                }
                bool live = false;
                if (used_at(game, p, a))
                    live = ai_alive(unit_at(game, p, a), 0x40000000);
                if (live && ai_group_near_target(game, p, e, g, a, 2, true))
                    set_unit_group_target(game, p, e, g, a);
                else {
                    return_group_to_post(game, p, e, g);
                    slot = 10000;
                }
            }
            set_unit_group_target(game, p, e, 0, 10000);
        }
        // the laser (charge 200, kind 0) and air (300, kind 1) strikes of an attacker
        // with the special units: the 200 x 200 cell with the most enemies within 8
        // (5) cells, own groups counting thrice against
        int kind = -1;
        const int owner = planet_owner(game, p);
        auto has = [&](uint32_t bit) {
            for (int i = 0; i < n; i++) {
                if (!used_at(game, p, i))
                    continue;
                const GroundUnit& u = unit_at(game, p, i);
                if (!(u.get<uint32_t>(0x188) & 2) && (u.get<uint32_t>(0x1d0) & bit) && u.get<int32_t>(0x194) == e &&
                    u.get<int32_t>(0x288) > 0)
                    return true;
            }
            return false;
        };
        if (m.at<int32_t>(b + 0x7f4 + static_cast<uint32_t>(e) * 8) == 200 && owner != e && has(0x20))
            kind = 0;
        if (m.at<int32_t>(b + 0x7f8 + static_cast<uint32_t>(e) * 8) == 300 && owner != e && has(8))
            kind = 1;
        if (kind < 0)
            continue;
        const float radius = kind == 0 ? 8.0f : 5.0f;
        int best = -1, bx = 0, by = 0;
        for (int x = 0; x < 200; x++)
            for (int y = 0; y < 200; y++) {
                int score = 0;
                for (int i = 0; i < n; i++) {
                    if (!used_at(game, p, i))
                        continue;
                    const GroundUnit& u = unit_at(game, p, i);
                    if (!ai_alive(u, 0x40020000))
                        continue;
                    const int dx = u.get<int32_t>(0x1a0) - x, dy = u.get<int32_t>(0x1a4) - y;
                    const float d = static_cast<float>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
                    if (d > radius)
                        continue;
                    if (u.get<int32_t>(0x194) != e)
                        score = ftol(static_cast<double>(radius - d) + static_cast<float>(score));
                    else
                        score = ftol(static_cast<float>(score) - static_cast<double>(radius - d) * 3.0);
                }
                if (score > best) {
                    best = score;
                    bx = x;
                    by = y;
                }
            }
        if (best > 0)
            fire_special_weapon(game, p, bx, by, kind, e);
    }
}

#include "core/grwar_engine.inc"

} // namespace

void grwar_draw_particles(Game& game, int planet, int n, double scale)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    for (int k = 0; k < n; k++) {
        // the arguments, pushed last first: vy, vx (rand() % 60), then vz (rand() % 30)
        const float vy = f32((d(game.crt.rand() % 60) / 10.0 - 3.0) / scale);
        const float vx = f32((d(game.crt.rand() % 60) / 10.0 - 3.0) / scale);
        const float vz = f32((d(game.crt.rand() % 30) / 10.0 - 4.0) / scale);
        if (m.at<int32_t>(b + 0x334) == 0)
            continue;
        Object& o = new_object(game, planet, ground(game, planet).effects_d8, 0xd8, 0xe8, 0x44);
        set_field(o, 0x8, vz);
        set_field(o, 0xc, vx);
        set_field(o, 0x10, vy);
        set_field<int32_t>(o, 0x38, 7);
        set_field<int32_t>(o, 0x40, kNone);
        game.crt.skip(2); // its 3D object (the callers are on this planet's colony view)
    }
}

// GrWar_UpdateUnitPosition (0x41a360) and GrWar_SetMoveTarget (0x419ee0), for the
// colony screen's UpdateGroundWarObjects and GrWar_UpdateSelectionVisuals
void grwar_update_unit_position(Game& game, GroundUnit& u)
{
    update_unit_position(game, u);
}

void grwar_set_move_target(float* mat, float angle, float* s, bool snap)
{
    set_move_target(mat, angle, s, snap);
}

void grwar_tick(Game& game)
{
    auto& m = game.mem;
    const int ticks = ++m.at<int32_t>(0x830454); // g_GrWar_TickCounter
    for (int p = 1; p <= m.at<int32_t>(0x993f04); p++) { // g_ScenarioNumPlanets
        const uint32_t timer = grwar_battle(p) + 0x334; // g_PlanetSelfDestructTimer_Planet1
        for (int k = 0; k < m.at<int32_t>(0x96e434); k++) { // g_BattleSpeedMultiplier
            if (m.at<int32_t>(timer) > -1)
                m.at<int32_t>(timer)--;
            if (m.at<int32_t>(timer) == 0) {
                destroy_colony_buildings(game, p);
                m.at<int32_t>(timer) = -1;
            }
        }
        if (ticks % 300 == 0)
            trim_object_lists(game, p);
    }
    if (m.at<uint8_t>(0x99c582)) { // g_IsNetworkGame
        if (m.at<int32_t>(0x99ec70) != 0) // g_Net_GroundBattleActive
            throw std::logic_error("GrWar_Tick: a network ground battle (GrWarAI_Update, not ported)");
    } else if (m.at<int32_t>(0x99c008) == 3) { // the colony view
        const int p = m.at<int32_t>(0x982960); // g_CurrentPlanetID
        const uint32_t rec = g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize;
        if (m.at<uint8_t>(rec + 0x64) == 0) { // g_Planet_GroundWarOn: the AI tactics are cleared
            for (uint32_t k = 0; k < 18; k++)
                m.at<int32_t>(0x788cd0 + static_cast<uint32_t>(p) * 0x8ec + k * 0x40) = 0; // g_GrWarAI_Tactic_E1
        } else
            grwar_ai_update(game, p);
        if (p != m.at<int32_t>(0xba42b8)) // g_GrWar_SkipUpdatePlanet
            grwar_update_projectiles(game, p);
    }
    m.at<int32_t>(0xba42b8) = 0; // g_GrWar_SkipUpdatePlanet
}

// GrWar_SetCameraTarget (0x42d7c0)(x, y, empire), thiscall on the battle: the colony
// screen's left click (single player) lands the empire's first unit waiting in orbit
// (0x8000000, +0x278 bit 1) at cell (x, y), only when that cell is free: it is put
// there, then lands when the nearest cell outside the buildings' rings is the same.
void grwar_land_unit(Game& game, int planet, int x, int y, int empire)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
        if (!used_at(game, planet, i))
            continue;
        GroundUnit& u = unit_at(game, planet, i);
        if (!(u.get<uint32_t>(0x188) & 0x8000000) || u.get<int32_t>(0x194) != empire || !(u.raw[0x278] & 1))
            continue;
        int ox = empire, oy = x; // (the outputs are the argument slots: unchanged when none is found)
        colony_find_tank_spot(game, m.at<int32_t>(b + 0x18c), ox, oy, x, y);
        if (ox != x || oy != y)
            return;
        check_group_collision(game, u, x, y);
        const int p = u.get<int32_t>(0x280);
        if (!m.at<uint8_t>(0x76cb78 + static_cast<uint32_t>(p) * 0xc0))
            colony_build_proximity_map(game, p);
        int fx = ox, fy = oy;
        if (!colony_find_cell_off_buildings(game, p, u.get<int32_t>(0x1a0), u.get<int32_t>(0x1a4), fx, fy))
            throw std::logic_error("GrWar_SetCameraTarget: no free cell (the original asserts)");
        if (fx != x || fy != y)
            return;
        u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & ~2u);
        u.set<uint32_t>(0x278, (u.get<uint32_t>(0x278) & 0xffffffdau) | 0x1a);
        u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & 0xf7ffffffu);
        return;
    }
}

// UpdatePlanetViewPosition (0x42d950)(x, y, empire, all), thiscall on the battle: the
// colony screen's right click lands every waiting unit of the empire (all: every unit)
// at the nearest free spot to (x, y) (clamped to 11..189), or anywhere.
// The group's waypoint list (+0x22c count, +0x230 the next, +0x234 the list) is
// dropped (ProcessColonyViewCommands' 0x22 and 0x24, inlined).
void clear_waypoints(GroundUnit& u)
{
    u.set<int32_t>(0x230, 0);
    u.set<int32_t>(0x22c, 0);
    u.waypoints.clear(); // free
    u.set<int32_t>(0x234, 0);
}

// 0x23 (planet, group, x, y): a waypoint appended (CRT_realloc to +0x22c * 8 bytes)
// when the slot is used; no check of the group's flags
void grwar_command_add_waypoint(Game& game, int planet, int slot, int x, int y)
{
    if (!used_at(game, planet, slot))
        return;
    GroundUnit& u = unit_at(game, planet, slot);
    const int n = u.get<int32_t>(0x22c) + 1;
    u.set<int32_t>(0x22c, n);
    u.waypoints.resize(static_cast<std::size_t>(n));
    u.waypoints.back() = {x, y};
    u.set<uint32_t>(0x234, 0x48454150u); // heap
}

void grwar_command_move(Game& game, int planet, int slot, int x, int y)
{
    GroundUnit& u = unit_at(game, planet, slot); // read before the used check
    if (u.get<uint32_t>(0x188) & 0x80000000u)
        return;
    if (used_at(game, planet, slot))
        clear_waypoints(u);
    if (used_at(game, planet, slot))
        update_tank_position(u, x, y);
}

void grwar_command_attack(Game& game, int planet, int slot, int target)
{
    if (target >= 0 && !used_at(game, planet, target))
        return;
    if (used_at(game, planet, slot))
        clear_waypoints(unit_at(game, planet, slot));
    if (used_at(game, planet, slot))
        set_tank_target(game, planet, slot, target);
}

void grwar_command_retreat(Game& game, int empire, int planet)
{
    auto& m = game.mem;
    const uint32_t c = 0x76cac0 + static_cast<uint32_t>(planet) * 0xc0; // g_ColonyGround_Records
    colony_free_proximity_map(game, planet);
    if (m.at<uint8_t>(c + 0xa8)) { // g_ColonyViewData: the view's object lists
        m.at<int32_t>(c + 0xb0) = 0;
        m.at<int32_t>(c + 0xac) = 0;
        for (uint32_t k = 0; k < 14; k++) {
            m.at<int32_t>(c + 0x38 + k * 4) = 0;
            m.at<int32_t>(c + 0x70 + k * 4) = 0;
        }
        m.at<uint8_t>(c + 0xa8) = 0;
    }
    // (the race speech when the colony view of the planet is up)
    const int current = m.at<int32_t>(0x982960); // g_CurrentPlanetID
    uint8_t& flag = m.at<uint8_t>(0x7891f2 + static_cast<uint32_t>(current) * 0x8ec + static_cast<uint32_t>(empire));
    flag = flag == 0;
}

void grwar_command_strike(Game& game, int empire, int planet, int x, int y, int kind)
{
    fire_special_weapon(game, planet, x, y, kind, empire);
    game.mem.at<int32_t>(grwar_battle(planet) + 0x7f4 + static_cast<uint32_t>(kind + empire * 2) * 4) = 0;
}

void grwar_command_detonate(Game& game, int planet, int slot, int kind)
{
    // DetonateObject (0x429940), ported from the machine code
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    const int power = kind + 1;
    const GroundUnit& u = unit_at(game, planet, slot); // not checked: a group already gone blows up again
    game.crt.skip(power * 100 * 7);                    // the fireball's effects, on every screen
    // CreateVisualEffect, 24 DrawParticle: the velocities divided by 1.2 for the
    // object's own blast, by 1.5 for each group it destroys
    const auto blast = [&](double scale) {
        if (colony_view_of(game, planet))
            { game.crt.skip(1); grwar_draw_particles(game, planet, 24, scale); }
    };
    blast(1.2);
    game.crt.rand(); // the sound, one of five
    const uint32_t flags = u.get<uint32_t>(0x188);
    const int x = u.get<int32_t>(0x1a0), y = u.get<int32_t>(0x1a4);
    if (!(flags & 0x4000000))
        colony_add_wreck_marker(game, planet); // whichever screen is shown
    grwar_remove_unit_group(game, planet, slot);
    grwar_forget_group_as_target(game, planet, slot);
    if (flags & 0x8000) // a hologram does no damage
        return;
    const int full = power * 80000;
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
        if (!used_at(game, planet, i))
            continue;
        const GroundUnit& t = unit_at(game, planet, i);
        const uint32_t f = t.get<uint32_t>(0x188);
        if ((f & 2) || (f & 0x40000000) || (t.raw[0x18c] & 4))
            continue;
        const int dy = y - t.get<int32_t>(0x1a4), dx = x - t.get<int32_t>(0x1a0);
        const float dist = static_cast<float>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
        if (dist > 6.0f)
            continue;
        const float damage =
            static_cast<float>(full - static_cast<double>(static_cast<float>(full)) * dist / 6.0);
        if (!apply_damage_to_unit(game, planet, i, ftol_x87(damage), 10000))
            continue;
        if (!(unit_at(game, planet, i).get<uint32_t>(0x188) & 0x8000))
            blast(1.5);
        game.crt.rand();
        grwar_remove_unit_group(game, planet, i);
        grwar_forget_group_as_target(game, planet, i);
    }
    const int building_full = power * 10000;
    for (int s = 1; s <= g::Planet_BuildingSlotsUsed(m, planet); s++) {
        const BuildingRecord& r = building_at(game, planet, s);
        if (r.type() == 0)
            continue;
        const int dy = y - ftol_x87(r.get<float>(0x10)), dx = x - ftol_x87(r.get<float>(0xc));
        const int half = g::BuildingModel_CellsX(m, r.type()) / 2;
        const float dist = static_cast<float>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
        if (dist > static_cast<float>(half + 6))
            continue;
        const float damage = static_cast<float>(
            building_full - static_cast<double>(static_cast<float>(building_full)) * dist / (static_cast<double>(half) + 6.0));
        grwar_damage_target(game, planet, -s, ftol_x87(damage), 10000);
        game.crt.rand();
    }
}

void grwar_command_lay_mines(Game& game, int planet, int slot, int on)
{
    unit_at(game, planet, slot).raw[0x250] = static_cast<uint8_t>(on);
}

void grwar_command_stop(Game& game, int planet, int slot)
{
    if (!used_at(game, planet, slot))
        return;
    GroundUnit& u = unit_at(game, planet, slot);
    const uint32_t f = u.get<uint32_t>(0x188);
    if (f & 0x20000000)
        return;
    u.set<uint32_t>(0x188, f & 0xfffff27fu);
    u.set<int32_t>(0x1b8, 0);
    u.set<int32_t>(0x1bc, -1);
    u.set<int32_t>(0x23c, 10000);
    u.set<int32_t>(0x1b0, u.get<int32_t>(0x1a0));
    u.set<int32_t>(0x1b4, u.get<int32_t>(0x1a4));
}

void grwar_land_troops(Game& game, int planet, int x, int y, int empire, bool all)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    x = std::clamp(x, 11, 189);
    y = std::clamp(y, 11, 189);
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
        if (!used_at(game, planet, i))
            continue;
        GroundUnit& u = unit_at(game, planet, i);
        const uint32_t f = u.get<uint32_t>(0x188);
        if (u.get<int32_t>(0x194) != empire || (f & 0x4020000) || !(u.raw[0x278] & 1) || (!all && !(f & 0x8000000)))
            continue;
        int lx = 0, ly = 0;
        if (!colony_find_tank_spot(game, m.at<int32_t>(b + 0x18c), lx, ly, x, y) &&
            !colony_find_tank_spot(game, m.at<int32_t>(b + 0x18c), lx, ly, -1, -1))
            throw std::logic_error("UpdatePlanetViewPosition: no free spot (the original uses stack garbage)");
        check_group_collision(game, u, lx, ly);
        u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & ~2u);
        u.set<uint32_t>(0x278, (u.get<uint32_t>(0x278) & 0xffffffdau) | 0x1a);
        u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & 0xf7ffffffu);
    }
}

void grwar_start_battle(Game& game, int planet)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    m.at<uint8_t>(0xbca328) = 0; // g_Tutorial_WaitBattle
    grwar_reset_mines_and_pods(game, planet);
    for (uint32_t k = 0; k < 18; k++) { // g_GrWar_LaserStrikeCharge_E1.. (and the word before each)
        m.at<int32_t>(b + 0x7fc + k * 8) = 0x8c;
        m.at<int32_t>(b + 0x800 + k * 8) = 0xf0;
    }
    // (a search for the first group not the owner's, whose result is not used)
    m.at<uint8_t>(b + 0x190) = 0; // g_GrWar_BattleDecided
    const int winner = grwar_get_winner(game, planet);
    const int player = m.at<int32_t>(0x6d2c68); // g_Player_EmpireID
    if (winner == -1 || winner == -10 || m.at<uint8_t>(b + 0x190)) {
        for (uint32_t k = 0; k < 4; k++)
            m.at<int32_t>(b + 0x88d + k * 4) = 0; // g_GrWar_EmpireAway (never read)
        m.at<int16_t>(b + 0x89d) = 0;
        m.at<int32_t>(0x830450) = 900; // g_GrWar_BannerTimer
        bool mine = planet_owner(game, planet) == player;
        for (int i = 0; i < m.at<int32_t>(b + 0x180); i++)
            if (used_at(game, planet, i) && unit_at(game, planet, i).get<int32_t>(0x194) == player)
                mine = true;
        if (m.at<int32_t>(0x99ec70) != 0 || mine) { // g_Net_GroundBattleActive
            m.at<uint8_t>(0x827f10) = m.at<uint8_t>(0x990cf9);    // g_GamePausedState = g_Game_Paused
            m.at<int32_t>(0x76a46c) = m.at<int32_t>(0x99c008);    // g_PreviousViewMode
            m.at<int32_t>(0x803088) = m.at<int32_t>(0x982960);    // g_DefaultStarmapTargetPlanetID
            m.at<int32_t>(0x98fd50) = 3;                          // g_RequestedViewMode: the colony screen
            m.at<int32_t>(0x96df64) = planet;                     // g_Starmap_TargetPlanetID
            if (!m.at<uint8_t>(0x99c582)) {                       // g_IsNetworkGame
                set_game_speed(game, 1, false);
                set_game_paused(game, true, false);
            }
            if (m.at<int32_t>(0x99c008) == 3 && m.at<uint8_t>(0x750800) && planet == m.at<int32_t>(0x982960) &&
                !m.at<uint8_t>(0x990a61) && !m.at<uint8_t>(0x96e40c)) {
                m.at<int32_t>(0x824a60) = 1; // g_Colony_PlacementModelRemove
                m.at<uint8_t>(0x750800) = 0; // g_Colony_Placing
            }
        }
    } else {
        m.at<int32_t>(0x76a46c) = 0; // g_PreviousViewMode
        end_colony_ground_battle(game, planet, winner, false);
        m.at<uint8_t>(b + 0x190) = 1;
    }
    for (uint32_t k = 0; k < 4; k++)
        m.at<int32_t>(b + 0x89f + k * 4) = 0; // g_GrWar_RetreatE1..
    m.at<int16_t>(b + 0x8af) = 0;
}

bool colony_screen_of(Game& game, int planet)
{
    auto& m = game.mem;
    const int view = game.screen_view >= 0 ? game.screen_view : m.at<int32_t>(0x99c008); // g_CurrentViewMode
    return view == 3 && m.at<int32_t>(0x982960) == planet; // g_CurrentPlanetID
}

// DestroyColonyBuildings (0x409120)(planet): the self-destruct's end. Every building
// slot 1..g_Planet_BuildingSlotsUsed (read again each round): a building goes
// (RemoveBuildingFromPlanet), on this planet's colony view first with a blast
// (CreateVisualEffect, one rand() for its size, and 16 DrawParticle, which make
// particles while the battle's +0x334 is not 0, as it is from the moment the
// self-destruct building 0x2b is gone); every slot, empty too, is forgotten as a target
// (ForgetGroupAsTarget(-slot)). Then every used group takes 10000000 damage from
// "10000" (no loss counted); a destroyed one leaves a wreck marker unless it is a
// turret (g_Colony_EffectObjectList, on any screen) and is removed and forgotten.
void destroy_colony_buildings(Game& game, int planet)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    for (int slot = 1, target = -1; slot <= g::Planet_BuildingSlotsUsed(m, planet); slot++, target--) {
        if (game.buildings.at(static_cast<std::size_t>(planet)).at(static_cast<std::size_t>(slot)).raw[0] != 0) {
            if (colony_view_of(game, planet))
                { game.crt.skip(1); grwar_draw_particles(game, planet, 16, 1.5); }
            remove_building_from_planet(game, planet, slot);
        }
        grwar_forget_group_as_target(game, planet, target);
    }
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
        if (!used_at(game, planet, i))
            continue;
        if (!apply_damage_to_unit(game, planet, i, 10000000, 10000))
            continue;
        if (!(unit_at(game, planet, i).get<uint32_t>(0x188) & 0x4000000)) {
            // the marker list is freed when the screen enters or leaves a colony: made
            // off the colony screens, it lasts until one is entered (planet -1)
            const int on = m.at<int32_t>(0x99c008) == 3 ? m.at<int32_t>(0x982960) : -1;
            colony_add_wreck_marker(game, on);
        }
        grwar_remove_unit_group(game, planet, i);
        grwar_forget_group_as_target(game, planet, i);
    }
    if (planet == m.at<int32_t>(0x982960)) // g_CurrentPlanetID
        m.at<int32_t>(0x992ccc) = 0;      // g_SelectedUnit_Index
}

void colony_add_wreck_marker(Game& game, int planet)
{
    game.colony_wrecks.insert(game.colony_wrecks.begin(), 0);
    game.colony_wrecks_planet = planet;
    game.heap_pointer(0x821e04, true);
}

// GrWar_UpdateGroupArrival (0x431960)(battle, x, y, z, slot), thiscall on the
// group's pod (+0x264 x, +0x268 y, +0x26c z, +0x278 flags)
static void grwar_update_group_arrival(Game& game, int planet, int slot, PodDraws& draws)
{
    auto& m = game.mem;
    GroundUnit& u = unit_at(game, planet, slot);
    // the fall's step: sqrt(-z) (CRT sqrt of the double), at least 2 (a NaN too)
    const auto speed = [](float z) {
        const float s = static_cast<float>(std::sqrt(-static_cast<double>(z)));
        return s >= 2.0f ? s : 2.0f;
    };
    const auto flags = [&] { return u.get<uint32_t>(0x188); };
    const auto set_flags = [&](uint32_t v) { u.set<uint32_t>(0x188, v); };
    uint32_t f = u.get<uint32_t>(0x278);
    if (f & 1)
        return;
    if (!m.at<uint8_t>(0x99c582) && (f & 2)) { // g_IsNetworkGame: the pods fall only in single player
        const float s = speed(u.get<float>(0x26c));
        const float z = static_cast<float>(s + u.get<float>(0x26c));
        u.set<float>(0x26c, z);
        const float t = static_cast<float>(s / 3.0f);
        u.set<float>(0x264, static_cast<float>(t + u.get<float>(0x264)));
        u.set<float>(0x268, static_cast<float>(t + u.get<float>(0x268)));
        if (!(z > 0.0f)) {
            if (f & 8)
                set_flags(flags() | 0x40);
        } else {
            u.set<float>(0x26c, 0.0f);
            u.set<float>(0x264, 0.0f);
            u.set<float>(0x268, 0.0f);
            if (f & 0x10) { // a troop drop: the group is down
                f = (f & 0xfffffff4u) | 4;
                u.set<uint32_t>(0x278, f);
                set_flags(flags() & 0xf7ffffffu);
            } else if (f & 0x20) { // picked up: back to its owner, in orbit
                f = (f & 0xfffffffcu) | 0xc;
                u.set<uint32_t>(0x278, f);
                grwar_forget_group_as_target(game, planet, slot);
                GroundUnit& g = unit_at(game, planet, slot);
                g.set<uint32_t>(0x188, (g.get<uint32_t>(0x188) & 0xfefeffffu) | 0x8000000u);
                g.set<int32_t>(0x194, g.get<int32_t>(0x198));
            } else if (f & 0x40) { // a retreating group picked up: gone from the battle
                f = (f & 0xfffffffcu) | 0xc;
                u.set<uint32_t>(0x278, f);
                set_flags(flags() & 0xfefeffffu);
                u.set<int32_t>(0x194, u.get<int32_t>(0x198));
                set_flags((flags() & 0xfffffff7u) | 0x40000000u);
                grwar_forget_group_as_target(game, planet, slot);
                // GetRandom(2, 0, 19) (stream 2 in a screen frame: the checker steps the
                // stream and hands over the value); under 6 the pod explodes with it
                if (!draws.live && draws.pickups.empty())
                    throw std::logic_error("GrWar_UpdateGroupArrival: a pickup without its recorded draw (stream 2): planet " +
                                               std::to_string(planet) + " group " + std::to_string(slot));
                const int r = draws.live ? game.rng.draw(2, 0, 19) : draws.pickups.front();
                if (!draws.live)
                    draws.pickups.pop_front();
                if (r < 6) {
                    // CreateVisualEffect (one rand() for its size) and 16 DrawParticle
                    { game.crt.skip(1); grwar_draw_particles(game, planet, 16, 1.5); }
                    grwar_remove_unit_group(game, planet, slot);
                    return;
                }
            } else {
                // no landing kind: forgotten and marked (bit 2 stays: it lands again every
                // fifth frame)
                grwar_forget_group_as_target(game, planet, slot);
                GroundUnit& g = unit_at(game, planet, slot);
                f = g.get<uint32_t>(0x278) | 8;
                g.set<uint32_t>(0x278, f);
                g.set<uint32_t>(0x188, g.get<uint32_t>(0x188) & 0xfefeffffu);
                g.set<int32_t>(0x194, g.get<int32_t>(0x198));
            }
        }
    }
    GroundUnit& g = unit_at(game, planet, slot);
    f = g.get<uint32_t>(0x278);
    if (!(f & 4))
        return;
    // the pod rises (its six stream-0 draws and its exhaust effect are the screen's)
    if (f & 8)
        g.set<uint32_t>(0x188, g.get<uint32_t>(0x188) & 0xfffffff7u);
    const float s = speed(g.get<float>(0x26c));
    if (draws.live) // the exhaust's GetRandom(0, ...) draws (CreateVisualEffect draws none)
        for (const auto& [lo, hi] : {std::pair{0, 9}, {6, 8}, {0, 2}, {0, 2}, {0, 4}, {0, 4}})
            game.rng.draw(0, lo, hi);
    g.set<float>(0x26c, static_cast<float>(g.get<float>(0x26c) - s));
    const float t = static_cast<float>(s / 3.0f);
    g.set<float>(0x264, static_cast<float>(t + g.get<float>(0x264)));
    g.set<float>(0x268, static_cast<float>(t + g.get<float>(0x268)));
    if (!(g.get<float>(0x26c) < -1400.0f))
        return;
    // back in orbit: done (a marked group dies), and the next drop's height is rolled
    f |= 1;
    g.set<uint32_t>(0x278, f);
    if (f & 8)
        g.set<uint32_t>(0x188, g.get<uint32_t>(0x188) | 2);
    if (!draws.live && draws.resets.empty())
        throw std::logic_error("GrWar_UpdateGroupArrival: a pod back in orbit without its recorded draw (stream 0): planet " +
                               std::to_string(planet) + " group " + std::to_string(slot));
    const int r = draws.live ? game.rng.draw(0, 0, 499) : draws.resets.front();
    if (!draws.live)
        draws.resets.pop_front();
    m.at<uint8_t>(grwar_battle(planet) + 0x8cc) = 0;
    const float z = static_cast<float>(r - 0x672);
    g.set<float>(0x26c, z);
    const float xy = static_cast<float>(z / 3.0f);
    g.set<float>(0x264, xy);
    g.set<float>(0x268, xy);
}

void grwar_screen_frame(Game& game, PodDraws& draws)
{
    auto& m = game.mem;
    // The winner of the planet on screen is asked for twice a frame: ColonyView_Tick
    // first (the music), Game_DrawFrame's TopBar_UpdateButtons last
    // (IsPlanetOccupiedByPlayer, with no multiplayer message queued). The first call
    // that finds one starts the battle's end countdown (+0x148 = 0x50): when the last
    // retreating pod reaches orbit in a frame, its draw already does, so the step after
    // it sees no winner and the clock stands until the countdown is out.
    const auto ask_winner = [&] {
        if (m.at<int32_t>(0x99c008) == 3) // g_CurrentViewMode
            grwar_get_winner(game, m.at<int32_t>(0x982960));
    };
    ask_winner();
    float& frames = m.at<float>(0x830440); // g_GameTime_Frames
    frames = static_cast<float>(frames + 1.0);
    grwar_update_effects(game, draws);
    if (!m.at<uint8_t>(0x96f28c)) // g_Multiplayer_MessageQueueCount
        ask_winner();
}

namespace {

// UnitGroup_UpdateSmokeAndPulse (0x41cd80), every 5th frame on the colony screen: a
// unit below half its first member's hit points (not a mine, +0x278 bit 8 clear) on
// the planet shown puts two puffs of smoke (CreateVisualEffect: 9 rand() each, the
// puff to the screen's hook); a selected one's ground quad (+0xec size, +0xf0 alpha,
// +0xf4 state) and target marker (+0xf8, +0xfc, +0x100) shrink from where the
// selection started them, then pulse
void unit_smoke_and_pulse(Game& game, GroundUnit& u)
{
    auto& m = game.mem;
    const float frames = m.at<float>(0x830440); // g_GameTime_Frames
    if (!u.list154.empty() && u.list154[0] < u.get<int32_t>(0x158) / 2 && !(u.get<uint32_t>(0x188) & 0x20000) &&
        !(u.raw[0x278] & 8) && m.at<int32_t>(0x99c008) == 3 && m.at<int32_t>(0x982960) == u.get<int32_t>(0x280) &&
        !m.at<uint8_t>(0x96e40c) && !m.at<uint8_t>(0x990a61)) {
        for (int k = 0; k < 2; k++) {
            auto& crt = game.crt;
            GroundSmoke e;
            e.size = static_cast<float>((crt.rand() % 10) / 2 + 5);
            e.blue = crt.rand() % 0x32;
            e.green = 0xa3 - crt.rand() % 0x82;
            e.red = 0xff - crt.rand() % 100;
            e.vz = static_cast<float>(static_cast<float>(crt.rand() % 0x14) / 10.0 - 1.0);
            e.vy = static_cast<float>(static_cast<float>(crt.rand() % 0x14) / 10.0 - 1.0);
            e.vx = static_cast<float>((static_cast<float>(crt.rand() % 10) / 10.0 + 0.5) * -5.0);
            e.z = (static_cast<float>(crt.rand() % 0x14) + u.get<float>(0x1d8)) - 10.0f;
            e.y = (static_cast<float>(crt.rand() % 0x14) + u.get<float>(0x1d4)) - 10.0f;
            e.x = u.get<float>(0x1dc) - 5.0f;
            if (game.ground_war_smoke)
                game.ground_war_smoke(e);
        }
    }
    if (!(u.get<uint32_t>(0x188) & 8))
        return;
    // the sums in the x87's precision, passed to sin as doubles
    const auto phase = [&](int k, bool minus) {
        const long double t = static_cast<long double>(frames) / 30.0L;
        const long double a = static_cast<long double>(static_cast<double>(k));
        return static_cast<double>(minus ? t - a : t + a);
    };
    const float rest_quad = static_cast<float>(static_cast<long double>(std::sin(phase(u.get<int32_t>(0x244), false))) * 3.0L + 40.0L);
    const float rest_mark = static_cast<float>(static_cast<long double>(std::sin(phase(u.get<int32_t>(0x23c), true))) * 3.0L + 50.0L);
    const auto shrink = [&](uint32_t size, uint32_t alpha, uint32_t state, float rest) {
        if (u.get<int32_t>(state) == -1) {
            const float v = static_cast<float>(u.get<float>(size) * 0.8);
            u.set<float>(size, v);
            int a = static_cast<int>((255.0L - (static_cast<long double>(v) - 45.0L)) / 3.0L);
            if (0xff < a)
                a = 0xff;
            if (a < 0)
                a = 0;
            u.set<int32_t>(alpha, a);
            if (v <= rest)
                u.set<int32_t>(state, 0);
        }
    };
    shrink(0xec, 0xf0, 0xf4, rest_quad);
    if (u.get<int32_t>(0xf4) == 0) {
        u.set<float>(0xec, rest_quad);
        u.set<int32_t>(0xf0, static_cast<int>(static_cast<long double>(std::sin(phase(u.get<int32_t>(0x244), false))) * -64.0L + 128.0L));
    }
    shrink(0xf8, 0xfc, 0x100, rest_mark);
    if (u.get<int32_t>(0x100) == 0) {
        u.set<float>(0xf8, rest_mark);
        u.set<int32_t>(0xfc, static_cast<int>(static_cast<long double>(std::sin(phase(u.get<int32_t>(0x23c), true))) * -64.0L + 128.0L));
    }
}

} // namespace

void grwar_update_effects(Game& game, PodDraws& draws)
{
    auto& m = game.mem;
    const int frame = static_cast<int32_t>(m.at<float>(0x830440));
    // the screen shown (the checker keeps it apart from g_CurrentViewMode)
    const int view = game.screen_view >= 0 ? game.screen_view : m.at<int32_t>(0x99c008);
    // GrWar_UpdateEffects for each planet's battle: every 5th frame, on the colony
    // screen each live unit's smoke and pulse, then the arrivals; every other frame on
    // the colony screen the particles
    for (int p = 1; p <= m.at<int32_t>(0x993f04); p++) { // g_ScenarioNumPlanets
        const uint32_t b = grwar_battle(p);
        if (frame % 5 == 0) {
            if (m.at<int32_t>(0x99c008) == 3)
                for (int i = 0; i < m.at<int32_t>(b + 0x180); i++)
                    if (used_at(game, p, i) && !(unit_at(game, p, i).get<uint32_t>(0x188) & 2))
                        unit_smoke_and_pulse(game, unit_at(game, p, i));
            for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
                if (!used_at(game, p, i))
                    continue;
                const GroundUnit& u = unit_at(game, p, i);
                if ((u.get<uint32_t>(0x188) & 2) || (u.raw[0x278] & 1))
                    continue;
                grwar_update_group_arrival(game, p, i, draws);
            }
        }
        // (the battle's +0x1bc visual effects, every 5th frame on the colony screen:
        // drawing only)
        if (frame % 2 != 0 || view != 3)
            continue;
        // the kind 7 particles (DrawParticle), on every planet: the life (+0x2c, never
        // set, so counted down from 0) frees one at 0; else it moves, falls (vz + 0.05),
        // and once falling (vz > 0) ages by 0.01 (+0x3c) and goes past 1. On this
        // planet's screen each also makes a smoke puff (three rand(), CreateVisualEffect
        // not kept) and has a 3D object.
        const bool shown = m.at<int32_t>(0x982960) == m.at<int32_t>(b + 0x18c) && !m.at<uint8_t>(0x96e40c) &&
                           !m.at<uint8_t>(0x990a61); // g_UI_AnimInProgress, g_ViewSwitchPending
        auto& list = ground(game, p).effects_d8;
        for (int i = 0; i < m.at<int32_t>(b + 0xe8); i++) {
            Object& o = list.at(static_cast<std::size_t>(i));
            if (o.empty() || field<int32_t>(o, 0x38) != 7)
                continue;
            const int life = field<int32_t>(o, 0x2c) - 1;
            set_field<int32_t>(o, 0x2c, life);
            if (life == 0) {
                o.clear();
                continue;
            }
            if (shown)
                game.crt.skip(3);
            set_field(o, 0x14, f32(d(field<float>(o, 0x14)) + field<float>(o, 0x8)));
            set_field(o, 0x18, f32(d(field<float>(o, 0xc)) + field<float>(o, 0x18)));
            set_field(o, 0x1c, f32(d(field<float>(o, 0x10)) + field<float>(o, 0x1c)));
            const float vz = f32(d(field<float>(o, 0x8)) + 0.05);
            set_field(o, 0x8, vz);
            if (!(vz > 0.0f))
                continue;
            const float age = f32(d(field<float>(o, 0x3c)) + 0.01);
            set_field(o, 0x3c, age);
            if (age > 1.0f)
                o.clear();
        }
    }
}

void colony_tick_battle_effects(Game& game)
{
    auto& m = game.mem;
    for (int i = 0; i < m.at<int32_t>(0x6d2cf4); i++) { // g_MaxPlanets_Global
        const uint32_t r = 0x822db0 + static_cast<uint32_t>(i) * 0x24; // the planet's path maps
        if (m.at<uint8_t>(r + 0x20) && ++m.at<int32_t>(r + 0x1c) > 599)
            path_map_free(game, i + 1);
    }
    if (m.at<int32_t>(0x802ae4) > 0 || m.at<int32_t>(0x8249dc) > 0)
        throw std::logic_error("Colony_TickBattleEffects: effects and projectiles (not ported)");
    // the screen frees the wreck markers when it enters or leaves a colony (ColonyUI_
    // EnterScreen, CleanupPlanet); the port sees that as the planet on screen changing
    auto& wrecks = game.colony_wrecks;
    if (!wrecks.empty() && (game.colony_wrecks_planet == -1 ? m.at<int32_t>(0x99c008) == 3
                                                            : !colony_screen_of(game, game.colony_wrecks_planet)))
        wrecks.clear();
    if (wrecks.empty() && m.at<uint32_t>(0x821e04) != 0 && !game.colony_wrecks_planet)
        throw std::logic_error("Colony_TickBattleEffects: wreck markers from the snapshot (not ported)");
    // each marker's tick (0x439fb0): with 1 chance in 10 it fades a step; at 255 it goes
    for (int k = 0; k < m.at<int32_t>(0x96e434); k++) // g_BattleSpeedMultiplier
        for (std::size_t i = 0; i < wrecks.size();) {
            if (game.rng.draw(0, 0, 99) < 10)
                wrecks[i]++;
            if (wrecks[i] == 0xff)
                wrecks.erase(wrecks.begin() + static_cast<std::ptrdiff_t>(i));
            else
                i++;
        }
    game.heap_pointer(0x821e04, !wrecks.empty());
    m.at<float>(0x830498) += 1.0f; // g_ColonyBattleTicks_NeverRead
}

void planets_repair_buildings(Game& game)
{
    auto& m = game.mem;
    for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) { // g_MaxPlanets_Global
        const uint32_t rec = g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize;
        if (m.at<uint8_t>(rec + 0x20) == 0) // no owner
            continue;
        bool recalc = m.at<uint8_t>(rec + 0x64) != 0; // g_Planet_GroundWarOn
        if (!recalc) {
            const int rate = m.at<int32_t>(0x992d48 + static_cast<uint32_t>(p) * 4); // g_Planet_RepairRate
            const int used = m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(p) * 4);  // g_Planet_BuildingSlotsUsed
            for (int k = 1; k <= used; k++) {
                const BuildingRecord& r = building_at(game, p, k);
                const int32_t damage = r.get<int32_t>(4);
                if (r.type() == 0 || damage <= 0)
                    continue;
                const int32_t amount = std::min(damage, rate) * m.at<int32_t>(0x98ffc4); // g_Game_SimulationSpeedMultiplier
                adjust_unit_health(game, p, k, -amount, false, 10000);
                recalc = true;
            }
        }
        if (recalc)
            recalculate_empire_economy(game, false, p);
    }
}

} // namespace ig2
