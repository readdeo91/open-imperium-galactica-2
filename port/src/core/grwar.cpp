#include "core/grwar.h"

#include "core/game.h"
#include "core/globals.h"
#include "core/trade.h"

#include <cmath>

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

    // the unit's constructor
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

} // namespace ig2
