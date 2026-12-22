#include <cstdio>
#include "core/bolt.h"
#include "core/spacewar.h"
#include "core/fleets.h"
#include "core/ai_daily.h"
#include "core/battles.h"
#include "core/story.h"
#include "core/session.h"
#include "core/designs.h"
#include "core/espionage.h"

#include "core/game.h"
#include "core/globals.h"
#include "core/x87vec.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace ig2 {

using x87::d;
using x87::f32;
using x87::mat_mul;
using x87::rotation_from_euler;
using x87::rotation_matrix;
using x87::subtract;
using x87::vector_angle;
using x87::vector_normalize;
using x87::view_matrix;

namespace {

// __ftol on the x87 (truncation toward zero)
int32_t ftol(double v)
{
    return static_cast<int32_t>(static_cast<int64_t>(v)); // the low word of the fistp qword
}

constexpr uint32_t kFormationCount = 0xabe5f0; // g_Formation_SlotCount
constexpr uint32_t kFormationSlots = 0xabe5f4; // g_Formation_Slots (0x54 bytes each)
constexpr uint32_t kGridW = 0xbcda68;          // g_ShipCollisionGrid_Width
constexpr uint32_t kGridH = 0xc0da7c;          // g_ShipCollisionGrid_Height
constexpr uint32_t kGridD = 0xc0da80;          // g_ShipCollisionGrid_Depth
constexpr uint32_t kTemplates = 0x6fbe70;      // g_SpaceBattle_ShipTemplates_Array (0x30 a row, 12 rows a race group)
constexpr uint32_t kTemplateScale = 0x6fbe80;  // its +0x10

int half(int v) { return v / 2; } // cdq; sub; sar 1

// Vector3Distance (0x5911e0)(a, b): the differences as floats, the squares summed in
// 53-bit precision, sqrt, back to a float.
float vec3_distance(const float* a, const float* b)
{
    const float d0 = b[0] - a[0], d1 = b[1] - a[1], d2 = b[2] - a[2];
    const double s = static_cast<double>(d2) * d2 + static_cast<double>(d1) * d1 + static_cast<double>(d0) * d0;
    return f32(std::sqrt(s));
}


// a formation slot's or a cell's position: (cell - grid / 2) * cell size, each step a float
float cell_to_pos(Game& game, int cell, uint32_t grid, float size)
{
    const float c = static_cast<float>(cell - half(game.mem.at<int32_t>(grid)));
    return f32(static_cast<double>(c) * size);
}

// SpaceBattle_TakeFormationSlot (0x572d20)(formation, class, side): the free slot
// (class field >= 0) of the smallest fitting class: for a ship (class < 8) the
// smallest slot class in min(class, 3)..10, for the classes from 8 one of class 11.
// The slot and every free slot nearer to it than 1024 * (its scale + the other's)
// are marked taken (-1). -1 when none fits.
int take_formation_slot(Game& game, int cls, int side)
{
    auto& m = game.mem;
    const uint32_t battle = space_battle_current(game);
    const int n = m.at<int32_t>(kFormationCount);
    const uint32_t slots = m.at<uint32_t>(kFormationSlots);
    int best = n, smallest = 12;
    for (int k = 0; k < n; k++) {
        const int v = m.at<int32_t>(slots + static_cast<uint32_t>(k) * 0x54 + 0xc);
        if (cls < 8) {
            const int c = cls > 3 ? 3 : cls;
            if (v < 11 && v >= c && v < smallest) {
                smallest = v;
                best = k;
            }
        } else if (v == 11 && v < smallest) {
            smallest = v;
            best = k;
        }
    }
    if (best >= n)
        return -1;
    const uint32_t row = static_cast<uint32_t>(side) * 12;
    const uint32_t b = slots + static_cast<uint32_t>(best) * 0x54;
    for (int k = 0; k < m.at<int32_t>(kFormationCount); k++) {
        const uint32_t s = slots + static_cast<uint32_t>(k) * 0x54;
        const int v = m.at<int32_t>(s + 0xc);
        if (v < 0)
            continue;
        const float mine = f32(static_cast<double>(m.at<float>(kTemplateScale + (row + static_cast<uint32_t>(cls)) * 0x30)) * 1024.0);
        const float theirs = f32(static_cast<double>(m.at<float>(kTemplateScale + (row + static_cast<uint32_t>(v)) * 0x30)) * 1024.0);
        const float reach = f32(static_cast<double>(theirs) + mine);
        const float sx = m.at<float>(battle + 0x804), sy = m.at<float>(battle + 0x808), sz = m.at<float>(battle + 0x80c);
        const float p[3] = {cell_to_pos(game, m.at<int32_t>(b + 8), kGridD, sz), cell_to_pos(game, m.at<int32_t>(b), kGridW, sx),
                            cell_to_pos(game, m.at<int32_t>(b + 4), kGridH, sy)};
        const float q[3] = {cell_to_pos(game, m.at<int32_t>(s + 8), kGridD, sz), cell_to_pos(game, m.at<int32_t>(s), kGridW, sx),
                            cell_to_pos(game, m.at<int32_t>(s + 4), kGridH, sy)};
        if (vec3_distance(p, q) < reach)
            m.at<int32_t>(s + 0xc) = -1;
    }
    return best;
}

// a position's cell: ftol((size / 2 + pos) / size + grid / 2)
int32_t pos_to_cell(Game& game, float pos, float size, uint32_t grid)
{
    const float h = f32(static_cast<double>(size) / 2.0);
    const float g = static_cast<float>(half(game.mem.at<int32_t>(grid)));
    return ftol((static_cast<double>(h) + pos) / size + g);
}

} // namespace

uint32_t space_battle_current(Game& game) { return game.mem.at<uint32_t>(0x6f1490); }

int ship_class_index(Game& game, int empire, int design)
{
    auto& m = game.mem;
    const uint8_t* d = game.design(empire, design);
    int hull = field<int32_t>(const_cast<uint8_t*>(d), 0x48);
    if (hull < 0x4d || hull > 0x50) {
        if (hull >= 0x12)
            hull = 0x11;
        if (hull >= 0xc && hull <= 0xe)
            return hull - 8; // three hulls with a class of their own: 4, 5 and 6
        return (hull - 5) / 2;
    }
    // the tech model's file name into the template row of the design's race group
    const uint32_t name = m.at<uint32_t>(0x6e8434 + static_cast<uint32_t>(hull) * 4); // g_Research_TechModelFile
    const int group = field<int16_t>(const_cast<uint8_t*>(d), 0x40);
    const uint32_t to = kTemplates + static_cast<uint32_t>(hull - 0x45 + group * 12) * 0x30;
    uint32_t k = 0;
    do
        m.at<uint8_t>(to + k) = m.at<uint8_t>(name + k);
    while (m.at<uint8_t>(name + k++) != 0);
    return hull - 0x45;
}

void space_battle_add_weapon(Game& game, uint32_t object, int weapon, int count, int unit)
{
    auto& m = game.mem;
    const uint32_t battle = space_battle_current(game);
    (void)battle;
    const int n = m.at<int32_t>(object + 0x218);
    int found = -1;
    for (int k = 0; k < n; k++)
        if (m.at<int32_t>(m.at<uint32_t>(object + 0x21c) + static_cast<uint32_t>(k) * 0x70) == weapon)
            found = k;
    if (found != -1) {
        m.at<int32_t>(m.at<uint32_t>(object + 0x21c) + static_cast<uint32_t>(found) * 0x70 + 8) += count;
        return;
    }
    const uint32_t list = m.realloc(m.at<uint32_t>(object + 0x21c), static_cast<uint32_t>(n + 1) * 0x70);
    m.at<uint32_t>(object + 0x21c) = list;
    const uint32_t s = list + static_cast<uint32_t>(m.at<int32_t>(object + 0x218)) * 0x70;
    m.at<int32_t>(object + 0x218)++;
    const uint32_t w = static_cast<uint32_t>(weapon) * 0x5c;
    m.at<int32_t>(s + 8) = count;
    m.at<int32_t>(s + 4) = m.at<int32_t>(0x7033a0 + w); // g_SpaceWeapon_Kind
    m.at<int32_t>(s) = weapon;
    const int reload = m.at<int32_t>(0x7033a4 + w); // g_SpaceWeapon_Reload
    m.at<int32_t>(s + 0x14) = reload;
    const int first = game.rng.draw(6, reload * 2 / 3, reload - 1);
    m.at<int32_t>(s + 0xc) = first;
    m.at<int32_t>(s + 0x10) = first;
    for (uint32_t k = 0; k < 12; k++)
        m.at<int32_t>(s + 0x18 + k * 4) = m.at<int32_t>(0x7033a8 + w + k * 4); // g_SpaceWeapon_Damage
    m.at<int32_t>(s + 0x50) = m.at<int32_t>(0x7033e0 + w); // g_SpaceWeapon_Steering
    m.at<int32_t>(s + 0x48) = m.at<int32_t>(0x7033d8 + w); // g_SpaceWeapon_Accuracy
    m.at<int32_t>(s + 0x5c) = m.at<int32_t>(0x7033ec + w); // g_SpaceWeapon_Lifetime
    m.at<int32_t>(s + 0x4c) = m.at<int32_t>(0x7033dc + w); // g_SpaceWeapon_Spread
    const int range = m.at<int32_t>(0x7033f0 + w);         // g_SpaceWeapon_Range
    m.at<int32_t>(s + 0x60) = range;
    m.at<int32_t>(s + 0x54) = m.at<int32_t>(0x7033e4 + w); // g_SpaceWeapon_Speed
    m.at<int32_t>(s + 0x58) = m.at<int32_t>(0x7033e8 + w); // g_SpaceWeapon_SpeedChange
    m.at<uint8_t>(s + 0x69) = m.at<uint8_t>(0x7033f9 + w); // g_SpaceWeapon_Unused59
    m.at<int32_t>(s + 0x64) = m.at<int32_t>(0x7033f4 + w); // g_SpaceWeapon_EffectIndex
    m.at<uint8_t>(s + 0x68) = m.at<uint8_t>(0x7033f8 + w); // g_SpaceWeapon_Aimed
    m.at<uint8_t>(s + 0x6a) = m.at<uint8_t>(0x7033fa + w); // g_SpaceWeapon_StaysOnTarget
    m.at<int32_t>(s + 0x6c) = unit;
    if (m.at<int32_t>(0x7033a0 + w) != 2) { // not a fighter bay: the object's shortest and longest range
        const float r = static_cast<float>(range);
        float& lo = m.at<float>(object + 0x168);
        if (r < lo || lo == 0.0f)
            lo = r;
        float& hi = m.at<float>(object + 0x16c);
        if (hi < r)
            hi = r;
    }
}

namespace {

// AddShipToSpaceBattle from 0x573b58: the weapons of the ship's template row and of its
// design, and its shields and equipment flags (+0x1a8). `hull` is the hull points the
// ship brought (the shields are a share of them).
void add_ship_equipment(Game& game, uint32_t o, int group, int cls, int design, int empire, int unit, int hull)
{
    auto& m = game.mem;
    const uint32_t row = 0xabb23c + static_cast<uint32_t>(cls + group * 12) * 0x28; // g_SpaceBattle_ShipWeaponSlots_Array
    for (uint32_t k = 0; k < 5; k++) {
        const int w = m.at<int32_t>(row + k * 8);
        if (w != 0)
            space_battle_add_weapon(game, o, w, w, unit); // (the weapon number is passed as the count too)
    }
    if (design >= 0x8000)
        return;
    uint8_t* d = game.design(empire, design);
    for (int k = 1; k <= field<int32_t>(d, 0x4c); k++) {
        const int item = d[0x50 + k];
        const int n = d[0x5d + k];
        if (item >= 0x11 && item <= 0x20)
            space_battle_add_weapon(game, o, item - 0x11, n, unit);
        if (item >= 0x41 && item <= 0x48)
            space_battle_add_weapon(game, o, item - 0x34, n, unit);
        static const double share[] = {0.15, 0.3, 0.45, 0.6, 0.8, 1.0};
        static const uint32_t shield_flag[] = {1, 2, 4, 8, 0x10, 0x800};
        if (item >= 0x31 && item <= 0x36) {
            const int32_t shield = m.at<int32_t>(o + 0x24);
            const double add = item == 0x36 ? static_cast<double>(hull) : static_cast<double>(hull) * share[item - 0x31];
            m.at<int32_t>(o + 0x24) = ftol(add + static_cast<double>(shield));
            m.at<uint32_t>(o + 0x1a8) |= shield_flag[item - 0x31];
        } else if (item == 0x25)
            m.at<uint32_t>(o + 0x1a8) |= 0x20;
        else if (item == 0x27)
            m.at<uint32_t>(o + 0x1a8) |= 0x40;
        else if (item == 0x28)
            m.at<uint32_t>(o + 0x1a8) |= 0x80;
        else if (item == 0x29)
            m.at<uint32_t>(o + 0x1a8) |= 0x100;
        else if (item == 0x2a)
            m.at<uint32_t>(o + 0x1a8) |= 0x200;
        else if (item == 0x37)
            m.at<uint32_t>(o + 0x1a8) |= 0x400;
    }
}

void zero(Game& game, uint32_t at, uint32_t n) { std::memset(game.mem.ptr(at, n), 0, n); }

} // namespace

int space_battle_add_ship(Game& game, uint32_t battle, int group, int design, int empire, int unit, uint32_t extra_ptr,
                          int object, int extra)
{
    auto& m = game.mem;
    int cls, kind_value = 0, hull_points;
    if (design < 0x8000) {
        uint8_t* d = game.design(empire, design);
        kind_value = field<int32_t>(d, 0x48);
        hull_points = field<int32_t>(d, 0x30) * 15;
        cls = ship_class_index(game, empire, design);
        const uint32_t row = static_cast<uint32_t>(cls + group * 12) * 0x30;
        // the model's extent in grid cells, across (+0x28) and in height (+0x2c): the
        // path finder's blocking boxes (SpaceBattle_FindPath) are made from them
        const double r = static_cast<double>(m.at<float>(kTemplateScale + row)) * 1024.0 / m.at<float>(battle + 0x804);
        m.at<int32_t>(0x6fbe98 + row) = ftol((r + m.at<float>(battle + 0x804)) / 2.0 + 1.0);
        m.at<int32_t>(0x6fbe9c + row) = ftol((r + m.at<float>(battle + 0x80c)) / 2.0);
    } else {
        cls = design - 0x8000;
        hull_points = 10000;
    }
    if (cls < 0)
        cls = 0;
    float px = 0.0f, py = 0.0f, pz = 0.0f;
    int slot = -1;
    const auto obj = [&](int k) { return m.at<uint32_t>(battle + 0xc20) + static_cast<uint32_t>(k) * 600; };
    const auto fleet_of = [&](int u) { return field<int16_t>(game.fleet_unit(u), 0); };
    if (!m.at<uint8_t>(0xad2564) && empire != 0) { // g_SpaceBattle_EditorMode; empire 0: asteroids
        slot = take_formation_slot(game, cls, group);
        if (slot == -1) {
            // no slot left: the ship joins the smallest group of its class from its fleet,
            // if its fleet has a group of its kind (design +0x48) at all
            int seen = -1;
            for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
                const uint32_t q = obj(k);
                if (m.at<uint8_t>(q) && m.at<int32_t>(q + 0x14) == empire && m.at<int32_t>(q + 4) == group &&
                    m.at<int32_t>(q + 0x10) == kind_value && m.at<int32_t>(q + 0x1b0) < 10000 &&
                    fleet_of(m.at<int32_t>(m.at<uint32_t>(q + 0x28))) == fleet_of(unit))
                    seen = k;
            }
            if (seen == -1)
                throw std::logic_error("AddShipToSpaceBattle: a ship with neither a slot nor a group gets its position from the stack");
            {
                int join = -1, fewest = 10000;
                for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
                    const uint32_t q = obj(k);
                    if (m.at<uint8_t>(q) && m.at<int32_t>(q + 0x14) == empire && m.at<int32_t>(q + 8) == cls &&
                        m.at<int32_t>(q + 0x1b0) < fewest && fleet_of(m.at<int32_t>(m.at<uint32_t>(q + 0x28))) == fleet_of(unit)) {
                        fewest = m.at<int32_t>(q + 0x1b0);
                        join = k;
                    }
                }
                if (join == -1)
                    throw std::logic_error("AddShipToSpaceBattle: no group of the class to join (LogError, then a stale object)");
                const uint32_t o = obj(join);
                if (m.at<int32_t>(o + 0x1b0) >= 10000)
                    return 0;
                m.at<int32_t>(o + 0x1c) += hull_points;
                m.at<int32_t>(o + 0x1a4) += extra;
                const uint32_t list = m.realloc(m.at<uint32_t>(o + 0x28), static_cast<uint32_t>(m.at<int32_t>(o + 0x1b0)) * 4 + 4);
                m.at<uint32_t>(o + 0x28) = list;
                m.at<int32_t>(list + static_cast<uint32_t>(m.at<int32_t>(o + 0x1b0)) * 4) = unit;
                m.at<int32_t>(o + 0x1b0)++;
                add_ship_equipment(game, o, group, cls, design, empire, unit, hull_points);
                return join;
            }
        } else {
            const uint32_t s = m.at<uint32_t>(kFormationSlots) + static_cast<uint32_t>(slot) * 0x54;
            px = cell_to_pos(game, m.at<int32_t>(s), kGridW, m.at<float>(battle + 0x804));
            py = cell_to_pos(game, m.at<int32_t>(s + 4), kGridH, m.at<float>(battle + 0x808));
            pz = cell_to_pos(game, m.at<int32_t>(s + 8), kGridD, m.at<float>(battle + 0x80c));
        }
    }
    // the object: the one asked for, else the first free one, else a new one (at most 120)
    if (object == -1) {
        const int count = m.at<int32_t>(battle + 0xc28);
        int k = 0;
        while (k < count && m.at<uint8_t>(obj(k)))
            k++;
        if (k >= count) {
            if (count >= 0x77)
                return -1;
            m.at<int32_t>(battle + 0xc28) = count + 1;
        }
        object = k;
    }
    m.at<int32_t>(battle + 0x88c + static_cast<uint32_t>(cls + empire * 12) * 4)++; // the class counts
    const uint32_t o = obj(object);
    m.at<int32_t>(o + 4) = group;
    m.at<uint8_t>(o) = 1;
    m.at<int32_t>(o + 0x30) = 0;
    m.at<int32_t>(o + 8) = cls;
    m.at<int32_t>(o + 0x10) = kind_value;
    m.at<int32_t>(o + 0xc) = design;
    m.at<int32_t>(o + 0x14) = empire;
    const uint32_t units = m.alloc(4);
    m.at<uint32_t>(o + 0x28) = units;
    m.at<int32_t>(units) = unit;
    for (uint32_t a : {0x4cu, 0x6cu, 0xbcu})
        m.at<float>(o + a) = py;
    for (uint32_t a : {0x44u, 0x64u, 0xb4u})
        m.at<float>(o + a) = pz;
    for (uint32_t a : {0x48u, 0x68u, 0xb8u})
        m.at<float>(o + a) = px;
    m.at<uint8_t>(o + 1) = 1;
    m.at<int32_t>(o + 0xd4) = 0;
    const uint32_t sr = battle + static_cast<uint32_t>(empire) * 0x6c; // the empire's side record
    m.at<uint32_t>(o + 0x148) = m.at<uint32_t>(sr + 0x2c);
    m.at<uint32_t>(o + 0x14c) = m.at<uint32_t>(sr + 0x30);
    m.at<uint32_t>(o + 0x150) = m.at<uint32_t>(sr + 0x34);
    zero(game, o + 0xd8, 8);
    zero(game, o + 0x154, 0xc);
    zero(game, o + 0x108, 0x10);
    m.at<float>(o + 0x118) = -1.0f;
    zero(game, o + 0x120, 0xc);
    zero(game, o + 0x130, 0xc);
    zero(game, o + 0x140, 8);
    zero(game, o + 0x160, 0x10);
    m.at<int32_t>(o + 0x178) = 10;
    m.at<int32_t>(o + 0x170) = 0;
    m.at<int32_t>(o + 0x18) = 0;
    m.at<int32_t>(o + 0x1c) = hull_points;
    zero(game, o + 0x20, 8);
    m.at<int32_t>(o + 0x17c) = 0;
    m.at<uint8_t>(o + 0x181) = 0;
    m.at<uint8_t>(o + 0x182) = 0;
    zero(game, o + 0x184, 0x10);
    m.at<int32_t>(o + 0x174) = 0;
    m.at<uint8_t>(o + 0x180) = 0;
    m.at<int32_t>(o + 0x1a0) = 0;
    m.at<int32_t>(o + 0x1a4) = extra;
    m.at<int32_t>(o + 0x1ac) = game.rng.draw(6, 0, 3);
    m.at<int32_t>(o + 0x1c8) = m.at<int32_t>(o + 0x14);
    m.at<int32_t>(o + 0x1b8) = -1;
    m.at<int32_t>(o + 0x198) = -1;
    m.at<int32_t>(o + 0x1bc) = -1;
    m.at<int32_t>(o + 0x19c) = object;
    m.at<uint32_t>(o + 0x224) = extra_ptr;
    m.at<int32_t>(o + 0x1b0) = 1;
    m.at<int32_t>(o + 0x1b4) = 1;
    m.at<int32_t>(o + 0x2c) = 1;
    m.at<int32_t>(o + 0x1c0) = 0;
    m.at<uint32_t>(o + 0x214) = kTemplates + static_cast<uint32_t>(cls + group * 12) * 0x30;
    m.at<int32_t>(o + 0x1c4) = 0;
    m.at<uint8_t>(o + 0x1d4) = 0;
    zero(game, o + 0x1cc, 8);
    m.at<int32_t>(o + 0x1a8) = 0;
    zero(game, o + 0x1d5, 7);
    zero(game, o + 0x218, 8);
    m.at<int32_t>(o + 0x254) = 0;
    m.at<int32_t>(o + 0x220) = 0;
    zero(game, o + 0x228, 0x18);
    zero(game, o + 0x244, 8);
    m.at<int32_t>(o + 0x250) = 0;
    m.at<int32_t>(o + 0x34) = 0;
    rotation_from_euler(m.at<float>(o + 0x148), f32(static_cast<double>(m.at<float>(o + 0x14c)) + 3.1415),
                        m.at<float>(o + 0x150), &m.at<float>(o + 0xe4));
    // the cells of the position (+0x48, +0x4c, +0x44), of +0x68.. and of +0xb8..
    const float sx = m.at<float>(battle + 0x804), sy = m.at<float>(battle + 0x808), sz = m.at<float>(battle + 0x80c);
    m.at<int32_t>(o + 0x54) = pos_to_cell(game, m.at<float>(o + 0x48), sx, kGridW);
    m.at<int32_t>(o + 0x58) = pos_to_cell(game, m.at<float>(o + 0x4c), sy, kGridH);
    m.at<int32_t>(o + 0x5c) = pos_to_cell(game, m.at<float>(o + 0x44), sz, kGridD);
    m.at<int32_t>(o + 0x74) = pos_to_cell(game, m.at<float>(o + 0x68), sx, kGridW);
    m.at<int32_t>(o + 0x78) = pos_to_cell(game, m.at<float>(o + 0x6c), sy, kGridH);
    m.at<int32_t>(o + 0x7c) = pos_to_cell(game, m.at<float>(o + 0x64), sz, kGridD);
    m.at<int32_t>(o + 0xc4) = pos_to_cell(game, m.at<float>(o + 0xb8), sx, kGridW);
    m.at<int32_t>(o + 0xc8) = pos_to_cell(game, m.at<float>(o + 0xbc), sy, kGridH);
    m.at<int32_t>(o + 0xcc) = pos_to_cell(game, m.at<float>(o + 0xb4), sz, kGridD);
    if (!m.at<uint8_t>(0xad2564) && slot != -1) { // the formation slot's waypoints (4 ints each) from +0x74
        const uint32_t s = m.at<uint32_t>(kFormationSlots) + static_cast<uint32_t>(slot) * 0x54;
        const int n = m.at<int32_t>(s + 0x10);
        m.at<int32_t>(o + 0x2c) = n;
        for (int k = 0; k < n; k++)
            std::memcpy(m.ptr(o + 0x74 + static_cast<uint32_t>(k) * 16, 16), m.ptr(s + 0x14 + static_cast<uint32_t>(k) * 16, 16), 16);
    }
    add_ship_equipment(game, o, group, cls, design, empire, unit, m.at<int32_t>(o + 0x1c));
    return object;
}

namespace {


// Vector3_Normalize (0x591060)(v, out): the squares summed z, y, x into a float (below
// zero: 0), its sqrt as a float, each part divided by it (no zero check).
void vector3_normalize(const float* v, float* out)
{
    float sq = f32(static_cast<double>(v[2]) * v[2] + static_cast<double>(v[1]) * v[1] + static_cast<double>(v[0]) * v[0]);
    if (sq < 0.0f)
        sq = 0.0f;
    const float len = f32(std::sqrt(static_cast<double>(sq)));
    for (int k = 0; k < 3; k++)
        out[k] = f32(static_cast<double>(v[k]) / len);
}

} // namespace

void space_battle_add_fighters(Game& game, uint32_t battle, uint32_t carrier, int kind, int empire, uint32_t owner_ptr, int design,
                               int count, int wings)
{
    auto& m = game.mem;
    const int k = kind < 0 ? 0 : (kind > 3 ? 3 : kind);
    m.at<uint32_t>(battle + 0xc24) = m.realloc(m.at<uint32_t>(battle + 0xc24), static_cast<uint32_t>(m.at<int32_t>(battle + 0xc2c) + count) * 0xa8);
    const uint32_t kr = battle + static_cast<uint32_t>(k) * 0x38;
    m.at<uint32_t>(battle + 0x15cc + static_cast<uint32_t>(k) * 4) =
        m.realloc(m.at<uint32_t>(battle + 0x15cc + static_cast<uint32_t>(k) * 4), static_cast<uint32_t>(count + m.at<int32_t>(kr + 0x15ec)) * 0x4c);
    const int per = wings == 0 ? 0 : count / wings;
    if (wings > 0) {
        const uint32_t side = battle + 0x1c + static_cast<uint32_t>(empire) * 0x6c;
        int even = per * wings;
        for (int w = wings; w != 0; w--) {
            const uint32_t f = m.at<uint32_t>(battle + 0xc24) + static_cast<uint32_t>(m.at<int32_t>(battle + 0xc2c)) * 0xa8;
            const uint32_t g = m.at<uint32_t>(battle + 0x15cc + static_cast<uint32_t>(k) * 4) + static_cast<uint32_t>(m.at<int32_t>(kr + 0x15ec)) * 0x4c;
            if (even < count) {
                m.at<int32_t>(f + 0x80) = per + 1;
                count -= per + 1;
            } else {
                m.at<int32_t>(f + 0x80) = per;
                count -= per;
            }
            const float base[3] = {m.at<float>(side), m.at<float>(side + 4), m.at<float>(side + 8)};
            for (uint32_t a = 0; a < 3; a++) {
                const int r = game.rng.draw(6, 200, 999);
                m.at<float>(f + 4 + a * 4) = f32(static_cast<double>(static_cast<float>(((r - 500) * 12) / 500)) + base[a]);
            }
            m.at<int32_t>(f + 0x84) = field<int32_t>(game.design(empire, design), 0x2c);
            m.at<int32_t>(f + 0x6c) = design;
            m.at<uint32_t>(f + 0x7c) = owner_ptr;
            m.at<int32_t>(f + 0x70) = empire;
            m.at<int32_t>(f + 0x78) = kind;
            m.at<uint32_t>(f + 0x74) = carrier;
            m.at<int32_t>(f + 0xa0) = k;
            m.at<int32_t>(f + 0xa4) = m.at<int32_t>(kr + 0x15ec);
            m.at<uint32_t>(f + 0x34) = m.at<uint32_t>(battle + 0xc20);
            m.at<int32_t>(f + 0x38) = 0;
            m.at<uint32_t>(f + 0x14) = m.at<uint32_t>(f + 4);
            m.at<uint32_t>(f + 0x18) = m.at<uint32_t>(f + 8);
            m.at<int32_t>(f + 0x60) = 0;
            m.at<uint8_t>(f) = 1;
            m.at<uint32_t>(f + 0x1c) = m.at<uint32_t>(f + 0xc);
            m.at<int32_t>(f + 0x64) = 0;
            m.at<int32_t>(f + 0x68) = 0;
            m.at<int32_t>(f + 0x58) = 0;
            m.at<int32_t>(f + 0x5c) = 0;
            m.at<uint32_t>(f + 0x20) = m.at<uint32_t>(f + 0x10);
            m.at<uint8_t>(f + 0x88) = 0;
            m.at<uint8_t>(f + 0x89) = 0;
            zero(game, f + 0x8c, 0xc);
            m.at<int32_t>(f + 0x9c) = 0;
            // the heading: toward the centre. Its fourth float is a stack word the
            // normalisation never writes (kept 0 here).
            const float to[3] = {-m.at<float>(f + 4), -m.at<float>(f + 8), -m.at<float>(f + 0xc)};
            float d[4] = {0, 0, 0, 0};
            vector3_normalize(to, d);
            for (uint32_t a = 0; a < 4; a++)
                m.at<float>(f + 0x40 + a * 4) = d[a];
            for (uint32_t a = 0; a < 3; a++)
                d[a] = f32(static_cast<double>(0.2f) * d[a]);
            for (uint32_t a = 0; a < 4; a++) {
                m.at<float>(f + 0x24 + a * 4) = d[a];
                m.at<float>(g + 0x18 + a * 4) = d[a];
            }
            m.at<int32_t>(f + 0x54) = 0;
            m.at<uint32_t>(g + 8) = m.at<uint32_t>(f + 0xc);
            m.at<uint32_t>(g) = m.at<uint32_t>(f + 4);
            m.at<uint32_t>(g + 4) = m.at<uint32_t>(f + 8);
            for (uint32_t a : {5u, 4u, 0xcu, 0xeu, 0xfu})
                m.at<float>(g + a * 4) = 1.0f;
            m.at<uint32_t>(g + 0xc) = 0x2c2c2c;
            m.at<float>(g + 0x2c) = -1.0f;
            m.at<int32_t>(g + 0x40) = 0;
            m.at<int32_t>(battle + 0xc2c)++;
            even -= per;
            m.at<int32_t>(battle + 0xc38)++;
            m.at<int32_t>(kr + 0x15ec)++;
        }
    }
    m.at<uint8_t>(kr + 0x15e8) = 1;
    m.at<uint32_t>(kr + 0x15dc) = m.at<uint32_t>(battle + 0x15cc + static_cast<uint32_t>(k) * 4);
}

void space_battle_add_orbital(Game& game, uint32_t battle, int kind, int count, int hits, uint32_t owner_ptr)
{
    auto& m = game.mem;
    if (m.at<int32_t>(battle + 0xc90) >= 0x32)
        return;
    const float scale = kind == 0x79 ? 1.3f : kind == 0x7a ? 1.5f : kind == 0x7b ? 1.8f : 1.0f;
    const int weapon = kind >= 0x71 && kind <= 0x74 ? kind - 0x71 + 0x14 : -1;
    const int n = m.at<int32_t>(battle + 0xc90);
    const uint32_t list = m.realloc(m.at<uint32_t>(battle + 0xc94), static_cast<uint32_t>(n + 1) * 0xa8);
    m.at<uint32_t>(battle + 0xc94) = list;
    m.at<int32_t>(battle + 0xc90) = n + 1;
    const uint32_t o = list + static_cast<uint32_t>(n) * 0xa8;
    m.at<int32_t>(o + 0x14) = weapon;
    if (weapon > 0) {
        const uint32_t w = 0x7033a0 + static_cast<uint32_t>(weapon) * 0x5c;
        m.at<int32_t>(o + 0x18) = m.at<int32_t>(w);
        const int reload = m.at<int32_t>(w + 4);
        m.at<int32_t>(o + 0x28) = reload;
        m.at<int32_t>(o + 0x1c) = count;
        const int first = game.rng.draw(6, 0, reload - 1);
        m.at<int32_t>(o + 0x20) = first;
        m.at<int32_t>(o + 0x24) = first;
        std::memcpy(m.ptr(o + 0x2c, 0x30), m.ptr(w + 8, 0x30), 0x30);
        std::memcpy(m.ptr(o + 0x5c, 0x20), m.ptr(w + 0x38, 0x20), 0x20);
        std::memcpy(m.ptr(o + 0x7c, 3), m.ptr(w + 0x58, 3), 3);
        m.at<int32_t>(o + 0x80) = hits;
    }
    const float r = static_cast<float>(m.at<int32_t>(battle + 0x858) << 10);
    float v[3];
    v[0] = -100.0f;
    v[1] = static_cast<float>(game.rng.draw(6, 0, 99) - 0x50);
    v[2] = static_cast<float>(game.rng.draw(6, 0, 99) - 0xb4);
    vector_normalize(v);
    m.at<float>(o) = f32(static_cast<double>(v[2]) * r + static_cast<float>(m.at<int32_t>(battle + 0x84c)));
    m.at<float>(o + 4) = f32(static_cast<double>(v[1]) * r + static_cast<float>(m.at<int32_t>(battle + 0x850)));
    m.at<float>(o + 8) = f32(static_cast<double>(v[0]) * r + static_cast<float>(m.at<int32_t>(battle + 0x854)));
    m.at<uint32_t>(o + 0x84) = owner_ptr;
    m.at<int32_t>(o + 0xa4) = n;
    m.at<uint8_t>(o + 0x88) = 1;
    m.at<uint8_t>(o + 0x89) = 0;
    m.at<uint8_t>(o + 0x8a) = 0;
    m.at<uint8_t>(o + 0x8b) = 0;
    m.at<int32_t>(o + 0x8c) = 0;
    m.at<int32_t>(o + 0x90) = 0;
    m.at<int32_t>(o + 0x98) = -1;
    m.at<int32_t>(o + 0x9c) = 0;
    m.at<int32_t>(o + 0x10) = m.at<int32_t>(battle + 0xc8c) == m.at<int32_t>(battle + 0xc3c) ? 1000 : 1;
    m.at<float>(o + 0xa0) = scale;
}

namespace {

int32_t mul32(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) * static_cast<uint32_t>(b)); }

// SpaceBattle_InitWeaponDamage (0x574070): the damage tables (12 per weapon) from the
// weapons' base values and the items' firepower (g_Item_Firepower 0x6a18b4).
void init_weapon_damage(Game& game)
{
    auto& m = game.mem;
    int idx = 0;
    for (uint32_t c = 0x7020f4; c < 0x703b30; c += 0x5c, idx++) {
        const int32_t fp = m.at<int32_t>(0x6a18b4 + static_cast<uint32_t>(idx) * 4);
        if (idx >= 17 && idx <= 32) {
            const int32_t v = mul32(m.at<int32_t>(c + 0xc94), fp);
            for (uint32_t k = 0; k < 12; k++)
                m.at<int32_t>(c + 0xc98 + k * 4) = (idx == 0x1c || idx == 0x1d) ? v / 3500 : v / 250;
        }
        if (c >= 0x703850 && c <= 0x703a78) {
            const int32_t f = c >= 0x703964 ? mul32(fp, 25) : fp;
            for (uint32_t k = 0; k < 12; k++)
                m.at<int32_t>(c + 4 + k * 4) = mul32(m.at<int32_t>(c), f) / 250;
        }
    }
    uint32_t d = 0x703ad8; // g_SpaceWeapon_Damage_Rec20, by g_PlanetGun_DamageBase
    for (uint32_t e = 0x6a1a78; e <= 0x6a1a88; e += 4, d += 0x5c)
        for (uint32_t k = 0; k < 12; k++)
            m.at<int32_t>(d + k * 4) = mul32(m.at<int32_t>(e), m.at<int32_t>(d - 4)) / 250;
}

// SpaceBattle_AllocParticleLists (0x572a30)(battle): the five particle lists (sizes at
// g_SpaceBattle_ParticleList0Size 0x707e1c, 0x4c bytes an item).
void alloc_particle_lists(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    for (uint32_t k = 0; k < 5; k++) {
        const uint32_t r = battle + 0x1438 + k * 0x38;
        const int n = m.at<int32_t>(0x707e1c + k * 4);
        const uint32_t list = m.alloc(static_cast<uint32_t>(n) * 0x4c);
        m.at<uint32_t>(r - 0xc) = list;
        m.at<int32_t>(r + 4) = n;
        m.at<uint8_t>(r) = 0;
        m.at<int32_t>(r - 8) = 0;
        m.at<float>(r + 8) = 100.0f;
        for (int i = 0; i < n; i++) {
            const uint32_t q = list + static_cast<uint32_t>(i) * 0x4c;
            zero(game, q, 0x18);
            m.at<int32_t>(q + 0x2c) = 0;
            m.at<float>(q + 0x30) = 1.0f;
        }
        m.at<int32_t>(battle + 0x1544 + k * 4) = 0;
    }
}

// ShotEffects_AllocLists (0x5874c0): the shot effect kinds in use get their lists.
void alloc_shot_effect_lists(Game& game)
{
    auto& m = game.mem;
    for (uint32_t p = 0x70212c; p < 0x7033ec; p += 0x78) {
        if (!m.at<uint8_t>(p - 0x4c))
            continue;
        const int n = m.at<int32_t>(p - 0x38);
        const uint32_t a = m.alloc(static_cast<uint32_t>(n) * 0x4c);
        m.at<uint32_t>(p - 0x10) = a;
        const uint32_t b = m.alloc(static_cast<uint32_t>(n) * 0xa8);
        m.at<uint32_t>(p + 0x28) = b;
        m.at<int32_t>(p - 0xc) = 0;
        m.at<int32_t>(p) = n;
        m.at<uint8_t>(p - 4) = 1;
        m.at<float>(p + 4) = 100.0f;
        for (int i = 0; i < n; i++) {
            const uint32_t q = a + static_cast<uint32_t>(i) * 0x4c;
            zero(game, q, 0x18);
            m.at<float>(q + 0x30) = 1.0f;
            m.at<float>(q + 0x38) = 1.0f;
            m.at<float>(q + 0x3c) = 1.0f;
            m.at<int32_t>(q + 0x40) = 0;
            m.at<int32_t>(q + 0x2c) = 0;
            m.at<int32_t>(b + 0x14 + static_cast<uint32_t>(i) * 0xa8) = 0;
        }
    }
}

} // namespace

void space_battle_clear_slot(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    const auto D = [&](uint32_t i) -> int32_t& { return m.at<int32_t>(battle + i * 4); };
    const auto F = [&](uint32_t i) -> float& { return m.at<float>(battle + i * 4); };
    const auto B = [&](uint32_t off) -> uint8_t& { return m.at<uint8_t>(battle + off); };
    zero(game, battle, 0x201 * 4);
    zero(game, battle + 0x16f4, 0xe4 * 4);
    zero(game, battle + 0x88c, 0xe4 * 4);
    // the 19 x 19 relations: 1 where the diplomacy matrix (0x26-byte cells) says 1, else
    // 2; then the diagonal, column 0 and row 0 cleared
    const uint32_t rel = battle + 0xca0;
    for (uint32_t i = 0; i < 19; i++)
        for (uint32_t j = 0; j < 19; j++)
            B(0xca0 + i * 19 + j) = m.at<uint8_t>(0x9fc175 + (i * 19 + j) * 0x26) == 1 ? 1 : 2;
    for (uint32_t k = 0; k < 19; k++)
        m.at<uint8_t>(rel + k * 0x14) = 0;
    for (uint32_t k = 0; k < 19; k++)
        m.at<uint8_t>(rel + k * 0x13) = 0;
    zero(game, rel, 0x13);
    D(0x7e6) = 0;
    m.at<uint32_t>(battle + 0x7e7 * 4) = 0xbf4ccccd;
    F(0x7e8) = 200.0f;
    D(0x7e9) = 0;
    D(0x7ea) = 0;
    m.at<int32_t>(kGridD) = 10;
    D(0x7eb) = 0;
    D(0x7ec) = 0;
    D(0x317) = m.at<int32_t>(0xa96490); // g_View_PivotX..W
    D(0x206) = 10;
    D(0x318) = m.at<int32_t>(0xa96494);
    F(0x20b) = -15.0f;
    F(0x20c) = 15.0f;
    D(0x319) = m.at<int32_t>(0xa96498);
    D(0x321) = m.at<int32_t>(0xa2dc34); // g_View_AngleY
    D(0x31a) = m.at<int32_t>(0xa9649c);
    D(800) = m.at<int32_t>(0xa2dc30); // g_View_AngleX
    F(0x208) = 192.0f;
    F(0x20a) = 192.0f;
    D(0x322) = m.at<int32_t>(0xa2dbf8); // g_View_OffsetZ
    F(0x201) = 3.0f;
    F(0x202) = 3.0f;
    F(0x203) = 3.0f;
    F(0x20d) = 384.0f;
    F(0x20e) = 384.0f;
    D(0x204) = 0x80;
    D(0x205) = 0x80;
    F(0x207) = -192.0f;
    F(0x209) = -192.0f;
    F(0x20f) = 30.0f;
    D(0x212) = 0x301;
    F(0x211) = 18.0f;
    m.at<int32_t>(kGridW) = 0x80;
    m.at<int32_t>(kGridH) = 0x80;
    alloc_particle_lists(game, battle);
    D(0x210) = 8;
    for (uint32_t k = 0; k < 19; k++) {
        const uint32_t b = 8 + k * 0x1b;
        D(b - 1) = 0;
        D(b) = 0;
        D(b + 1) = 0;
        m.at<uint32_t>(battle + (b + 3) * 4) = 0x3fc90e56;
        D(b + 4) = 0;
        m.at<uint32_t>(battle + (b + 5) * 4) = 0xbfc90e56;
    }
    D(8) = 0;
    D(7) = 0;
    D(0x22) = 0;
    D(0x23) = 0;
    D(0x56e) = 0;
    D(0xf) = 0;
    F(9) = f32(static_cast<double>(F(0x202)) * -20.0);
    D(0x2a) = 0;
    D(0x571) = 100;
    D(0x324) = 0;
    D(0x325) = 0;
    D(0x30a) = 0;
    D(0x30b) = 0;
    F(0x24) = f32(static_cast<double>(F(0x202)) * 20.0);
    for (uint32_t i : {0x30cu, 0x30du, 0x30eu, 0x309u, 0x573u, 0x574u, 0x575u, 0x576u})
        D(i) = 0;
    for (uint32_t k = 0; k < 19; k++) {
        D(0x10 + k * 0x1b) = 0x32;
        D(0x11 + k * 0x1b) = 0;
        D(0x12 + k * 0x1b) = 0;
    }
    D(0x308) = static_cast<int32_t>(m.alloc(72000));
    D(0x307) = static_cast<int32_t>(m.alloc(static_cast<uint32_t>(D(0x212) + 0x78) * 0x20));
    D(0x729) = static_cast<int32_t>(m.alloc(0x1c200));
    D(0x56b) = 0;
    D(0x56c) = 0;
    D(0x56d) = 0;
    D(0x570) = 0;
    for (int k = 0; k < D(0x212); k++)
        zero(game, static_cast<uint32_t>(D(0x307)) + static_cast<uint32_t>(k) * 0x20, 0x20);
    D(0x314) = 0;
    D(0x315) = 0;
    D(0x326) = 0;
    D(0x327) = 0;
    for (uint32_t k = 0; k < 19; k++)
        D(0x13 + k * 0x1b) = 0;
    B(0x1d2b) = m.at<uint8_t>(0xa03b6a); // g_Mouse_LeftButtonDown
    B(0x1d29) = m.at<uint8_t>(0xa03b5d); // g_Mouse_RightButtonDown
    D(0x753) = m.at<int32_t>(0xa03b7c);  // g_LastMouseX
    D(0x755) = m.at<int32_t>(0xa03b78);  // g_LastMouseY
    D(0x585) = D(0x574);
    const float half_w = f32(static_cast<double>(static_cast<float>(m.at<int32_t>(0x6def6c) - 1)) * 320.0 / 639.0);
    m.at<float>(0x6ea020) = half_w; // g_ScreenWidthHalf
    D(0x5a1) = D(0x576);
    D(0x748) = -1;
    D(0x749) = 0;
    B(0x1d8e) = 0;
    B(0x1d8f) = 0;
    B(0x1d8d) = 0;
    B(0x763 * 4) = 1;
    B(0x777 * 4) = 0;
    B(0x74c * 4) = 0;
    B(0x1d31) = 0;
    B(0x1d32) = 0;
    B(0x1d33) = 0;
    D(0x77c) = 0;
    D(0x77d) = 0;
    D(0x77e) = 0;
    D(0x578) = 0;
    D(0x579) = 0;
    D(0x57b) = 0;
    B(0x57a * 4) = 1;
    D(0x586) = 0;
    D(0x587) = 0;
    D(0x589) = 0;
    B(0x588 * 4) = 1;
    D(0x593) = D(0x575);
    D(0x594) = 0;
    D(0x595) = 0;
    D(0x597) = 0;
    B(0x596 * 4) = 1;
    D(0x5a2) = 0;
    D(0x5a3) = 0;
    D(0x5a5) = 0;
    B(0x5a4 * 4) = 1;
    F(0x804) = half_w;
    D(0x577) = D(0x573);
    F(0x57c) = 100.0f;
    F(0x58a) = 100.0f;
    F(0x598) = 100.0f;
    F(0x5a6) = 100.0f;
    alloc_shot_effect_lists(game);
    zero(game, battle + 0xe09, 0x13);
    D(0x38c) = 0;
    zero(game, battle + 0x3a0 * 4, 0x168 * 4);
    D(0x508) = 0;
    D(0x7de) = 0;
    D(0x323) = -1;
    B(0x7df * 4) = 0;
    B(0x1f7d) = 0;
    B(0x1f7e) = 0;
    B(0x1f7f) = 0;
    D(0x7e0) = 0;
    D(0x7e1) = 0;
    D(0x7dc) = 8;
    D(0x7dd) = 0x10;
    zero(game, battle + 0xabe * 4, 0x20 * 4);
    D(0x7e2) = 0;
    D(0x7e3) = -1;
    D(0x7e4) = -1;
    D(0x7e5) = 0;
    D(0x7ed) = 0;
    m.at<int32_t>(0xa9a510) = 0; // g_SpaceBattle_CursorMode
    D(0x7ee) = 0;
    D(0x7ef) = 0;
    D(0x7f0) = 0;
    D(0x7f5) = 1;
    D(0x7f6) = 0;
    D(0x7f7) = 0;
    D(0x7f8) = 0;
    D(0x7f9) = 0x28;
    zero(game, battle + 0x76d * 4, 9 * 4);
    zero(game, battle + 0x55e * 4, 9 * 4);
    B(0x7fa * 4) = 1;
    for (uint32_t i = 0x7fb; i <= 0x801; i++)
        D(i) = 0;
    zero(game, battle + 0x802 * 4, 4);
    D(0x803) = 0;
    D(0x805) = 1;
    D(0x806) = 1;
    D(0x807) = 0;
    D(0x808) = 0;
    D(0x809) = 0;
    D(0x80a) = 1;
    D(0x80b) = 0;
    D(0x80c) = -1;
    for (uint32_t i = 0x80d; i <= 0x811; i++)
        D(i) = 0;
    D(0x813) = 0;
    D(0x814) = 0;
    zero(game, battle + 0x816 * 4, 0x118 * 4);
    zero(game, battle + 0x92e * 4, 0x172 * 4);
    zero(game, battle + 0xaa0 * 4, 10 * 4);
    zero(game, battle + 0xaaa * 4, 10 * 4);
    zero(game, battle + 0xab4 * 4, 10 * 4);
    zero(game, battle + 0xade * 4, 6 * 4);
    zero(game, battle + 0xaf7 * 4, 0x78 * 4);
    D(0xb6f) = 0;
    zero(game, battle + 0xae4 * 4, 0x13 * 4);
    B(0x2055) = 0;
    F(0xb74) = 1.0f;
    // asteroids: always in the debug mode, else on a GetRandom(6, 0, 1)
    bool asteroids = true;
    if (!m.at<uint8_t>(0xad2554) && game.rng.draw(6, 0, 1) == 0) { // g_Debug_AsteroidsEnabled
        B(0xb70 * 4) = 0;
        D(0xb71) = 0;
        D(0xb72) = 0;
        D(0xb73) = 0;
        asteroids = false;
    }
    if (asteroids) {
        B(0xb70 * 4) = 1;
        D(0xb71) = game.rng.draw(6, 0, 2);
        D(0xb72) = game.rng.draw(6, 0, 5);
        D(0xb73) = game.rng.draw(6, 0, 7);
    }
    B(0xb75 * 4) = 1;
    B(0x2dd5) = 0;
    B(0x2dd6) = 0;
    D(0xb76) = 0;
    D(0xb77) = -1;
    B(0xb78 * 4) = 0;
    B(0x2de1) = 0;
    D(0x313) = 0;
    m.at<int32_t>(0xad2574) = 0; // g_LastCombatSpeechTick
    init_weapon_damage(game);
    B(0x2de8) = 1; // SpaceBattle_UpdateStatus's once-per-battle crew levels
    B(0xb7a * 4) = 1;
    m.at<int32_t>(0xabebb8) = 0; // g_SpaceBattle_CameraGlideProgress
}

namespace {

// SpaceBattle_LoadFormation (0x590a70)(name, &g_Formation_SlotCount): SPACEWAR\<name>:
// the slot count, then per slot 0x54 bytes (cell x, y, z, class, the waypoint count,
// 4 waypoints of 4 ints) into a malloc'd array. A missing file leaves no slots.
void load_formation(Game& game, const char* name)
{
    auto& m = game.mem;
    const auto bytes = game.data.read(std::string("SPACEWAR\\") + name);
    if (!bytes)
        return;
    if (bytes->size() < 4)
        throw std::runtime_error("SpaceBattle_LoadFormation: a short formation file");
    int32_t n;
    std::memcpy(&n, bytes->data(), 4);
    m.at<int32_t>(kFormationCount) = n;
    const uint32_t slots = m.alloc(static_cast<uint32_t>(n) * 0x54);
    m.at<uint32_t>(kFormationSlots) = slots;
    if (bytes->size() < 4 + static_cast<std::size_t>(n) * 0x54)
        throw std::runtime_error("SpaceBattle_LoadFormation: a short formation file");
    std::memcpy(m.ptr(slots, static_cast<uint32_t>(n) * 0x54), bytes->data() + 4, static_cast<std::size_t>(n) * 0x54);
}

void free_formation(Game& game)
{
    auto& m = game.mem;
    if (m.at<uint32_t>(kFormationSlots) != 0) {
        m.free(m.at<uint32_t>(kFormationSlots));
        m.at<uint32_t>(kFormationSlots) = 0;
    }
}

// SpaceBattle_RotateFormation (0x572f70)(formation, dir): every slot's and waypoint's
// cell (x, y) turned about the grid's centre by the normalised (dir.x, dir.y, 0).
void rotate_formation(Game& game, const float* dir)
{
    auto& m = game.mem;
    float n[3] = {dir[0], dir[1], 0.0f};
    vector_normalize(n);
    const int count = m.at<int32_t>(kFormationCount);
    if (count <= 0)
        return;
    const uint32_t battle = space_battle_current(game);
    const float hw = static_cast<float>(half(m.at<int32_t>(battle + 0x810)));
    const float hh = static_cast<float>(half(m.at<int32_t>(battle + 0x814)));
    const auto turn = [&](uint32_t at) {
        const float a = f32(static_cast<double>(static_cast<float>(m.at<int32_t>(at + 4))) - hh);
        const float b = f32(static_cast<double>(static_cast<float>(m.at<int32_t>(at))) - hw);
        const int32_t x = ftol(static_cast<double>(a) * n[0] + static_cast<double>(b) * n[1] + hw);
        const int32_t y = ftol(static_cast<double>(a) * n[1] - static_cast<double>(b) * n[0] + hh);
        m.at<int32_t>(at) = x;
        m.at<int32_t>(at + 4) = y;
    };
    for (int k = 0; k < count; k++) {
        const uint32_t s = m.at<uint32_t>(kFormationSlots) + static_cast<uint32_t>(k) * 0x54;
        turn(s);
        for (int w = 0; w < m.at<int32_t>(s + 0x10); w++)
            turn(s + 0x14 + static_cast<uint32_t>(w) * 16);
    }
}

// SpaceBattle_GetGroupCentre (0x583830)(objects, n), thiscall on the battle: the mean
// cell (+0x159c..+0x15a4, int divisions) and the mean +0x14c (+0x15a8).
void group_centre(Game& game, uint32_t battle, const std::vector<uint32_t>& objs)
{
    auto& m = game.mem;
    const int n = static_cast<int>(objs.size());
    if (n == 0)
        return;
    int x = 0, y = 0, z = 0;
    float a = 0.0f;
    for (uint32_t o : objs) {
        a = f32(static_cast<double>(a) + m.at<float>(o + 0x14c));
        x += m.at<int32_t>(o + 0x54);
        y += m.at<int32_t>(o + 0x58);
        z += m.at<int32_t>(o + 0x5c);
    }
    m.at<int32_t>(battle + 0x159c) = x / n;
    m.at<int32_t>(battle + 0x15a0) = y / n;
    m.at<int32_t>(battle + 0x15a4) = z / n;
    m.at<float>(battle + 0x15a8) = f32(static_cast<double>(a) / static_cast<float>(n));
}

} // namespace

void space_battle_order_move(Game& game, uint32_t battle, float z, float x, float y, int object)
{
    auto& m = game.mem;
    if (m.at<uint8_t>(0xad2564))
        throw std::logic_error("SpaceBattle_OrderMove: the battle editor's path is not ported");
    const uint32_t o = m.at<uint32_t>(battle + 0xc20) + static_cast<uint32_t>(object) * 600;
    if (m.at<int32_t>(o + 0x1c0) != 0)
        return;
    m.at<float>(o + 0x68) = x;
    m.at<float>(o + 0x6c) = y;
    m.at<float>(o + 0x64) = z;
    const float sx = m.at<float>(battle + 0x804), sy = m.at<float>(battle + 0x808), sz = m.at<float>(battle + 0x80c);
    m.at<int32_t>(o + 0x74) = pos_to_cell(game, x, sx, kGridW);
    m.at<int32_t>(o + 0x78) = pos_to_cell(game, y, sy, kGridH);
    m.at<int32_t>(o + 0x7c) = pos_to_cell(game, z, sz, kGridD);
    m.at<float>(o + 0x68) = cell_to_pos(game, m.at<int32_t>(o + 0x74), kGridW, sx);
    m.at<float>(o + 0x6c) = cell_to_pos(game, m.at<int32_t>(o + 0x78), kGridH, sy);
    m.at<float>(o + 0x64) = cell_to_pos(game, m.at<int32_t>(o + 0x7c), kGridD, sz);
    m.at<float>(o + 0x174) = -1.0f;
    m.at<int32_t>(o + 0x140) = -1000;
    std::memcpy(m.ptr(o + 0xb4, 0x20), m.ptr(o + 0x64, 0x20), 0x20);
    m.at<int32_t>(o + 0x15c) = 1;
    m.at<uint8_t>(o + 0x180) = 1;
    zero(game, o + 0x130, 0xc);
    m.at<int32_t>(o + 0x254) = 0;
}

namespace {
void select_all_own(Game& game, uint32_t battle);
}

void space_battle_deploy_side(Game& game, uint32_t battle, int side)
{
    auto& m = game.mem;
    const uint32_t sr = battle + static_cast<uint32_t>(side) * 0x6c;
    const int n = m.at<int32_t>(sr + 0x60);
    const uint32_t list = m.at<uint32_t>(sr + 0x5c);
    for (int k = 0; k < n; k++) {
        const int obj = m.at<int32_t>(list + static_cast<uint32_t>(k) * 0x1c + 0x14);
        if (obj == -1)
            continue;
        const uint32_t o = m.at<uint32_t>(battle + 0xc20) + static_cast<uint32_t>(obj) * 600;
        m.at<uint8_t>(o) = 0;
        if (m.at<uint32_t>(o + 0x34) != 0)
            throw std::logic_error("SpaceBattle_DeploySideFormation: a redeployed ship with a model (UnregisterObject) is not ported");
    }
    // every empire's objects, and the direction to the others' centres
    std::vector<uint32_t> by_empire[19];
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = m.at<uint32_t>(battle + 0xc20) + static_cast<uint32_t>(k) * 600;
        const int e = m.at<int32_t>(o + 0x14);
        if (m.at<uint8_t>(o) && e != 0)
            by_empire[e].push_back(o);
    }
    float v[19][4] = {};
    int nv = 0;
    for (int e = 0; e < 19; e++) {
        if (by_empire[e].empty())
            continue;
        group_centre(game, battle, by_empire[e]);
        v[nv][0] = static_cast<float>(m.at<int32_t>(battle + 0x159c) - half(m.at<int32_t>(battle + 0x810)));
        v[nv][1] = static_cast<float>(m.at<int32_t>(battle + 0x15a0) - half(m.at<int32_t>(battle + 0x814)));
        v[nv][2] = 0.0f;
        nv++;
    }
    for (int k = 0; k < nv; k++)
        vector_normalize(v[k]);
    float d[3];
    if (nv == 0) {
        d[0] = 0.0f;
        d[1] = -1.0f;
        d[2] = 0.0f;
    } else if (nv == 1) {
        d[0] = -v[0][0];
        d[1] = -v[0][1];
        d[2] = -v[0][2];
    } else if (nv == 2) {
        float mid[3];
        for (int a = 0; a < 3; a++)
            mid[a] = f32((static_cast<double>(v[1][a]) + v[0][a]) / 2.0);
        if (mid[0] == 0.0f && mid[1] == 0.0f && mid[2] == 0.0f) { // Vector3_Magnitude == 0
            d[0] = v[0][1];
            d[1] = -v[0][0];
            d[2] = v[0][2];
        } else {
            d[0] = -mid[0];
            d[1] = -mid[1];
            d[2] = -mid[2];
        }
    } else {
        throw std::logic_error("SpaceBattle_DeploySideFormation: three or more empires leave the direction unset (stack garbage)");
    }
    vector_normalize(d);
    d[0] = f32(static_cast<double>(d[0]) * -1.0f);
    d[1] = f32(static_cast<double>(d[1]) * -1.0f);
    rotate_formation(game, d);
    // slots too near the objects already placed are taken
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = m.at<uint32_t>(battle + 0xc20) + static_cast<uint32_t>(k) * 600;
        if (!m.at<uint8_t>(o))
            continue;
        for (int i = 0; i < m.at<int32_t>(kFormationCount); i++) {
            const uint32_t s = m.at<uint32_t>(kFormationSlots) + static_cast<uint32_t>(i) * 0x54;
            const int sc = m.at<int32_t>(s + 0xc);
            if (sc < 0)
                continue;
            const uint32_t g = static_cast<uint32_t>(m.at<int32_t>(o + 4)) * 12;
            const float mine = f32(static_cast<double>(m.at<float>(kTemplateScale + (static_cast<uint32_t>(m.at<int32_t>(o + 8)) + g) * 0x30)) *
                                   1024.0f);
            const float reach = f32(static_cast<double>(m.at<float>(kTemplateScale + (static_cast<uint32_t>(sc) + g) * 0x30)) *
                                        1024.0f + mine);
            const float p[3] = {m.at<float>(o + 0x44), m.at<float>(o + 0x48), m.at<float>(o + 0x4c)};
            const float q[3] = {cell_to_pos(game, m.at<int32_t>(s + 8), kGridD, m.at<float>(battle + 0x80c)),
                                cell_to_pos(game, m.at<int32_t>(s), kGridW, m.at<float>(battle + 0x804)),
                                cell_to_pos(game, m.at<int32_t>(s + 4), kGridH, m.at<float>(battle + 0x808))};
            if (vec3_distance(p, q) < reach)
                m.at<int32_t>(s + 0xc) = -1;
        }
    }
    for (int k = 0; k < n; k++) {
        const uint32_t e = list + static_cast<uint32_t>(k) * 0x1c;
        m.at<int32_t>(e + 0x14) = space_battle_add_ship(game, battle, m.at<int32_t>(e), m.at<int32_t>(e + 4), m.at<int32_t>(e + 8),
                                                        m.at<int32_t>(e + 0xc), m.at<uint32_t>(e + 0x10), -1, m.at<int32_t>(e + 0x18));
    }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = m.at<uint32_t>(battle + 0xc20) + static_cast<uint32_t>(k) * 600;
        if (m.at<uint8_t>(o) && m.at<int32_t>(o + 0x14) == side) {
            // facing the centre (straight down when at the centre)
            float* f = &m.at<float>(o + 0x110);
            f[0] = -m.at<float>(o + 0x44);
            f[1] = -m.at<float>(o + 0x48);
            f[2] = -m.at<float>(o + 0x4c);
            if (f[0] == 0.0f && f[1] == 0.0f && f[2] == 0.0f)
                f[2] = -1.0f;
            vector_normalize(f);
            if (m.at<int32_t>(o + 0x2c) > 1) {
                // off to the first waypoint. The original passes the waypoint's x for its y.
                const float x = cell_to_pos(game, m.at<int32_t>(o + 0x74), kGridW, m.at<float>(battle + 0x804));
                const float z = cell_to_pos(game, m.at<int32_t>(o + 0x7c), kGridD, m.at<float>(battle + 0x80c));
                space_battle_order_move(game, battle, z, x, x, k);
                for (int w = 0; w < m.at<int32_t>(o + 0x2c) - 1; w++)
                    std::memcpy(m.ptr(o + 0x74 + static_cast<uint32_t>(w) * 16, 16), m.ptr(o + 0x84 + static_cast<uint32_t>(w) * 16, 16), 16);
                m.at<int32_t>(o + 0x2c)--;
            }
        }
        // with the battle on screen (+0x1f7c) every live object gets its model
        // (SpaceBattle_CreateObjectModel: +0x34 and its light): screen only
    }
    // on screen (a formation picked in the formation phase): the player's ships are
    // selected again (the step reads +0x181), and the radar lines rebuilt
    // (SpaceBattle_AddObjectLines: screen only)
    if (m.at<uint8_t>(battle + 0x1f7c))
        select_all_own(game, battle);
}

// SpaceBattle_ApplyFormation (0x590550)(battle, name) outside the editor: the player's
// side, when it has ships, deployed again through the formation file (a missing file:
// false, nothing changes). The battle screen's tick (SpaceBattleUI_Tick) calls it when
// the picked formation (+0x2dd8) differs from the applied one (+0x2ddc), with
// "felallas<+0x2dd8 + 1>", then copies +0x2dd8 to +0x2ddc.
bool space_battle_apply_formation(Game& game, uint32_t battle, const char* name)
{
    auto& m = game.mem;
    if (m.at<uint8_t>(0xad2564)) // g_SpaceBattle_EditorMode
        throw std::logic_error("SpaceBattle_ApplyFormation: the battle editor's path is not ported");
    const int side = m.at<int32_t>(battle + 0xc3c);
    if (m.at<int32_t>(battle + 0x60 + static_cast<uint32_t>(side) * 0x6c) == 0)
        return true;
    m.at<int32_t>(kFormationCount) = 0;
    m.at<uint32_t>(kFormationSlots) = 0;
    load_formation(game, name);
    if (m.at<uint32_t>(kFormationSlots) == 0)
        return false;
    space_battle_deploy_side(game, battle, side);
    free_formation(game);
    return true;
}

namespace {

// ResetSpaceBattleState (0x590bb0)(battle): the list of empires present (+0xe09, count
// +0xe30) rebuilt with what each has (+0xe1c: 1 ships, 2 fighters, 4 orbital structures).
void reset_battle_state(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    m.at<int32_t>(battle + 0xe30) = 0;
    zero(game, battle + 0xe1c, 0x13);
    const auto mark = [&](uint32_t empire, uint8_t bit) {
        bool found = false;
        for (int k = 0; k < m.at<int32_t>(battle + 0xe30); k++)
            if (m.at<uint8_t>(battle + 0xe09 + static_cast<uint32_t>(k)) == empire) {
                found = true;
                m.at<uint8_t>(battle + 0xe1c + static_cast<uint32_t>(k)) |= bit;
            }
        if (found)
            return;
        const int n = m.at<int32_t>(battle + 0xe30);
        m.at<uint8_t>(battle + 0xe09 + static_cast<uint32_t>(n)) = static_cast<uint8_t>(empire);
        m.at<int32_t>(battle + 0xe30) = n + 1;
        m.at<uint8_t>(battle + 0xe1c + static_cast<uint32_t>(n)) |= bit;
    };
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = m.at<uint32_t>(battle + 0xc20) + static_cast<uint32_t>(k) * 600;
        if (m.at<uint8_t>(o) && m.at<uint32_t>(o + 0x14) != 0)
            mark(m.at<uint32_t>(o + 0x14), 1);
    }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc2c); k++) {
        const uint32_t f = m.at<uint32_t>(battle + 0xc24) + static_cast<uint32_t>(k) * 0xa8;
        if (m.at<uint8_t>(f) && m.at<uint32_t>(f + 0x70) != 0)
            mark(m.at<uint32_t>(f + 0x70), 2);
    }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc90); k++)
        if (m.at<uint32_t>(m.at<uint32_t>(battle + 0xc94) + static_cast<uint32_t>(k) * 0xa8 + 0x84) != 0)
            mark(m.at<uint32_t>(battle + 0xc8c), 4);
}

// Design_GetStoryColour (0x4b3240): a story design's colour (Story_GetDesignColor), else 0
uint32_t design_story_colour(Game& game, const uint8_t* design)
{
    auto& m = game.mem;
    const int32_t id = field<int32_t>(const_cast<uint8_t*>(design), 0x80);
    if (id == 0)
        return 0;
    const int n = m.at<int32_t>(0xba42cc);
    for (int k = 0; k < n; k++) {
        const uint32_t r = 0xb97a48 + static_cast<uint32_t>(k) * 0x10;
        if (m.at<int32_t>(r) == id)
            return m.at<uint32_t>(r + 4) << 16 | m.at<uint32_t>(r + 8) << 8 | m.at<uint32_t>(r + 0xc);
    }
    return 0;
}

int capped_class(Game& game, uint32_t entry)
{
    const int c = ship_class_index(game, game.mem.at<int32_t>(entry + 8), game.mem.at<int32_t>(entry + 4));
    return c < 8 ? (c > 3 ? 3 : c) : 0xb;
}

void swap_entries(Game& game, uint32_t a, uint32_t b)
{
    uint8_t t[0x1c];
    std::memcpy(t, game.mem.ptr(a, 0x1c), 0x1c);
    std::memcpy(game.mem.ptr(a, 0x1c), game.mem.ptr(b, 0x1c), 0x1c);
    std::memcpy(game.mem.ptr(b, 0x1c), t, 0x1c);
}

// a side's ship list sorted: by capped class, largest first (a selection sort), then
// within each class by design +0x48 + race group * 1000, smallest first, each pick
// the smallest above the last pick (so of equal keys only the first moves up).
void sort_side(Game& game, uint32_t list, int n)
{
    auto& m = game.mem;
    const auto E = [&](int k) { return list + static_cast<uint32_t>(k) * 0x1c; };
    for (int i = 0; i < n; i++) {
        int best = capped_class(game, E(i)), at = i;
        for (int j = i + 1; j < n; j++) {
            const int c = capped_class(game, E(j));
            if (best < c) {
                at = j;
                best = c;
            }
        }
        if (at != i && at < n)
            swap_entries(game, E(at), E(i));
    }
    for (int i = 0; i < n;) {
        const int cls = capped_class(game, E(i));
        int end = i;
        while (end < n && capped_class(game, E(end)) == cls)
            end++;
        int prev = 0;
        bool done = false;
        for (int k = i; k < end && !done; k++) {
            int low = 100000000, at = -1;
            for (int j = k; j < end; j++) {
                const uint32_t e = E(j);
                const int key = field<int32_t>(game.design(m.at<int32_t>(e + 8), m.at<int32_t>(e + 4)), 0x48) + m.at<int32_t>(e) * 1000;
                if (key < low && prev < key) {
                    low = key;
                    at = j;
                }
            }
            done = at == -1;
            if (!done && at != k && at < n)
                swap_entries(game, E(at), E(k));
            prev = low;
        }
        i = end;
    }
}

struct Wing {
    int design, empire, group, kind, fleet, count;
};

} // namespace

void space_battle_setup_forces(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    m.at<uint8_t>(battle + 0x1f7e) = 1;
    for (uint32_t e = 0; e < 19; e++) {
        const uint32_t p = battle + 0x5c + e * 0x6c;
        if (m.at<uint32_t>(p) != 0)
            m.free(m.at<uint32_t>(p));
        zero(game, p, 0xc);
        m.at<uint8_t>(battle + e * 0x6c) = 0;
        zero(game, battle + 0x1c + e * 0x6c, 0xc);
    }
    const int fleets_before = m.at<int32_t>(battle + 0x1420);
    m.at<int32_t>(battle + 0x1f78) = m.at<int32_t>(0x999f64); // g_Battle_TargetPlanetID
    m.at<int32_t>(battle + 0xc3c) = m.at<int32_t>(0x6d2c68);  // g_Player_EmpireID
    m.at<uint8_t>(battle + 0x2054) = m.at<uint8_t>(0x990ab0); // g_SpaceBattle_AttackOnPlanet
    const auto add_present = [&](uint8_t empire) {
        const int n = m.at<int32_t>(battle + 0xe30);
        int k = 0;
        while (k < n && m.at<uint8_t>(battle + 0xe09 + static_cast<uint32_t>(k)) != empire)
            k++;
        if (k == n) {
            m.at<uint8_t>(battle + 0xe09 + static_cast<uint32_t>(n)) = empire;
            m.at<int32_t>(battle + 0xe30) = n + 1;
        }
    };
    const int nfleets = m.at<int32_t>(0x98fd58);
    const auto fleet_id = [&](int k) { return static_cast<int>(m.at<int16_t>(0x98296e + static_cast<uint32_t>(k) * 6)); };
    std::vector<Wing> wings;
    for (int k = 0; k < m.at<int32_t>(0x98fd58); k++) {
        const int f = fleet_id(k);
        if (f == -1)
            continue;
        uint8_t* F = game.fleet(f);
        const uint8_t owner = F[0x15];
        add_present(owner);
        m.at<uint8_t>(battle + 0x50 + owner * 0x6cu) = m.at<uint8_t>(0x992d34 + owner) == 1 ? 0 : 1; // g_EmpireControllerType_Array
        const uint32_t rec = battle + 0xe80 + static_cast<uint32_t>(m.at<int32_t>(battle + 0x1420)) * 0x30;
        m.at<int32_t>(battle + 0x1420)++;
        uint32_t c = 0;
        do
            m.at<uint8_t>(rec + c) = F[c];
        while (F[c++] != 0);
        m.at<int32_t>(rec + 0x24) = field<int16_t>(F, 0x16);
        m.at<int32_t>(rec + 0x20) = f;
        m.at<int32_t>(rec + 0x1c) = 3;
        m.at<int32_t>(rec + 0x28) = field<int32_t>(F, 0x6c) + field<int32_t>(F, 0x70);
        m.at<int32_t>(rec + 0x2c) = field<int32_t>(F, 0x6c) + field<int32_t>(F, 0x70);
        m.at<int32_t>(rec + 0x18) = owner;
        for (int st = 1; st <= m.at<int32_t>(0x96df60); st++) { // the fleet's fighter (tank stack) designs
            const uint32_t S = 0x999fa0 + static_cast<uint32_t>(st) * 8;
            const int16_t d = m.at<int16_t>(S + 2);
            if (d == 0x7fff)
                continue;
            if (m.at<int16_t>(S) != f) // (another fleet's stack: its design is not read)
                continue;
            const uint8_t* D = game.design(owner, d);
            if (!D[0x36])
                continue;
            std::size_t w = 0;
            while (w < wings.size() && !(m.at<int16_t>(S) == wings[w].fleet && d == wings[w].design))
                w++;
            if (w == wings.size())
                wings.push_back({d, owner, field<int16_t>(const_cast<uint8_t*>(D), 0x40), field<int32_t>(const_cast<uint8_t*>(D), 0x44),
                                 m.at<int16_t>(S), m.at<int32_t>(S + 4)});
            else
                wings[w].count += m.at<int32_t>(S + 4);
        }
    }
    (void)nfleets;
    const int P = m.at<int32_t>(battle + 0x1f78);
    if (P == 0) {
        m.at<int32_t>(battle + 0xc8c) = -1;
    } else {
        m.at<int32_t>(battle + 0xc8c) = g::Planet_Owner(m, P);
        if (g::Planet_BuildingSlotsUsed(m, P) > 0) {
            for (int i = 1; i <= g::Planet_BuildingSlotsUsed(m, m.at<int32_t>(battle + 0x1f78)); i++) {
                const auto& b = game.buildings[static_cast<std::size_t>(m.at<int32_t>(battle + 0x1f78))].at(static_cast<std::size_t>(i));
                const uint8_t kind = m.at<uint8_t>(0x6a2288 + b.type() * 0x24u); // g_BuildingTypeData
                if (((kind > 0x70 && kind < 0x75) || (kind > 0x78 && kind < 0x7c)) && b.get<int16_t>(8) == 0 && (b.raw[0x19] & 1))
                    space_battle_add_orbital(game, battle, kind, 1, 0, static_cast<uint32_t>(i));
            }
        }
        int orbit = g::Planet_OrbitCount(m, m.at<int32_t>(battle + 0x1f78));
        if (orbit > 8)
            orbit = 8;
        for (int k = 1; k < orbit + 1; k++) { // the satellites and stations in orbit
            const uint32_t sr = battle + static_cast<uint32_t>(m.at<int32_t>(battle + 0xc8c)) * 0x6c;
            const uint32_t list = m.realloc(m.at<uint32_t>(sr + 0x5c), static_cast<uint32_t>(m.at<int32_t>(sr + 0x60) + 1) * 0x1c);
            m.at<uint32_t>(sr + 0x5c) = list;
            const uint32_t e = list + static_cast<uint32_t>(m.at<int32_t>(sr + 0x60)) * 0x1c;
            const int owner = m.at<int32_t>(battle + 0xc8c);
            m.at<int32_t>(e + 0x18) = -1;
            m.at<int32_t>(e) = owner;
            m.at<int32_t>(e + 8) = owner;
            m.at<int32_t>(e + 0xc) = -k;
            m.at<int32_t>(e + 0x10) = 0;
            m.at<int32_t>(e + 4) = m.at<int16_t>(g::kPlanetRecords + static_cast<uint32_t>(m.at<int32_t>(battle + 0x1f78)) * g::kPlanetRecordSize + 0xfe +
                                                 static_cast<uint32_t>(k) * 2); // g_Planet_OrbitUnits
            m.at<int32_t>(e + 0x14) = -1;
            m.at<int32_t>(sr + 0x60)++;
        }
        add_present(static_cast<uint8_t>(m.at<int32_t>(battle + 0xc8c)));
    }
    for (int k = 0; k < m.at<int32_t>(0x98fd58); k++) {
        const int f = fleet_id(k);
        if (f == -1)
            continue;
        const uint8_t owner = game.fleet(f)[0x15];
        const uint32_t sr = battle + owner * 0x6cu;
        for (int u = 1; u <= m.at<int32_t>(0x990004); u++) { // g_FleetUnitCount
            uint8_t* U = game.fleet_unit(u);
            if (field<int16_t>(U, 0) != f || field<int16_t>(U, 2) == 0x7fff)
                continue;
            const int d = field<int16_t>(U, 2);
            const uint32_t colour = design_story_colour(game, game.design(owner, d));
            const uint32_t list = m.realloc(m.at<uint32_t>(sr + 0x5c), static_cast<uint32_t>(m.at<int32_t>(sr + 0x60) + 1) * 0x1c);
            m.at<uint32_t>(sr + 0x5c) = list;
            const uint32_t e = list + static_cast<uint32_t>(m.at<int32_t>(sr + 0x60)) * 0x1c;
            m.at<int32_t>(e + 0x18) = U[4];
            m.at<int32_t>(e + 8) = owner;
            m.at<int32_t>(e + 4) = d;
            m.at<int32_t>(e) = field<int16_t>(game.design(owner, d), 0x40);
            m.at<int32_t>(e + 0xc) = u;
            m.at<uint32_t>(e + 0x10) = colour;
            m.at<int32_t>(e + 0x14) = -1;
            m.at<int32_t>(sr + 0x60)++;
        }
        if (m.at<int32_t>(sr + 0x60) != 0)
            sort_side(game, m.at<uint32_t>(sr + 0x5c), m.at<int32_t>(sr + 0x60));
    }
    if (fleets_before == 0) {
        const int f = fleet_id(0);
        m.at<int32_t>(battle + 0x1fc4) = 0;
        m.at<uint32_t>(battle + 0x1fc8) = field<uint32_t>(game.fleet(f), 0x30);
        m.at<uint32_t>(battle + 0x1fcc) = field<uint32_t>(game.fleet(f), 0x34);
        if (m.at<uint8_t>(0xad2554) && m.at<uint8_t>(battle + 0x2dc0))
            throw std::logic_error("SpaceBattle_SetupForces: the debug asteroid field (SpaceBattle_SetObjectCell) is not ported");
    }
    int sides = 0;
    for (int e = 0; e < 19; e++) {
        const uint32_t sr = battle + static_cast<uint32_t>(e) * 0x6c;
        if (m.at<int32_t>(sr + 0x60) == 0)
            continue;
        m.at<int32_t>(kFormationCount) = 0;
        m.at<uint32_t>(kFormationSlots) = 0;
        const bool small = m.at<int32_t>(sr + 0x60) <= 5;
        load_formation(game, small ? "felallas0" : "felallas1");
        if (e == m.at<int32_t>(battle + 0xc3c)) {
            m.at<int32_t>(battle + 0x2dd8) = small ? -1 : 0;
            m.at<int32_t>(battle + 0x2ddc) = small ? -1 : 0;
        }
        space_battle_deploy_side(game, battle, e);
        free_formation(game);
        if (m.at<int32_t>(sr + 0x64) == 0)
            sides++;
    }
    for (const Wing& w : wings)
        m.at<int32_t>(battle + 0x64 + static_cast<uint32_t>(w.empire) * 0x6c) += w.count;
    for (int e = 0; e < 19; e++) { // the sides' centres
        const uint32_t c = battle + 0x1c + static_cast<uint32_t>(e) * 0x6c;
        if (m.at<int32_t>(c + 0x44) == 0 && m.at<int32_t>(c + 0x48) == 0)
            continue;
        static const float at[4][3] = {{0, 0, -50}, {0, 0, 50}, {0, -50, 0}, {0, 50, 0}};
        if (sides >= 0 && sides <= 3)
            for (uint32_t a = 0; a < 3; a++)
                m.at<float>(c + a * 4) = at[sides][a];
        sides++;
    }
    float share = 1.0f;
    int total = 0;
    for (const Wing& w : wings)
        total += w.count;
    if (!wings.empty() && total != 0) {
        share = f32(60.0 / static_cast<float>(total));
        if (share > 1.0f)
            share = 1.0f;
    }
    for (const Wing& w : wings) {
        int n = ftol(static_cast<double>(static_cast<float>(w.count)) * share);
        if (n == 0)
            n = 1;
        if (w.count != 0)
            space_battle_add_fighters(game, battle, static_cast<uint32_t>(w.group), w.kind - 1, w.empire, static_cast<uint32_t>(w.fleet),
                                      w.design, w.count, n);
    }
    const int player_ships = m.at<int32_t>(battle + 0x60 + static_cast<uint32_t>(m.at<int32_t>(battle + 0xc3c)) * 0x6c);
    m.at<uint8_t>(battle + 0x2dd5) = player_ships > 5 && !m.at<uint8_t>(0x99c582) ? 1 : 0;
    m.at<uint8_t>(battle + 0x2dd6) = 0;
    if (!m.at<uint8_t>(battle + 0x1f7c)) {
        zero(game, battle + 0x1568, 0xc);
        reset_battle_state(game, battle);
        return;
    }
    throw std::logic_error("SpaceBattle_FreeScene / SpaceBattle_SetupScene are not ported");
}

int space_battle_init(Game& game)
{
    auto& m = game.mem;
    // a battle already running with one of these fleets takes them in
    int slot = 10;
    for (int b = 0; b < 10; b++) {
        const uint32_t r = 0xa9e6c8 + static_cast<uint32_t>(b) * 0x2dec;
        if (!m.at<uint8_t>(r + 0x1f7e) || slot != 10)
            continue;
        for (int i = 0; i < m.at<int32_t>(r + 0x1420); i++) {
            const int f = m.at<int32_t>(r + 0xea0 + static_cast<uint32_t>(i) * 0x30);
            for (int k = 0; k < m.at<int32_t>(0x98fd58); k++)
                if (m.at<int16_t>(0x98296e + static_cast<uint32_t>(k) * 6) == f) {
                    m.at<int16_t>(0x98296e + static_cast<uint32_t>(k) * 6) = -1;
                    slot = b;
                }
        }
    }
    int result = slot;
    if (slot == 10) {
        int b = 0;
        while (b < 10 && m.at<uint8_t>(0xa9e6c8 + static_cast<uint32_t>(b) * 0x2dec + 0x1f7e))
            b++;
        if (b == 10)
            return -1;
        m.at<uint32_t>(0x6f1490) = 0xa9e6c8 + static_cast<uint32_t>(b) * 0x2dec;
        m.at<int32_t>(0xabb210) = b;
        space_battle_clear_slot(game, m.at<uint32_t>(0x6f1490));
        result = b;
    } else {
        m.at<uint32_t>(0x6f1490) = 0xa9e6c8 + static_cast<uint32_t>(slot) * 0x2dec;
        m.at<int32_t>(0xabb210) = slot;
    }
    const uint32_t battle = m.at<uint32_t>(0x6f1490);
    space_battle_setup_forces(game, battle);
    // the relations: everybody against everybody, except the player and the empires on
    // the player's side. Each row is refilled in turn, so the player's own row loses
    // the zeros it got from the lower-numbered empires.
    for (uint32_t e = 1; e <= 18; e++) {
        for (uint32_t j = 1; j <= 18; j++)
            m.at<uint8_t>(battle + 0xca0 + e * 19 + j) = 1;
        m.at<uint8_t>(battle + 0xca0 + e * 20) = 0;
        if (!m.at<uint8_t>(0x99c582)) {
            const uint32_t player = static_cast<uint32_t>(m.at<int32_t>(0x6d2c68));
            if (m.at<int32_t>(0xba42dc + (e - 1) * 4) == 1) { // g_IsSpaceBattlePlayerInvolved
                m.at<uint8_t>(battle + 0xca0 + player * 19 + e) = 0;
                m.at<uint8_t>(battle + 0xca0 + e * 19 + player) = 0;
            }
            const int t = m.at<int32_t>(0xba4370); // g_IsTutorialSpaceBattle
            if (t != 0) {
                m.at<uint8_t>(battle + 0xca0 + static_cast<uint32_t>(t) * 19 + 9) = 0;
                m.at<uint8_t>(battle + 0xca0 + 9 * 19 + static_cast<uint32_t>(t)) = 0;
            }
        }
        m.at<int32_t>(battle + 0xe38 + (e - 1) * 4) = m.at<int32_t>(0xba4328 + (e - 1) * 4); // g_IsSpaceBattleEmpireInvolved
    }
    return result;
}

namespace {

uint32_t object_at(Game& game, uint32_t battle, int k)
{
    return game.mem.at<uint32_t>(battle + 0xc20) + static_cast<uint32_t>(k) * 600;
}

// Vector3DistanceSquared (0x591240)(a, b): the float differences, dz*dz + dy*dy +
// dx*dx at 53-bit precision, returned unrounded.
double vec3_distance_sq(const float* a, const float* b)
{
    const float d0 = b[0] - a[0], d1 = b[1] - a[1], d2 = b[2] - a[2];
    return static_cast<double>(d2) * d2 + static_cast<double>(d1) * d1 + static_cast<double>(d0) * d0;
}

// a clamp of a destination into the battle's box, less two cells at each side
float clamp_axis(Game& game, uint32_t battle, float v, uint32_t size, uint32_t lo, uint32_t hi)
{
    auto& m = game.mem;
    const float two = f32(static_cast<double>(m.at<float>(battle + size)) + m.at<float>(battle + size));
    const float a = f32(static_cast<double>(two) + m.at<float>(battle + lo));
    if (v < a)
        v = a;
    const float b = f32(static_cast<double>(m.at<float>(battle + hi)) - two);
    if (b < v)
        v = b;
    return v;
}

// SpaceBattleAI_FormGroups's three float sums start from stack words the function
// never sets (0x584ef5): on a later call in the same pass they hold the previous
// call's sums. The first call's are taken as 0 here (what the original's stack held
// there is not known).
struct FormGroupsStack {
    uint32_t s14 = 0, s1c = 0, s20 = 0;
} g_form_stack;

float bits_f(uint32_t v)
{
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}
uint32_t f_bits(float f)
{
    uint32_t v;
    std::memcpy(&v, &f, 4);
    return v;
}

// SpaceBattleAI_FormGroups (0x584e40)(side, groups), thiscall on the battle: the side's
// ships dealt into (count - 1) / groups + 1 groups (+0x6c side +4 count, +8 list of
// 0x1c-byte groups: count, state, centre, -, members), starting from the ship farthest
// from the side's centre and taking each time the ship nearest to the running centre.
// The running centre's sums never restart (see FormGroupsStack).
void ai_form_groups(Game& game, uint32_t battle, int side, int per)
{
    auto& m = game.mem;
    auto& st = g_form_stack;
    const uint32_t sr = battle + static_cast<uint32_t>(side) * 0x6c;
    m.at<int32_t>(sr + 4) = 0;
    std::vector<int> list;
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        if (m.at<uint8_t>(o) && m.at<int32_t>(o + 0x14) == side)
            list.push_back(k);
    }
    int n = static_cast<int>(list.size());
    if (n == 0)
        return;
    const int groups = (n - 1) / per + 1;
    if (groups == 0)
        return;
    const auto pos = [&](int k) { return &m.at<float>(object_at(game, battle, k) + 0x44); };
    for (int k : list) {
        st.s1c = f_bits(f32(static_cast<double>(bits_f(st.s1c)) + pos(k)[0]));
        st.s20 = f_bits(f32(static_cast<double>(bits_f(st.s20)) + pos(k)[1]));
        st.s14 = f_bits(f32(static_cast<double>(bits_f(st.s14)) + pos(k)[2]));
    }
    const float cnt = static_cast<float>(n);
    float c[4] = {f32(static_cast<double>(bits_f(st.s1c)) / cnt), f32(static_cast<double>(bits_f(st.s20)) / cnt),
                  f32(static_cast<double>(bits_f(st.s14)) / cnt), 0.0f};
    st.s14 = 0; // the farthest ship's index
    int best = ftol(vec3_distance_sq(c, pos(list[0])));
    for (int i = 1; i < n; i++) {
        const int d = ftol(vec3_distance_sq(c, pos(list[static_cast<std::size_t>(i)])));
        if (best < d) {
            best = d;
            st.s14 = static_cast<uint32_t>(i);
        }
    }
    std::memcpy(c, pos(list[st.s14]), 16);
    int g = 0, cur = 0;
    uint32_t arr = m.at<uint32_t>(sr + 8);
    while (n != 0) {
        if (g == 0) {
            cur = m.at<int32_t>(sr + 4);
            m.at<int32_t>(sr + 4) = cur + 1;
            arr = m.realloc(m.at<uint32_t>(sr + 8), static_cast<uint32_t>(cur + 1) * 0x1c);
            m.at<uint32_t>(sr + 8) = arr;
            zero(game, arr + static_cast<uint32_t>(cur) * 0x1c, 0x1c);
        }
        int pick = 0;
        int low = ftol(vec3_distance_sq(c, pos(list[0])));
        for (int i = 1; i < n; i++) {
            const int d = ftol(vec3_distance_sq(c, pos(list[static_cast<std::size_t>(i)])));
            if (d < low) {
                pick = i;
                low = d;
            }
        }
        const uint32_t e = arr + static_cast<uint32_t>(cur) * 0x1c;
        const uint32_t members = m.realloc(m.at<uint32_t>(e + 0x18), static_cast<uint32_t>(m.at<int32_t>(e)) * 4 + 4);
        m.at<uint32_t>(e + 0x18) = members;
        m.at<int32_t>(members + static_cast<uint32_t>(m.at<int32_t>(e)) * 4) = list[static_cast<std::size_t>(pick)];
        const int count = ++m.at<int32_t>(e);
        if (++g >= groups)
            g = 0;
        if (count != 0) {
            for (int i = 0; i < count; i++) {
                const float* p = pos(m.at<int32_t>(members + static_cast<uint32_t>(i) * 4));
                st.s14 = f_bits(f32(static_cast<double>(bits_f(st.s14)) + p[0]));
                st.s20 = f_bits(f32(static_cast<double>(bits_f(st.s20)) + p[1]));
                st.s1c = f_bits(f32(static_cast<double>(bits_f(st.s1c)) + p[2]));
            }
            const float fc = static_cast<float>(count);
            c[0] = f32(static_cast<double>(bits_f(st.s14)) / fc);
            c[1] = f32(static_cast<double>(bits_f(st.s20)) / fc);
            c[2] = f32(static_cast<double>(bits_f(st.s1c)) / fc);
        }
        list.erase(list.begin() + pick);
        n--;
    }
}

void process_retreat(Game& game, uint32_t battle, int empire); // below

// SpaceBattleAI_CheckRetreat (0x585860)(battle): a side (+0x1424) with more than two
// ships retreats when its strength (+0x54) is below 0.6 of its start (+0x58) and below
// half its enemies'; then its ships forget their targets (+0x1bc = -1).
void ai_check_retreat(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    const bool net = m.at<uint8_t>(0x99c582) != 0;
    const int side = m.at<int32_t>(battle + 0x1424);
    const bool tactics = side == m.at<int32_t>(battle + 0xc3c) || m.at<int32_t>(0xba142c) == 0; // g_StoryBattle_NoEnemyTactics
    if (!net && !(tactics && !m.at<uint8_t>(0xbc806c) && !m.at<uint8_t>(0xbc8198)))
        return;
    const int strength = m.at<int32_t>(battle + 0x54 + static_cast<uint32_t>(side) * 0x6c);
    int ships = 0;
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        if (m.at<uint8_t>(o) && m.at<int32_t>(o + 0x14) == side)
            ships++;
    }
    if (m.at<int32_t>(battle + 0xc28) <= 0 || ships <= 2)
        return;
    int enemies = 0;
    const uint32_t rel = m.at<uint32_t>(battle + 0x1428);
    for (uint32_t e = 0; e < 19; e++)
        if (m.at<uint8_t>(rel + e) == 1)
            enemies += m.at<int32_t>(battle + 0x54 + e * 0x6c);
    if (static_cast<double>(strength) < static_cast<double>(m.at<int32_t>(battle + static_cast<uint32_t>(side) * 0x6c + 0x58)) * 0.6 &&
        strength * 2 < enemies)
        process_retreat(game, battle, side);
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        if (m.at<uint8_t>(o) && m.at<int32_t>(o + 0x14) == m.at<int32_t>(battle + 0x1424))
            m.at<int32_t>(o + 0x1bc) = -1;
    }
}

// SpaceBattleAI_GetGroupCentre (0x585210)(group, out): the mean position of the
// group's live ships, zeros without any.
void ai_group_centre(Game& game, uint32_t battle, uint32_t group, float* out)
{
    auto& m = game.mem;
    float s[3] = {0, 0, 0};
    int n = 0;
    for (int i = 0; i < m.at<int32_t>(group); i++) {
        const uint32_t o = object_at(game, battle, m.at<int32_t>(m.at<uint32_t>(group + 0x18) + static_cast<uint32_t>(i) * 4));
        if (!m.at<uint8_t>(o))
            continue;
        for (uint32_t a = 0; a < 3; a++)
            s[a] = f32(static_cast<double>(s[a]) + m.at<float>(o + 0x44 + a * 4));
        n++;
    }
    if (n == 0) {
        out[0] = out[1] = out[2] = 0.0f;
        return;
    }
    const float c = static_cast<float>(n);
    for (int a = 0; a < 3; a++)
        out[a] = f32(static_cast<double>(s[a]) / c);
}

// SpaceBattleAI_PickNearestTarget (0x584480)(ship, candidates, n): the candidate with
// the smallest ftol(distance) (at least the ship's shortest range) plus the ship's own
// damage share (the bug in bugs.md: the same for every candidate). -1 for none.
int ai_pick_nearest_target(Game& game, uint32_t battle, uint32_t ship, const std::vector<int>& cands)
{
    auto& m = game.mem;
    if (cands.empty())
        return -1;
    const float* p = &m.at<float>(ship + 0x44);
    const auto dist = [&](int k) {
        int d = ftol(vec3_distance(p, &m.at<float>(object_at(game, battle, k) + 0x44)));
        if (static_cast<float>(d) < m.at<float>(ship + 0x168))
            d = ftol(m.at<float>(ship + 0x168));
        return d;
    };
    const int pen = m.at<int32_t>(ship + 0x1c) == 0 ? 1 : mul32(m.at<int32_t>(ship + 0x18), 100) / m.at<int32_t>(ship + 0x1c);
    int best = dist(cands[0]) + pen, at = 0;
    for (std::size_t i = 1; i < cands.size(); i++) {
        const int d = dist(cands[i]) + pen;
        if (d < best) {
            best = d;
            at = static_cast<int>(i);
        }
    }
    return at;
}

// SpaceBattle_OrderShipAttack (0x579500)(ship, target), thiscall on the battle: for a
// ship with weapons (+0x168), the target's position clamped into the box and snapped to
// its cell as the destination, +0x154 the target, +0x15c = 3.
void order_ship_attack(Game& game, uint32_t battle, int ship, int target)
{
    auto& m = game.mem;
    if (target == -1)
        return;
    const uint32_t o = object_at(game, battle, ship);
    if (m.at<int32_t>(o + 0x1c0) != 0 || m.at<float>(o + 0x168) == 0.0f)
        return;
    const uint32_t t = object_at(game, battle, target);
    std::memcpy(m.ptr(o + 0x64, 16), m.ptr(t + 0x44, 16), 16);
    m.at<float>(o + 0x68) = clamp_axis(game, battle, m.at<float>(o + 0x68), 0x804, 0x81c, 0x820);
    m.at<float>(o + 0x6c) = clamp_axis(game, battle, m.at<float>(o + 0x6c), 0x808, 0x824, 0x828);
    m.at<float>(o + 0x64) = clamp_axis(game, battle, m.at<float>(o + 0x64), 0x80c, 0x82c, 0x830);
    const float sx = m.at<float>(battle + 0x804), sy = m.at<float>(battle + 0x808), sz = m.at<float>(battle + 0x80c);
    m.at<int32_t>(o + 0x74) = pos_to_cell(game, m.at<float>(o + 0x68), sx, kGridW);
    m.at<int32_t>(o + 0x78) = pos_to_cell(game, m.at<float>(o + 0x6c), sy, kGridH);
    m.at<int32_t>(o + 0x7c) = pos_to_cell(game, m.at<float>(o + 0x64), sz, kGridD);
    m.at<float>(o + 0x174) = -1.0f;
    m.at<int32_t>(o + 0x15c) = 3;
    m.at<float>(o + 0x68) = cell_to_pos(game, m.at<int32_t>(o + 0x74), kGridW, sx);
    m.at<float>(o + 0x6c) = cell_to_pos(game, m.at<int32_t>(o + 0x78), kGridH, sy);
    m.at<uint32_t>(o + 0x154) = t;
    m.at<int32_t>(o + 0x158) = 1;
    m.at<float>(o + 0x64) = cell_to_pos(game, m.at<int32_t>(o + 0x7c), kGridD, sz);
    m.at<uint8_t>(o + 0x180) = 1;
    zero(game, o + 0x130, 0xc);
    m.at<int32_t>(o + 0x140) = -1000;
}

// SpaceBattleAI_MoveGroups (0x5853b0)(battle): for the side +0x1424, each new group
// (state 0) is sent out from the side's mean group centre (twice the offset; when the
// squared distance is below 9 at distance 3, above 100 at distance 10), then turns to
// attacking (state 1): each idle member (+0x15c == 0) attacks the nearest enemy.
void ai_move_groups(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    const int side = m.at<int32_t>(battle + 0x1424);
    const uint32_t sr = battle + static_cast<uint32_t>(side) * 0x6c;
    const uint32_t arr = m.at<uint32_t>(sr + 8);
    float mean[3] = {0, 0, 0};
    int nonempty = 0;
    for (int g = 0; g < m.at<int32_t>(sr + 4); g++) {
        const uint32_t e = arr + static_cast<uint32_t>(g) * 0x1c;
        if (m.at<int32_t>(e) == 0)
            continue;
        ai_group_centre(game, battle, e, &m.at<float>(e + 8));
        for (uint32_t a = 0; a < 3; a++)
            mean[a] = f32(static_cast<double>(mean[a]) + m.at<float>(e + 8 + a * 4));
        nonempty++;
    }
    if (nonempty != 0) {
        const float c = static_cast<float>(nonempty);
        for (int a = 0; a < 3; a++)
            mean[a] = f32(static_cast<double>(mean[a]) / c);
    }
    // (SpaceBattleAI_GetHostileCentre's result is not used)
    for (int g = 0; g < m.at<int32_t>(sr + 4); g++) {
        const uint32_t e = arr + static_cast<uint32_t>(g) * 0x1c;
        const int count = m.at<int32_t>(e);
        if (count == 0)
            continue;
        const float* centre = &m.at<float>(e + 8);
        if (m.at<int32_t>(e + 4) == 0) {
            for (int i = 0; i < m.at<int32_t>(e); i++) {
                float d[3];
                for (int a = 0; a < 3; a++)
                    d[a] = f32(static_cast<double>(centre[a]) - mean[a]);
                const float d2 = f32(vec3_distance_sq(mean, centre));
                for (int a = 0; a < 3; a++)
                    d[a] = f32(static_cast<double>(d[a]) + d[a]);
                if (d2 == 0.0f) {
                    d[0] = d[1] = d[2] = 0.0f;
                } else if (d2 < 9.0f) {
                    vector_normalize(d);
                    for (int a = 0; a < 3; a++)
                        d[a] = f32(3.0 * d[a]);
                } else if (d2 > 100.0f) {
                    vector_normalize(d);
                    for (int a = 0; a < 3; a++)
                        d[a] = f32(10.0 * d[a]);
                }
                for (int a = 0; a < 3; a++)
                    d[a] = f32(static_cast<double>(d[a]) + centre[a]);
                const int ship = m.at<int32_t>(m.at<uint32_t>(e + 0x18) + static_cast<uint32_t>(i) * 4);
                const uint32_t o = object_at(game, battle, ship);
                if (m.at<uint8_t>(o) && m.at<int32_t>(o + 0x15c) == 0) {
                    const float x = clamp_axis(game, battle, d[1], 0x804, 0x81c, 0x820);
                    const float y = clamp_axis(game, battle, d[2], 0x808, 0x824, 0x828);
                    const float z = clamp_axis(game, battle, d[0], 0x80c, 0x82c, 0x830);
                    space_battle_order_move(game, battle, z, x, y, ship);
                }
            }
            m.at<int32_t>(e + 4) = 1;
        } else if (m.at<int32_t>(e + 4) == 1) {
            for (int i = 0; i < m.at<int32_t>(e); i++) {
                const int ship = m.at<int32_t>(m.at<uint32_t>(e + 0x18) + static_cast<uint32_t>(i) * 4);
                const uint32_t o = object_at(game, battle, ship);
                if (!m.at<uint8_t>(o) || m.at<int32_t>(o + 0x15c) != 0)
                    continue;
                std::vector<int> cands;
                const uint32_t rel = m.at<uint32_t>(battle + 0x1428);
                for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
                    const uint32_t q = object_at(game, battle, k);
                    if (m.at<int32_t>(q + 0x14) != 0 && !m.at<uint8_t>(q + 0x1d7) && m.at<uint8_t>(q) &&
                        m.at<uint8_t>(rel + static_cast<uint32_t>(m.at<int32_t>(q + 0x14))) == 1)
                        cands.push_back(k);
                }
                const int at = ai_pick_nearest_target(game, battle, o, cands);
                if (at > -1 && cands[static_cast<std::size_t>(at)] > -1)
                    order_ship_attack(game, battle, ship, cands[static_cast<std::size_t>(at)]);
            }
        }
    }
}

} // namespace

namespace {

// x87 compares (fcomp, fnstsw): an unordered compare (a NaN) sets C0, C2 and C3, so
// "a != b" (test ah,0x40; jne skip) treats a NaN as equal, and "a < b" (test ah,1;
// je skip) treats it as below.
bool x87_ne(double a, double b) { return a != b && !std::isnan(a) && !std::isnan(b); }
bool x87_lt(double a, double b) { return !(a >= b); }

// Vector3_MagnitudeSquared (0x4033f0): x*x + y*y + z*z, unrounded
double magnitude_sq(const float* v) { return d(v[0]) * v[0] + d(v[1]) * v[1] + d(v[2]) * v[2]; }

// Vector3_Magnitude (0x401640): sqrt(x*x + y*y + z*z) to a float
float magnitude(const float* v) { return f32(std::sqrt(magnitude_sq(v))); }



// Vector3_CrossProduct (0x4027a0)(a, b, out): a x b
void cross(const float* a, const float* b, float* out)
{
    const float o0 = f32(d(b[2]) * a[1] - d(a[2]) * b[1]);
    const float o1 = f32(d(a[2]) * b[0] - d(a[0]) * b[2]);
    const float o2 = f32(d(a[0]) * b[1] - d(b[0]) * a[1]);
    out[0] = o0;
    out[1] = o1;
    out[2] = o2;
}

// Matrix3x3_TransformVector (0x401690)(v, out, m)
void transform(const float* v, float* out, const float* m)
{
    const float o0 = f32(d(m[1]) * v[1] + d(m[2]) * v[2] + d(v[0]) * m[0]);
    const float o1 = f32(d(m[3]) * v[0] + d(m[4]) * v[1] + d(m[5]) * v[2]);
    const float o2 = f32(d(m[6]) * v[0] + d(m[7]) * v[1] + d(m[8]) * v[2]);
    out[0] = o0;
    out[1] = o1;
    out[2] = o2;
}




// SpaceBattle_PlaceObjectModel (0x570cf0)(object), thiscall on the battle. Without a
// scene (+0x1f7c) the model calls drop out and what is left is the object's turn: a
// live object that has stopped (+0xb4 within 0.1 of its position, speed +0x108 zero)
// turns its heading (+0x110) toward its target, the ship attacking it (+0x190) or the
// ship it fires at (+0x198), or along its own heading's y, z, by at most a quarter of the angle
// (at most 0.1); the half-way vector goes to +0x120. A ship then rebuilds its rotation
// matrix (+0xe4) from the heading and its euler angles (+0x234) and banks it by its
// speed and turn rate (+0x160).
// The +0x120 vector's fourth word (+0x12c) is written from a stack word the function
// never sets; the port leaves it.
void place_object_model(Game& game, uint32_t battle, int k)
{
    auto& m = game.mem;
    const uint32_t o = object_at(game, battle, k);
    if (!m.at<uint8_t>(o))
        return;
    float* pos = &m.at<float>(o + 0x44);
    float* heading = &m.at<float>(o + 0x110);
    const uint32_t tmpl = m.at<uint32_t>(o + 0x214);
    float t[3];
    subtract(pos, &m.at<float>(o + 0xb4), t);
    bool turn = f32(magnitude_sq(t)) < 0.010000000000000002 && m.at<float>(o + 0x108) == 0.0f && m.at<float>(tmpl + 0x24) != 0.0f;
    float target[3] = {0, 0, 0};
    if (turn) {
        const auto live = [&](uint32_t q) { return q != 0 && m.at<uint8_t>(q) && !m.at<uint8_t>(q + 0x1d7); };
        const uint32_t tgt = m.at<uint32_t>(o + 0x154), lead = m.at<uint32_t>(o + 0x190);
        if (m.at<int32_t>(o + 0x15c) == 3 && m.at<int32_t>(o + 0x158) == 1 && live(tgt)) {
            std::memcpy(target, m.ptr(tgt + 0x44, 12), 12);
        } else if (live(lead)) {
            std::memcpy(target, m.ptr(lead + 0x44, 12), 12);
        } else if (m.at<int32_t>(o + 0x198) == -1) {
            float h[3] = {heading[0], heading[1], heading[2]};
            if (std::fabs(d(h[0])) <= 0.01) {
                turn = false;
            } else {
                h[0] = 0.0f;
                if (vector_normalize(h) == 0.0f) {
                    target[0] = 0.0f;
                    target[1] = 1.0f;
                    target[2] = 0.0f;
                } else {
                    for (int a = 0; a < 3; a++)
                        target[a] = h[a] + pos[a];
                }
            }
        } else {
            const uint32_t q = object_at(game, battle, m.at<int32_t>(o + 0x198));
            if (!m.at<uint8_t>(q) || m.at<uint8_t>(q + 0x1d7))
                turn = false;
            else
                std::memcpy(target, m.ptr(q + 0x44, 12), 12);
        }
    }
    if (turn) {
        float h[3] = {heading[0], heading[1], heading[2]};
        float dir[3];
        subtract(pos, target, dir);
        bool close = false;
        if (magnitude(dir) < 0.1) {
            std::memcpy(dir, h, sizeof h);
            close = true;
        }
        vector_normalize(dir);
        vector_normalize(h);
        float mid[3];
        for (int a = 0; a < 3; a++)
            mid[a] = f32((d(h[a]) + dir[a]) / 2.0);
        vector_normalize(mid);
        std::memcpy(m.ptr(o + 0x120, 12), mid, 12);
        const float angle = vector_angle(dir, h);
        if (angle > 0.01 && !close) {
            float axis[3];
            cross(h, dir, axis);
            if (d(axis[2]) * axis[2] + d(axis[1]) * axis[1] + d(axis[0]) * axis[0] <= 0.0)
                axis[0] = 1.0f;
            vector_normalize(axis);
            const float q = f32(d(angle) / 4.0);
            float lim = 0.1f;
            if (q < 0.1f)
                lim = q;
            const float step = angle > lim ? lim : angle;
            float r[9];
            rotation_matrix(axis, step, r);
            transform(h, heading, r);
            vector_normalize(heading);
        }
    }
    if (m.at<int32_t>(o + 0x14) == 0)
        return;
    const float spin = f32(d(m.at<float>(o + 0x160)) * m.at<float>(o + 0x108) * 20.0 * 2.5);
    float* rot = &m.at<float>(o + 0xe4);
    const float f[3] = {heading[0], heading[1], heading[2]};
    float up[3] = {-rot[2], -rot[5], -rot[8]};
    float v[9], e[9];
    view_matrix(f, up, v);
    rotation_from_euler(f32(d(m.at<float>(o + 0x234)) + 1.57075), f32(d(m.at<float>(o + 0x238)) + 1.57075), m.at<float>(o + 0x23c), e);
    mat_mul(e, v, rot);
    if (!(std::fabs(d(rot[0])) >= 0.01 || std::fabs(d(spin)) >= 0.01) || m.at<float>(tmpl + 0x24) == 0.0f)
        return;
    up[0] = 1.0f;
    up[1] = 0.0f;
    up[2] = 0.0f;
    view_matrix(f, up, v);
    float half_pi;
    {
        const uint32_t bits = 0x3fc90e56;
        std::memcpy(&half_pi, &bits, 4);
    }
    rotation_from_euler(half_pi, half_pi, 0.0f, e);
    float w[9];
    mat_mul(e, v, w);
    if (std::fabs(d(spin)) >= 0.01) {
        const float g[3] = {rot[2], rot[5], rot[8]};
        float axis[3];
        cross(&m.at<float>(o + 0x120), g, axis);
        vector_normalize(axis);
        float r[9], copy[9];
        rotation_matrix(axis, -spin, r);
        std::memcpy(copy, w, sizeof w);
        mat_mul(copy, r, w);
    }
    const float p[3] = {w[0], w[3], w[6]};
    const float q[3] = {rot[0], rot[3], rot[6]};
    float ang = vector_angle(p, q);
    if (!(ang > 0.01))
        return;
    float axis[3];
    cross(p, q, axis);
    if (d(axis[2]) * axis[2] + d(axis[1]) * axis[1] + d(axis[0]) * axis[0] <= 0.0)
        axis[0] = 1.0f;
    vector_normalize(axis);
    const float sixth = f32(d(ang) / 6.0);
    float lim = 0.05f;
    if (sixth < 0.05f)
        lim = sixth;
    if (ang > lim)
        ang = lim;
    float r[9], copy[9];
    rotation_matrix(axis, -ang, r);
    std::memcpy(copy, rot, sizeof copy);
    mat_mul(copy, r, rot);
}

// SpaceBattle_SelectAllOwn (0x5876d0)(battle): every object and structure unselected
// (+0x181, +0x89), then the player's live ships that are not retreating selected and,
// when the planet is the player's, all its structures; the counts +0x15ac (all),
// +0x15b0 (ships), +0x15b4 (structures), +0x15c0 (the player's), and the last one
// selected shown (+0x15b8, its kind +0x15bc: 1 a ship, 2 a structure; -1 and 0 for none)
void select_all_own(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    const int n = m.at<int32_t>(battle + 0xc28);
    const int ns = m.at<int32_t>(battle + 0xc90);
    for (int pass = 0; pass < 2; pass++) {
        for (uint32_t f : {0x15ac, 0x15b0, 0x15b4, 0x15c0, 0x15bc})
            m.at<int32_t>(battle + f) = 0;
        m.at<int32_t>(battle + 0x15b8) = -1;
        if (pass == 0) {
            for (int k = 0; k < n; k++)
                m.at<uint8_t>(m.at<uint32_t>(battle + 0xc20) + static_cast<uint32_t>(k) * 600 + 0x181) = 0;
            for (int k = 0; k < ns; k++)
                m.at<uint8_t>(m.at<uint32_t>(battle + 0xc94) + static_cast<uint32_t>(k) * 0xa8 + 0x89) = 0;
        }
    }
    for (int k = 0; k < n; k++) {
        const uint32_t o = m.at<uint32_t>(battle + 0xc20) + static_cast<uint32_t>(k) * 600;
        if (m.at<uint8_t>(o) && m.at<int32_t>(o + 0x14) == m.at<int32_t>(battle + 0xc3c) && !m.at<uint8_t>(o + 0x1d4)) {
            m.at<int32_t>(battle + 0x15ac)++;
            m.at<int32_t>(battle + 0x15b0)++;
            m.at<int32_t>(battle + 0x15b8) = k;
            m.at<uint8_t>(o + 0x181) = 1;
            m.at<int32_t>(battle + 0x15bc) = 1;
            m.at<int32_t>(battle + 0x15c0)++;
        }
    }
    if (m.at<int32_t>(battle + 0xc8c) == m.at<int32_t>(battle + 0xc3c)) {
        for (int k = 0; k < ns; k++) {
            m.at<int32_t>(battle + 0x15ac)++;
            m.at<int32_t>(battle + 0x15b8) = k;
            m.at<uint8_t>(m.at<uint32_t>(battle + 0xc94) + static_cast<uint32_t>(k) * 0xa8 + 0x89) = 1;
            m.at<int32_t>(battle + 0x15b4)++;
            m.at<int32_t>(battle + 0x15bc) = 2;
            m.at<int32_t>(battle + 0x15c0)++;
        }
    }
}

// SpaceBattle_CountSelection (0x589320)(battle): the selection counts recounted
void count_selection(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    for (uint32_t f : {0x15ac, 0x15b0, 0x15b4, 0x15c0, 0x15bc})
        m.at<int32_t>(battle + f) = 0;
    m.at<int32_t>(battle + 0x15b8) = -1;
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        if (m.at<uint8_t>(o) && m.at<uint8_t>(o + 0x181)) {
            m.at<int32_t>(battle + 0x15b8) = k;
            m.at<int32_t>(battle + 0x15bc) = 1;
            m.at<int32_t>(battle + 0x15ac)++;
            m.at<int32_t>(battle + 0x15b0)++;
            if (m.at<int32_t>(o + 0x14) == m.at<int32_t>(battle + 0xc3c))
                m.at<int32_t>(battle + 0x15c0)++;
        }
    }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc90); k++) {
        const uint32_t s = m.at<uint32_t>(battle + 0xc94) + static_cast<uint32_t>(k) * 0xa8;
        if (m.at<uint8_t>(s + 0x89) && m.at<int32_t>(s + 0x84) != 0) {
            m.at<int32_t>(battle + 0x15b8) = k;
            m.at<int32_t>(battle + 0x15bc) = 2;
            m.at<int32_t>(battle + 0x15ac)++;
            m.at<int32_t>(battle + 0x15b4)++;
            if (m.at<int32_t>(battle + 0xc8c) == m.at<int32_t>(battle + 0xc3c))
                m.at<int32_t>(battle + 0x15c0)++;
        }
    }
}

// SpaceBattle_UpdateJammersAndCloaks (0x5812b0)(battle): every 10th call (+0x1fd4), the
// jammed (+0x1d5), shielded (+0x1d6) and hidden (+0x1d7) flags are recomputed: an
// object with a jammer (flag 0x40) or a cloak (0x200 / 0x400) marks the hostile
// objects within 100; a cloak (0x400) whose countdown (+0x1d8) is out hides its owner
// unless a hostile is within 20 (the countdown then 50). Then every object's model is
// placed (PlaceObjectModel).
void update_jammers_and_cloaks(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    if (--m.at<int32_t>(battle + 0x1fd4) != 0)
        return;
    m.at<int32_t>(battle + 0x1fd4) = 10;
    const int n = m.at<int32_t>(battle + 0xc28);
    for (int k = 0; k < n; k++) {
        const uint32_t o = object_at(game, battle, k);
        if (!m.at<uint8_t>(o))
            continue;
        m.at<uint8_t>(o + 0x1d5) = 0;
        m.at<uint8_t>(o + 0x1d6) = 0;
        m.at<uint8_t>(o + 0x1d7) = 0;
        if (m.at<int32_t>(o + 0x1d8) > 0)
            m.at<int32_t>(o + 0x1d8)--;
    }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        const uint32_t fl = m.at<uint32_t>(o + 0x1a8);
        if (!m.at<uint8_t>(o) || !((fl & 0x40) || (fl & 0x600)))
            continue;
        for (int j = 0; j < m.at<int32_t>(battle + 0xc28); j++) {
            const uint32_t q = object_at(game, battle, j);
            if (!m.at<uint8_t>(q) ||
                m.at<uint8_t>(battle + 0xca0 + static_cast<uint32_t>(m.at<int32_t>(q + 0x14) * 19 + m.at<int32_t>(o + 0x14))) != 1)
                continue;
            const float d2 = f32(vec3_distance_sq(&m.at<float>(q + 0x44), &m.at<float>(o + 0x44)));
            if (!(d2 < 10000.0f))
                continue;
            const uint32_t f2 = m.at<uint32_t>(o + 0x1a8);
            if (f2 & 0x40)
                m.at<uint8_t>(q + 0x1d5) = 1;
            if (f2 & 0x200)
                m.at<uint8_t>(q + 0x1d6) = 1;
            if ((f2 & 0x400) && m.at<int32_t>(o + 0x1d8) == 0 && d2 < 400.0f)
                m.at<int32_t>(o + 0x1d8) = 50;
        }
    }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        if (m.at<uint8_t>(o) && (m.at<uint32_t>(o + 0x1a8) & 0x400) && m.at<int32_t>(o + 0x1d8) == 0) {
            if (m.at<int32_t>(o + 0x14) != m.at<int32_t>(battle + 0xc3c) && m.at<uint8_t>(o + 0x181)) {
                m.at<uint8_t>(o + 0x181) = 0;
                m.at<int32_t>(battle + 0x15ac)--;
                m.at<int32_t>(battle + 0x15b0)--;
                if (m.at<int32_t>(battle + 0x15bc) == 1 && m.at<int32_t>(battle + 0x15b8) == m.at<int32_t>(o + 0x19c))
                    count_selection(game, battle);
            }
            m.at<uint8_t>(o + 0x1d7) = 1;
        }
        place_object_model(game, battle, k);
    }
}

// SpaceBattle_AnimateScene (0x581500)(battle): the scene's planet rings, asteroid
// spins (+0x238 of the kinds 8..10) and planet rotation, only with a scene; then the
// jammers and cloaks.
void animate_scene(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    if (m.at<uint8_t>(battle + 0x1f7c)) {
        // SpaceBattle_AnimatePlanetHitRings (0x585ca0)(tick), at a planet (+0xc8c not
        // -1): a ring (size +0xc not 0) is done once (40 - 800 / float(tick - its tick
        // +8 + 20)) / 28 * 35, to a float, is above 30; its object's growing and fading
        // are the scene's, as are the planet's two rotations (SetObjectRotation on
        // +0x16dc, +0x16e4).
        if (m.at<int32_t>(battle + 0xc8c) != -1) {
            const int tick = m.at<int32_t>(battle + 0xc4c);
            for (int i = 0; i < 20; i++) {
                const uint32_t slot = battle + 0x1a88 + static_cast<uint32_t>(i) * 0x10;
                if (m.at<float>(slot + 0xc) == 0.0f)
                    continue;
                const float t = f32(static_cast<double>(tick - m.at<int32_t>(slot + 8) + 20));
                const float v = f32(800.0 / t);
                const float w = f32((40.0 - v) / 28.0 * 35.0);
                if (w > 30.0f)
                    m.at<float>(slot + 0xc) = 0.0f;
            }
        }
        for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
            const uint32_t o = object_at(game, battle, k);
            if (!m.at<uint8_t>(o))
                continue;
            const int kind = m.at<int32_t>(o + 8);
            const double spin = kind == 8 ? 0.006999999999999999 : kind == 9 ? 0.005 : kind == 10 ? 0.01 : 0.0;
            if (spin != 0.0)
                m.at<float>(o + 0x238) = f32(d(m.at<float>(o + 0x238)) + spin);
        }
    }
    update_jammers_and_cloaks(game, battle);
}

// SpaceBattle_CheckEnd (0x580360)(battle): every +0xc58 steps (the +0xc50 countdown,
// skipped once +0x1f80 is set) and not while the camera glides (0xabebb8 in (0, 1)):
// each empire's live ships, fighter wings and orbital structures (the counts at
// +0x2b90) and whether two present empires are hostile (+0xca0) and can still fight
// (ships or wings on both sides, or structures against ships). With none, the battle
// is over: +0xc48 = the lowest-numbered empire left (0 for none) and true.
bool check_end(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    if (m.at<int32_t>(battle + 0x1f80) == 0) {
        if (--m.at<int32_t>(battle + 0xc50) >= 0)
            return false;
        m.at<int32_t>(battle + 0xc50) = m.at<int32_t>(battle + 0xc58);
    }
    const float glide = m.at<float>(0xabebb8); // g_SpaceBattle_CameraGlideProgress
    if (glide > 0.0f && glide < 1.0f)
        return false;
    zero(game, battle + 0x2b90, 0x13 * 4);
    uint32_t mask[19] = {};
    const auto count = [&](int e) -> int32_t& { return m.at<int32_t>(battle + 0x2b90 + static_cast<uint32_t>(e) * 4); };
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        if (m.at<uint8_t>(o) && m.at<int32_t>(o + 0x14) != 0) {
            const int e = m.at<int32_t>(o + 0x1c8);
            count(e)++;
            mask[e] |= 1;
        }
    }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc2c); k++) {
        const uint32_t w = m.at<uint32_t>(battle + 0xc24) + static_cast<uint32_t>(k) * 0xa8;
        const int e = m.at<int32_t>(w + 0x70);
        if (m.at<uint8_t>(w) && e != 0) {
            count(e)++;
            mask[e] |= 2;
        }
    }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc90); k++) {
        if (m.at<int32_t>(m.at<uint32_t>(battle + 0xc94) + static_cast<uint32_t>(k) * 0xa8 + 0x84) != 0) {
            const int e = m.at<int32_t>(battle + 0xc8c);
            count(e)++;
            mask[e] |= 4;
        }
    }
    int left = 0, first = 0;
    for (int e = 1; e < 19; e++)
        if (count(e) > 0 && left++ == 0)
            first = e;
    for (int e = 1; e < 19; e++) {
        if (count(e) == 0)
            continue;
        for (int f = 1; f < 19; f++) {
            if (f == e || count(f) == 0 || m.at<uint8_t>(battle + 0xca0 + static_cast<uint32_t>(e * 19 + f)) != 1)
                continue;
            const uint32_t a = mask[e], b = mask[f];
            if (((a & 3) && (b & 3)) || ((a & 4) && (b & 1)) || ((b & 4) && (a & 1)))
                return false;
        }
    }
    // with a scene (the battle on screen), a battle at a planet (+0x2054) that the
    // planet's owner (+0xc8c) is at odds with the winner over: +0x1f80 = 1 (+0x1f84 the
    // wall clock, GetTickCount: the screen's; the port leaves it) and every live ship
    // moves (order 1) to the point +0x84c..+0x854, as its waypoint too
    if (m.at<uint8_t>(battle + 0x1f7c) && left != 0) {
        const int owner = m.at<int32_t>(battle + 0xc8c);
        if (owner >= 0 && m.at<uint8_t>(battle + 0xca0 + static_cast<uint32_t>(owner * 0x13 + first)) &&
            m.at<uint8_t>(battle + 0x2054)) {
            m.at<int32_t>(battle + 0x1f80) = 1;
            for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
                const uint32_t o = object_at(game, battle, k);
                if (!m.at<uint8_t>(o))
                    continue;
                m.at<int32_t>(o + 0x15c) = 1;
                m.at<float>(o + 0x174) = -1.0f;
                for (uint32_t a = 0; a < 3; a++)
                    m.at<float>(o + 0x64 + a * 4) = static_cast<float>(m.at<int32_t>(battle + 0x84c + a * 4));
                m.at<uint8_t>(o + 0x180) = 0;
                std::memcpy(m.ptr(o + 0xb4, 16), m.ptr(o + 0x64, 16), 16);
                std::memcpy(m.ptr(o + 0xc4, 16), m.ptr(o + 0x54, 16), 16);
            }
        }
    }
    m.at<int32_t>(battle + 0xc48) = left == 0 ? 0 : first;
    return true;
}

} // namespace

namespace {

[[noreturn]] void unported_step(const char* name)
{
    throw std::logic_error(std::string(name) + " (a played space battle's step) is not ported");
}

// The particle emitters of the scene (their particles are the screen's, but they
// share the C runtime's rand() with the simulation: a step that ends a battle and
// starts the ground battle rolls the landing pods' heights after them). The rand()
// calls each makes per particle: Exhaust_EmitParticles 4, ShotTrail_EmitSlowSparks,
// _EmitFastSparks and _EmitScatteredSparks 6, ShotTrail_EmitGreenGlow 1,
// ShotTrail_EmitGlow none; SpaceBattle_EmitFireAndSmoke(n, a, b, c) ftol(n * b) of 8,
// then up to ftol(n * c) of 7, then up to n of 6. The particle lists are rings, so
// the counts do not depend on them (UpdateParticles draws only for a particle with
// +0x48 above 0, and every emitter writes 0 there).
void crt_skip(Game& game, int n) { game.crt.skip(n); }

// SpaceBattle_EmitExplosionFlash (0x5721f0)(kind, size, at), thiscall on the battle: a flash (no
// sound, despite its name) in one of the scene's five explosion lists, with a random
// drift: three rand(), with a scene (+0x1f7c) only
void explosion_flash(Game& game, uint32_t battle)
{
    if (game.mem.at<uint8_t>(battle + 0x1f7c))
        crt_skip(game, 3);
}

// one of the six explosion sounds, with a scene only
void explosion_sound(Game& game, uint32_t battle)
{
    if (game.mem.at<uint8_t>(battle + 0x1f7c))
        crt_skip(game, 1);
}

// PlayRaceSpeech (0x56c1e0)(voice, phrase) on the battle's speeches, said by a step:
// with a scene and 30 frames (g_CombatTickCount) after the last one. The player's
// empire picks the voices 1..3, 4..6 (4, 5) or 7..9 (3, 7, 8); a phrase at rest is
// silent, any other draws which of its recordings plays (rand(), every phrase has
// more than one). Language 3 has none. Playing it is the screen's.
void battle_speech(Game& game, uint32_t battle, int voice, int phrase)
{
    auto& m = game.mem;
    if (!m.at<uint8_t>(battle + 0x1f7c) || m.at<int32_t>(0xad2578) <= m.at<int32_t>(0xad2574) + 0x1e)
        return;
    m.at<int32_t>(0xad2574) = m.at<int32_t>(0xad2578); // g_LastCombatSpeechTick = g_CombatTickCount
    if (m.at<int32_t>(0x6d2c60) == 3) // g_Language
        return;
    const int player = m.at<int32_t>(0x6d2c68);
    if (player == 4 || player == 5)
        voice += 3;
    else if (player == 3 || player == 7 || player == 8)
        voice += 6;
    int8_t& rest = game.battle_speech_rest.at(static_cast<std::size_t>(voice)).at(static_cast<std::size_t>(phrase));
    if (rest != 0)
        return;
    rest = 10;
    crt_skip(game, 1);
}

// SpaceBattle_SpawnDebris (0x570b80)(at, speed, size), thiscall on the battle: with a
// scene, the first of the 40 debris slots (+0x2058, 0x1c each: +0x18 the steps it has
// flown, 0 free) starts flying, its speed three rand() and its signs three more; none
// free, nothing
void spawn_debris(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    if (!m.at<uint8_t>(battle + 0x1f7c))
        return;
    for (uint32_t i = 0; i < 40; i++) {
        int32_t& flown = m.at<int32_t>(battle + 0x2070 + i * 0x1c);
        if (flown == 0) {
            crt_skip(game, 6);
            flown++;
            return;
        }
    }
}

// SpaceBattle_EmitExhaust (0x586ce0): with a scene (+0x1f7c), each live object
// (+0x1d7 clear) emits engine particles by its layout (g_SpaceBattle_Exhaust_Layout
// 0x6feb70, by +4 * 12 + +8, 0x3c each): layout 1 two, 2 four, 3 eight, 4 three, 5
// one, others none.
void emit_exhaust(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    if (!m.at<uint8_t>(battle + 0x1f7c))
        return;
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        if (!m.at<uint8_t>(o) || m.at<uint8_t>(o + 0x1d7))
            continue;
        const int i = m.at<int32_t>(o + 8) + m.at<int32_t>(o + 4) * 12;
        static constexpr int kParticles[6] = {0, 2, 4, 8, 3, 1};
        const uint32_t layout = m.at<uint32_t>(0x6feb70 + static_cast<uint32_t>(i) * 0x3c);
        if (layout >= 1 && layout <= 5)
            crt_skip(game, kParticles[layout] * 4);
    }
}
// UpdateParticles (the scene's particle lists): the screen's
void update_particles(Game&, uint32_t, uint32_t) {}

} // namespace

// ProcessShipWeaponry (0x57a080)(empire, position, kind, source, target, weapon, level),
// thiscall on the battle: a shot of the weapon's shot type (g_SpaceWeapon_EffectIndex,
// the weapon record's +0x54) into its first free slot (+0x14 source zero; the last
// slot is never used), kind 0 a ship at a ship, 1 a wing at a ship, 2 a planet's gun
// at a ship, 3 a ship at a structure, 4 a ship at a wing, 5 a wing at a wing. A jammed
// ship fires no missiles (9..12). The damage factor (+0xc) grows for the weapons 5
// and 6 when close, with the ship's experience (+0x1a4 / +0x1b0) and with the bonus
// flag (x1.3); the player's story bonuses raise the hit chance (the weapon's +0x38)
// and the damage. A weapon that flies (+0x58) starts at the position (a ship's
// scattered by its size), aims at the target (a wing where it will be by the time
// the shot arrives) with the weapon's spread, and hits by the chance (a shot at a
// wing always). Others (beams) start along the ship's heading.
// Bug: the story bonuses go by the empire the slot's previous shot was fired by: the
// slot's +4 is read before this shot's empire is written to it.
void process_ship_weaponry(Game& game, uint32_t battle, int empire, uint32_t pos, int kind, uint32_t source, uint32_t target,
                           int weapon, int level)
{
    auto& m = game.mem;
    if (weapon == -1)
        return;
    if (weapon >= 9 && kind == 0 && m.at<uint8_t>(source + 0x1d5) && weapon <= 12)
        return;
    const uint32_t rec = 0x7033a0 + static_cast<uint32_t>(weapon) * 0x5c;
    const uint32_t type = 0x7020e0 + static_cast<uint32_t>(m.at<int32_t>(rec + 0x54)) * 0x78;
    if (!m.at<uint8_t>(type))
        return;
    const uint32_t shots = m.at<uint32_t>(type + 0x74);
    const int count = m.at<int32_t>(type + 0x14);
    int i = 0;
    if (m.at<int32_t>(shots + 0x14) != 0)
        while (i < count - 1) {
            i++;
            if (m.at<int32_t>(shots + static_cast<uint32_t>(i) * 0xa8 + 0x14) == 0)
                break;
        }
    if (i == count - 1)
        return;
    const uint32_t s = shots + static_cast<uint32_t>(i) * 0xa8;
    m.at<int32_t>(s + 0x1c) = kind;
    m.at<int32_t>(s + 8) = level;
    m.at<int32_t>(s) = weapon;
    m.at<int32_t>(s + 0x74) = -1;
    m.at<int32_t>(s + 0x78) = -1;
    m.at<int32_t>(s + 0x7c) = -1;
    m.at<uint32_t>(s + 0x6c) = rec;
    m.at<float>(s + 0xc) = 1.0f;
    m.at<uint8_t>(s + 0x65) = 0;
    m.at<uint8_t>(s + 0x66) = 0;
    m.at<uint8_t>(s + 0x67) = 1;
    m.at<uint8_t>(s + 0x70) = 0;
    zero(game, s + 0x8c, 0x1c);
    int chance = m.at<int32_t>(rec + 0x38);
    if (kind == 0 || kind == 4 || kind == 3)
        m.at<int32_t>(source + 0x1d8) = game.rng.draw(6, 0, 0x14) + 0x28;
    float& damage = m.at<float>(s + 0xc);
    if (kind == 0) {
        if (weapon == 5 || weapon == 6) {
            const float d2 = f32(vec3_distance_sq(&m.at<float>(source + 0x44), &m.at<float>(target + 0x44)));
            damage = f32(1.0f / (d(d2) / 1000.0f) + 1.0f);
        }
        if (m.at<int32_t>(source + 0x1a4) > 0) {
            const float a = static_cast<float>(m.at<int32_t>(source + 0x1a4)), b = static_cast<float>(m.at<int32_t>(source + 0x1b0));
            damage = f32((d(a) / b / 200.0 + 1.0) * damage);
        }
    }
    if (!m.at<uint8_t>(0x99c582) && m.at<int32_t>(s + 4) == m.at<int32_t>(battle + 0xc3c)) {
        const float f = f32(d(static_cast<float>(m.at<int32_t>(0xba1414) + m.at<int32_t>(0xba1410))) / 100.0 + 1.0);
        chance = ftol(100.0f - d(static_cast<float>(100 - chance)) / f);
        const float g = f32(d(static_cast<float>(m.at<int32_t>(0xba141c) + m.at<int32_t>(0xba1418))) / 100.0 + 1.0);
        damage = f32(d(g) * damage);
    }
    if (kind == 0 && (m.at<uint8_t>(source + 0x1a8) & 0x20))
        damage = f32(d(damage) * 1.3);
    auto scatter = [&](uint32_t at) {
        const int r = game.rng.draw(6, 0, 99) - 0x32;
        m.at<float>(at) = f32(d(static_cast<float>(r)) / 100.0f * m.at<float>(m.at<uint32_t>(source + 0x214) + 0x10) * 1024.0f + m.at<float>(at));
    };
    auto jitter = [&](float* v, float spread) {
        for (int k = 0; k < 3; k++) {
            const float r = static_cast<float>(game.rng.draw(6, 0, 99));
            v[k] = f32((d(r) - 50.0f) * spread + v[k]);
        }
    };
    const float speed = m.at<float>(rec + 0x44);
    if (m.at<uint8_t>(rec + 0x58)) {
        std::memcpy(m.ptr(s + 0x2c, 0x10), m.ptr(pos, 0x10), 0x10);
        float l[3] = {};
        if (kind == 0) {
            scatter(s + 0x2c);
            scatter(s + 0x30);
            scatter(s + 0x34);
            if (m.at<float>(target + 0x108) != 0.0f && game.rng.draw(6, 0, 99) < 0x28)
                m.at<uint8_t>(s + 0x70) = 1;
        }
        if (kind <= 2) {
            subtract(&m.at<float>(s + 0x2c), &m.at<float>(target + 0x44), l);
        } else if (kind == 3) {
            subtract(&m.at<float>(s + 0x2c), &m.at<float>(target), l);
            m.at<uint8_t>(s + 0x70) = 1;
        } else if (kind == 4 || kind == 5) {
            if (kind == 4)
                subtract(&m.at<float>(s + 0x2c), &m.at<float>(target + 4), l);
            float t3[3];
            subtract(&m.at<float>(s + 0x2c), &m.at<float>(target + 4), t3);
            const float t = f32(d(magnitude(t3)) / speed);
            float p[3];
            for (uint32_t k = 0; k < 3; k++)
                p[k] = f32(d(t) * m.at<float>(target + 0x24 + k * 4) + m.at<float>(target + 4 + k * 4));
            subtract(&m.at<float>(s + 0x2c), p, l);
        } else {
            unported_step("ProcessShipWeaponry (a shot of kind 6 or more)");
        }
        float n[3];
        vector3_normalize(l, n);
        const float spread = kind == 4 ? 0.0f : f32(d(m.at<float>(rec + 0x3c)) / 1000.0f);
        jitter(n, spread);
        vector_normalize(n);
        m.at<float>(s + 0x4c) = n[0];
        m.at<float>(s + 0x50) = n[1];
        m.at<float>(s + 0x54) = n[2]; // +0x58 from a stack word never set; left
        m.at<uint32_t>(s + 0x14) = source;
        m.at<uint32_t>(s + 0x18) = target;
        m.at<float>(s + 0x3c) = f32(d(n[0]) * speed);
        m.at<float>(s + 0x40) = f32(d(n[1]) * speed);
        m.at<float>(s + 0x44) = f32(d(n[2]) * speed);
        m.at<uint8_t>(s + 0x64) = game.rng.draw(6, 0, 99) < chance;
        m.at<float>(s + 0x60) = speed;
        m.at<int32_t>(s + 4) = empire;
        m.at<int32_t>(s + 0x10) = 0;
    } else if (kind == 0) {
        float h[4] = {m.at<float>(source + 0x110), m.at<float>(source + 0x114), m.at<float>(source + 0x118), m.at<float>(source + 0x11c)};
        vector_normalize(h);
        jitter(h, f32(d(m.at<float>(rec + 0x3c)) / 1000.0f));
        std::memcpy(m.ptr(s + 0x4c, 0x10), h, 0x10);
        for (int k = 0; k < 3; k++)
            h[k] = f32(d(0.2f) * h[k]);
        std::memcpy(m.ptr(s + 0x3c, 0x10), h, 0x10);
        std::memcpy(m.ptr(s + 0x2c, 0x10), m.ptr(source + 0x44, 0x10), 0x10);
        scatter(s + 0x2c);
        scatter(s + 0x30);
        scatter(s + 0x34);
        m.at<uint32_t>(s + 0x14) = source;
        m.at<uint32_t>(s + 0x18) = target;
        m.at<uint8_t>(s + 0x64) = game.rng.draw(6, 0, 99) < chance;
        m.at<int32_t>(s + 0x10) = 0;
        m.at<int32_t>(s + 4) = m.at<int32_t>(source + 0x14);
        m.at<float>(s + 0x60) = m.at<float>(source + 0x108);
    }
    if (m.at<int32_t>(0x7033f4 + static_cast<uint32_t>(m.at<int32_t>(s)) * 0x5c) == 0x15 && kind == 0)
        // the seven bolts of the shot, from the ship to its target: one bright, three
        // and three thinner ones that stray less (bolt.cpp)
        for (uint32_t k = 0; k < 7; k++) {
            const BoltShape shape = {12, 1.0f, k == 0 ? 1.0f : k < 4 ? 0.2f : 0.1f, 5.0f / 3.0f, k == 0 ? 4 : 3, k == 0};
            m.at<uint32_t>(s + 0x8c + k * 4) = bolt_create(game, shape, source + 0x44, target + 0x44);
        }
    if (kind == 4)
        m.at<uint8_t>(s + 0x64) = 1;
}

// SpaceBattle_FindNearestAttackers (0x5821e0)(battle): each ship fired at (+0x198 of
// another, the index of the ship it fires at) gets in +0x190 the attacker nearest to
// it, by +0x194 the squared distance. The first attacker found sets +0x190 but not
// +0x194, which stays 0 and makes every later one replace it: the ship gets the last
// attacker (see bugs.md). A ship escorting
// another (+0x158 == 2) is written into its charge's +0x9c.
void find_nearest_attackers(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    const int n = m.at<int32_t>(battle + 0xc28);
    for (int k = 0; k < n; k++) {
        const uint32_t o = object_at(game, battle, k);
        m.at<uint32_t>(o + 0x190) = 0;
        m.at<uint32_t>(o + 0x194) = 0;
    }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        const int lead = m.at<int32_t>(o + 0x198);
        if (lead != -1) {
            const uint32_t l = object_at(game, battle, lead);
            if (m.at<float>(l + 0x194) == 0.0f) {
                m.at<uint32_t>(l + 0x190) = o;
            } else {
                const float d2 = f32(vec3_distance_sq(&m.at<float>(o + 0x44), &m.at<float>(l + 0x44)));
                if (d2 < m.at<float>(l + 0x194)) {
                    m.at<uint32_t>(l + 0x190) = o;
                    m.at<float>(l + 0x194) = d2;
                }
            }
        }
        if (m.at<int32_t>(o + 0x158) == 2)
            m.at<uint32_t>(m.at<uint32_t>(o + 0x154) + 0x9c) = o;
    }
}

// SpaceBattle_FirePlanetDefences (0x581100)(battle): each armed orbital structure (+0x14
// its weapon) counts down +0x20; at the end it reloads to its period (+0x28) plus a
// random third, and fires at its target (+0x98, dropped when dead) or else at the first
// visible hostile ship.
void fire_planet_defences(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    for (int k = 0; k < m.at<int32_t>(battle + 0xc90); k++) {
        const uint32_t s = m.at<uint32_t>(battle + 0xc94) + static_cast<uint32_t>(k) * 0xa8;
        if (m.at<int32_t>(s + 0x14) == -1 || --m.at<int32_t>(s + 0x20) >= 0)
            continue;
        if (m.at<int32_t>(s + 0x98) != -1 && !m.at<uint8_t>(object_at(game, battle, m.at<int32_t>(s + 0x98))))
            m.at<int32_t>(s + 0x98) = -1;
        const int r = game.rng.draw(6, 0, m.at<int32_t>(s + 0x28) / 3 - 1) + m.at<int32_t>(s + 0x28);
        m.at<int32_t>(s + 0x20) = r;
        m.at<int32_t>(s + 0x24) = r;
        uint32_t target;
        if (m.at<int32_t>(s + 0x98) == -1) {
            int first = -1;
            const int owner = m.at<int32_t>(battle + 0xc8c);
            for (int j = 0; j < m.at<int32_t>(battle + 0xc28) && first < 0; j++) {
                const uint32_t q = object_at(game, battle, j);
                const int e = m.at<int32_t>(q + 0x14);
                if (m.at<uint8_t>(q) && !m.at<uint8_t>(q + 0x1d7) && m.at<uint8_t>(battle + 0xca0 + static_cast<uint32_t>(owner * 19 + e)) == 1 &&
                    e != 0)
                    first = j;
            }
            if (first < 0)
                continue;
            target = object_at(game, battle, first);
        } else {
            target = object_at(game, battle, m.at<int32_t>(s + 0x98));
        }
        process_ship_weaponry(game, battle, m.at<int32_t>(battle + 0xc8c), s, 2, s, target, m.at<int32_t>(s + 0x14), 1);
    }
}

// SpaceBattle_AddObjectLines (0x57ec30)(battle): the battle map's lines (+0xc1c, 0x20
// bytes each from entry +0x848 on, the count in +0x1a84): for each visible ship, from
// its position to the bottom of the box, coloured by the player's relation to it, alpha
// 200 (a retreating ship: 200 + 57 * speed, at most 255). For the screen only.
void add_object_lines(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    m.at<int32_t>(battle + 0x1a84) = m.at<int32_t>(battle + 0x848);
    const float scale = m.at<float>(battle + 0x1fd8);
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        const int e = m.at<int32_t>(o + 0x14);
        if (!m.at<uint8_t>(o) || (e == 0 && !m.at<uint8_t>(0xad2564)) ||
            (e != m.at<int32_t>(battle + 0xc3c) && m.at<uint8_t>(o + 0x1d7)))
            continue;
        int alpha = 200;
        if (m.at<uint8_t>(o + 0x1d4)) {
            alpha = ftol(d(m.at<float>(o + 0x108)) * 57.0 + 200.0);
            if (alpha > 0xff)
                alpha = 0xff;
        }
        const uint32_t a = static_cast<uint32_t>(alpha) << 24;
        const uint32_t l = m.at<uint32_t>(battle + 0xc1c) + static_cast<uint32_t>(m.at<int32_t>(battle + 0x1a84)) * 0x20;
        m.at<float>(l + 4) = f32(d(scale) * m.at<float>(o + 0x48) + m.at<float>(battle + 0x1fb8));
        m.at<float>(l + 8) = f32(d(scale) * m.at<float>(o + 0x4c) + m.at<float>(battle + 0x1fbc));
        const float half_cells = static_cast<float>(m.at<int32_t>(battle + 0x818));
        m.at<float>(l) = f32((d(half_cells) / 2.0 + 1.0) * m.at<float>(battle + 0x80c) * scale + m.at<float>(battle + 0x1fb4));
        const uint8_t rel = m.at<uint8_t>(battle + 0xca0 + static_cast<uint32_t>(m.at<int32_t>(battle + 0xc3c) * 19 + e));
        if (rel == 0)
            m.at<uint32_t>(l + 0xc) = a | 0xc000;
        if (rel == 1)
            m.at<uint32_t>(l + 0xc) = a | 0xe00000;
        if (rel == 2)
            m.at<uint32_t>(l + 0xc) = a | 0xe0c000;
        m.at<float>(l + 0x14) = f32(d(scale) * m.at<float>(o + 0x48) + m.at<float>(battle + 0x1fb8));
        m.at<float>(l + 0x18) = f32(d(scale) * m.at<float>(o + 0x4c) + m.at<float>(battle + 0x1fbc));
        m.at<float>(l + 0x10) = f32(d(m.at<float>(o + 0x44)) * scale + m.at<float>(battle + 0x1fb4));
        m.at<uint32_t>(l + 0x1c) = m.at<uint32_t>(l + 0xc);
        m.at<int32_t>(battle + 0x1a84)++;
    }
}

void remove_ship_group(Game&, uint32_t, uint32_t, int, int, int);
void projectile_hit_target(Game&, uint32_t, uint32_t);
void projectile_hit_planet_defence(Game&, uint32_t, uint32_t);

// Shot_SteerToTarget (0x578620)(shot), thiscall on the battle: turns the shot's
// direction (+0x4c) toward its target by at most the weapon's turn (+0x40, a squared
// length); a dead target (or a structure without +0x84) stops the steering (+0x70).
// A shot thrown off by a jammer (+0x66) steers toward a mangled point instead.
void shot_steer_to_target(Game& game, uint32_t s)
{
    auto& m = game.mem;
    const int kind = m.at<int32_t>(s + 0x1c);
    const uint32_t t = m.at<uint32_t>(s + 0x18);
    float p[3] = {};
    if (kind == 0 || kind == 2 || kind == 1) {
        std::memcpy(p, m.ptr(t + 0x44, 0xc), 0xc);
        if (!m.at<uint8_t>(t))
            m.at<uint8_t>(s + 0x70) = 1;
    }
    if (kind == 3) {
        std::memcpy(p, m.ptr(t, 0xc), 0xc);
        if (m.at<int32_t>(t + 0x84) == 0)
            m.at<uint8_t>(s + 0x70) = 1;
    }
    if (kind == 4 || kind == 5) {
        std::memcpy(p, m.ptr(t + 4, 0xc), 0xc);
        if (!m.at<uint8_t>(t))
            m.at<uint8_t>(s + 0x70) = 1;
    }
    if (m.at<uint8_t>(s + 0x66)) {
        p[0] = f32(d(p[1]) * -10.0f);
        p[1] = f32(d(p[2]) * -8.0f);
        p[2] = f32(d(p[0]) * -7.0f);
    }
    const float dv[3] = {f32(d(p[0]) - m.at<float>(s + 0x2c)), f32(d(p[1]) - m.at<float>(s + 0x30)), f32(d(p[2]) - m.at<float>(s + 0x34))};
    float n[3];
    vector3_normalize(dv, n);
    const float e[3] = {f32(d(n[0]) - m.at<float>(s + 0x4c)), f32(d(n[1]) - m.at<float>(s + 0x50)), f32(d(n[2]) - m.at<float>(s + 0x54))};
    const float len2 = f32(d(e[2]) * e[2] + d(e[1]) * e[1] + d(e[0]) * e[0]);
    const float turn = m.at<float>(m.at<uint32_t>(s + 0x6c) + 0x40);
    const float lim = len2 > turn ? turn : len2;
    if (x87_ne(len2, 0.0))
        for (uint32_t k = 0; k < 3; k++)
            m.at<float>(s + 0x4c + k * 4) = f32(d(lim) * e[k] / len2 + m.at<float>(s + 0x4c + k * 4));
    m.at<float>(s + 0x5c) = len2;
}

// does the shot pass the point this step: the directions from the point to the shot
// now and after its move differ by more than 1.414 (more than a right angle)
bool shot_passes(Game& game, uint32_t s, const float* point)
{
    auto& m = game.mem;
    const float next[3] = {f32(d(m.at<float>(s + 0x2c)) + m.at<float>(s + 0x3c)), f32(d(m.at<float>(s + 0x30)) + m.at<float>(s + 0x40)),
                           f32(d(m.at<float>(s + 0x34)) + m.at<float>(s + 0x44))};
    float a[3], b[3];
    for (int k = 0; k < 3; k++) {
        a[k] = f32(d(point[k]) - next[k]);
        b[k] = f32(d(point[k]) - m.at<float>(s + 0x2c + static_cast<uint32_t>(k) * 4));
    }
    vector_normalize(a);
    vector_normalize(b);
    float c[3];
    for (int k = 0; k < 3; k++)
        c[k] = f32(d(b[k]) - a[k]);
    return d(magnitude(c)) > 1.414;
}

// ShotEffects_MoveTypeShots (0x57da20)(type, asteroids, count), thiscall on the battle:
// each shot in flight (+0x14 source set): a missile (13..15) of a ship may be thrown
// off by the target's anti-missile flags (+0x1a8 0x80 unless the source has 0x200: 1
// in 101; 0x100: 2 in 101); a steering shot turns and speeds toward its weapon's speed
// (three times for a structure) by at most its acceleration; a shot stuck to its target
// (+0x65) moves with it. A shot that hits (+0x64) and passes its wing, structure (within
// 100) or ship (within 3 times its radius +0x170) this step strikes it; a shot at a
// ship strikes any asteroid within 1024 times its scale. A shot that misses stops
// steering. Each shot ages (+0x10) and ends after its weapon's life (+0x4c, ten times at
// a structure).
void apply_damage_to_ship(Game& game, uint32_t battle, uint32_t o, int i, int hits, uint32_t killer);

// a bolt's slot freed and cleared
void drop_bolt(Game& game, uint32_t slot)
{
    bolt_free(game, game.mem.at<uint32_t>(slot));
    game.mem.at<uint32_t>(slot) = 0;
}

// The lightning shot (weapon 0xc, fired by a ship at a ship), each step of its life: it
// hurts every unit of its target by ftol(float(damage vs the class * shot +8) * +0xc)
// and ends with it.
void lightning_damage(Game& game, uint32_t battle, uint32_t s)
{
    auto& m = game.mem;
    const uint32_t rec = m.at<uint32_t>(s + 0x6c), o = m.at<uint32_t>(s + 0x18);
    for (int i = 0; i < m.at<int32_t>(o + 0x1b0); i++) {
        const int raw = mul32(m.at<int32_t>(rec + 8 + static_cast<uint32_t>(m.at<int32_t>(o + 8)) * 4), m.at<int32_t>(s + 8));
        const int hits = ftol(d(f32(static_cast<double>(raw))) * m.at<float>(s + 0xc));
        apply_damage_to_ship(game, battle, o, i, hits, m.at<uint32_t>(s + 0x14));
    }
    if (!m.at<uint8_t>(o))
        m.at<uint32_t>(s + 0x14) = 0;
}

// The same shot's bolts follow the two ships, and lightning jumps from the target to
// every other ship and every wing, of either side, within a quarter of the shot's length
// (the squares: at most ftol(length squared / 16)); it leaves those farther off. A jump
// (+0x244 of a ship, +0x90 of a wing) starts at the first bolt's tenth point and keeps
// the shot (+0x248, +0x94) and the point (+0x24c, +0x98); it hurts in the ship's and
// the wing's own step.
void lightning_spread(Game& game, uint32_t battle, uint32_t s)
{
    auto& m = game.mem;
    const uint32_t from = m.at<uint32_t>(s + 0x14) + 0x44, target = m.at<uint32_t>(s + 0x18), to = target + 0x44;
    for (uint32_t k = 0; k < 7; k++) {
        bolt_set_endpoints(game, m.at<uint32_t>(s + 0x8c + k * 4), from, to);
        bolt_update(game, m.at<uint32_t>(s + 0x8c + k * 4));
    }
    const float reach = static_cast<float>(ftol(vec3_distance_sq(&m.at<float>(from), &m.at<float>(to)) / 16.0f));
    const auto jump = [&](uint32_t slot, uint32_t place, const BoltShape& shape) {
        const float far = f32(vec3_distance_sq(&m.at<float>(place), &m.at<float>(to)));
        if (m.at<uint32_t>(slot) != 0) {
            if (far > reach) {
                drop_bolt(game, slot);
                m.at<uint32_t>(slot + 4) = 0;
            }
            return;
        }
        if (far > reach)
            return;
        const uint32_t b = bolt_create(game, shape, to, place);
        m.at<uint32_t>(slot) = b;
        m.at<uint32_t>(slot + 4) = s;
        m.at<int32_t>(slot + 8) = 9;
        bolt_set_endpoints(game, b, m.at<uint32_t>(m.at<uint32_t>(s + 0x8c) + 0x78) + 9 * 0x10, place);
        bolt_update(game, b);
    };
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        if (m.at<uint8_t>(o) && o != target)
            jump(o + 0x244, o + 0x44, {10, 0.5f, 0.5f, 10.0f / 3.0f, 4, true});
    }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc2c); k++) {
        const uint32_t w = m.at<uint32_t>(battle + 0xc24) + static_cast<uint32_t>(k) * 0xa8;
        if (m.at<uint8_t>(w))
            jump(w + 0x90, w + 4, {10, 0.2f, 0.5f, 10.0f, 4, true});
    }
}

// A ship's or a wing's lightning (slot +0x244 or +0x90) in its own step: gone with the
// ship or the shot, else it follows the first bolt's point and hurts. True: it hurts.
bool lightning_jump_step(Game& game, uint32_t alive, uint32_t slot, uint32_t place)
{
    auto& m = game.mem;
    if (m.at<uint32_t>(slot) == 0 || m.at<uint32_t>(slot + 4) == 0)
        return false;
    const uint32_t s = m.at<uint32_t>(slot + 4);
    if (!m.at<uint8_t>(alive) || m.at<uint32_t>(s + 0x14) == 0) {
        drop_bolt(game, slot);
        m.at<uint32_t>(slot + 4) = 0;
        return false;
    }
    const uint32_t point = m.at<uint32_t>(m.at<uint32_t>(s + 0x8c) + 0x78) + m.at<uint32_t>(slot + 8) * 0x10;
    bolt_set_endpoints(game, m.at<uint32_t>(slot), point, place);
    bolt_update(game, m.at<uint32_t>(slot));
    return true;
}

void move_type_shots(Game& game, uint32_t battle, uint32_t type, const std::vector<uint32_t>& asteroids)
{
    auto& m = game.mem;
    if (!m.at<uint8_t>(type))
        return;
    const uint32_t shots = m.at<uint32_t>(type + 0x74);
    const int count = m.at<int32_t>(type + 0x14);
    for (int k = 0; k < count; k++) {
        const uint32_t s = shots + static_cast<uint32_t>(k) * 0xa8;
        const uint32_t src = m.at<uint32_t>(s + 0x14);
        if (src == 0)
            continue;
        const int weapon = m.at<int32_t>(s);
        if (weapon >= 0xd && weapon <= 0xf && m.at<int32_t>(s + 0x1c) == 0) {
            if ((m.at<uint8_t>(m.at<uint32_t>(s + 0x18) + 0x1a8) & 0x80) && !(m.at<uint32_t>(src + 0x1a8) & 0x200) &&
                game.rng.draw(6, 0, 100) < 1) {
                m.at<uint8_t>(s + 0x66) = 1;
                m.at<uint8_t>(s + 0x64) = 0;
            }
            if (m.at<int32_t>(s + 0x1c) == 0 && (m.at<uint32_t>(m.at<uint32_t>(s + 0x18) + 0x1a8) & 0x100) && game.rng.draw(6, 0, 100) < 2) {
                m.at<uint8_t>(s + 0x66) = 1;
                m.at<uint8_t>(s + 0x64) = 0;
            }
        }
        const uint32_t rec = m.at<uint32_t>(s + 0x6c);
        if (m.at<uint8_t>(s + 0x65)) {
            std::memcpy(m.ptr(s + 0x2c, 0x10), m.ptr(m.at<uint32_t>(s + 0x18) + 0x44, 0x10), 0x10);
        } else {
            if (m.at<float>(rec + 0x40) != 0.0f && !m.at<uint8_t>(s + 0x70)) {
                shot_steer_to_target(game, s);
                float top = m.at<float>(rec + 0x44);
                if (m.at<int32_t>(s + 0x1c) == 3)
                    top = f32(d(top) * 3.0f);
                const float acc = m.at<float>(rec + 0x48);
                float dv = f32(d(top) - m.at<float>(s + 0x60));
                if (dv > acc)
                    dv = acc;
                const float neg = -acc;
                if (x87_lt(dv, neg))
                    dv = neg;
                const float v = f32(d(dv) + m.at<float>(s + 0x60));
                m.at<float>(s + 0x60) = v;
                m.at<float>(s + 0x3c) = f32(d(v) * m.at<float>(s + 0x4c));
                m.at<float>(s + 0x40) = f32(d(v) * m.at<float>(s + 0x50));
                m.at<float>(s + 0x44) = f32(d(v) * m.at<float>(s + 0x54));
            }
            for (uint32_t i = 0; i < 3; i++)
                m.at<float>(s + 0x2c + i * 4) = f32(d(m.at<float>(s + 0x3c + i * 4)) + m.at<float>(s + 0x2c + i * 4));
        }
        if (m.at<uint8_t>(s + 0x64)) {
            const int kind = m.at<int32_t>(s + 0x1c);
            uint32_t t = m.at<uint32_t>(s + 0x18);
            if ((kind == 4 || kind == 5) && m.at<uint8_t>(t) && vec3_distance(&m.at<float>(s + 0x2c), &m.at<float>(t + 4)) < 3.0f &&
                shot_passes(game, s, &m.at<float>(t + 4))) {
                int n = mul32(m.at<int32_t>(rec + 0xc), m.at<int32_t>(s + 8)) / m.at<int32_t>(t + 0x84);
                if (n < 1)
                    n = 1;
                if (n > m.at<int32_t>(t + 0x80))
                    n = m.at<int32_t>(t + 0x80);
                if (n != 0)
                    remove_ship_group(game, battle, t, n, 1, 1);
            }
            if (m.at<int32_t>(s + 0x1c) == 3 && vec3_distance(&m.at<float>(s + 0x2c), &m.at<float>(m.at<uint32_t>(s + 0x18))) < 100.0f)
                projectile_hit_planet_defence(game, battle, s);
            if (m.at<int32_t>(s + 0x1c) <= 2) {
                t = m.at<uint32_t>(s + 0x18);
                if (m.at<uint8_t>(t) && m.at<float>(s + 0x60) > 0.0f) {
                    const float d2 = f32(vec3_distance_sq(&m.at<float>(s + 0x2c), &m.at<float>(t + 0x44)));
                    const float r = f32(d(m.at<float>(t + 0x170)) * 3.0f);
                    if (d2 < f32(d(r) * r) && shot_passes(game, s, &m.at<float>(t + 0x44)))
                        projectile_hit_target(game, battle, s);
                }
                for (uint32_t a : asteroids) {
                    const float dist = vec3_distance(&m.at<float>(s + 0x2c), &m.at<float>(a + 0x44));
                    if (d(m.at<float>(m.at<uint32_t>(a + 0x214) + 0x10)) * 1024.0f > dist) {
                        m.at<uint32_t>(s + 0x18) = a;
                        projectile_hit_target(game, battle, s);
                    }
                }
            }
        } else if (weapon < 0xd) {
            m.at<uint8_t>(s + 0x70) = 1;
        }
        m.at<int32_t>(s + 0x10)++;
        if (m.at<int32_t>(s) == 0xb) {
            // an area shot (weapon 0xb) hurts every unit of every ship whose centre is
            // within a third of the shot's sprite size (+0x14 of its sprite, set by
            // UpdateTypeSprites: the scaled size, compared with the unscaled distance),
            // each step of its life: ApplyDamageToShip(ship, unit, hits, source) with
            // hits = ftol(float(damage vs the ship's class * shot +8) * shot +0xc)
            const uint32_t sp = m.at<uint32_t>(type + 0x3c) + static_cast<uint32_t>(k) * 0x4c;
            for (int j = 0; j < m.at<int32_t>(battle + 0xc28); j++) {
                const uint32_t o = m.at<uint32_t>(battle + 0xc20) + static_cast<uint32_t>(j) * 600;
                if (!m.at<uint8_t>(o))
                    continue;
                const float dist = vec3_distance(&m.at<float>(o + 0x44), &m.at<float>(sp));
                if (!(d(m.at<float>(sp + 0x14)) / 3.0 > dist))
                    continue;
                for (int i = 0; i < m.at<int32_t>(o + 0x1b0); i++) {
                    const int raw = mul32(m.at<int32_t>(rec + 8 + static_cast<uint32_t>(m.at<int32_t>(o + 8)) * 4), m.at<int32_t>(s + 8));
                    const int hits = ftol(d(f32(static_cast<double>(raw))) * m.at<float>(s + 0xc));
                    apply_damage_to_ship(game, battle, o, i, hits, m.at<uint32_t>(s + 0x14));
                }
            }
        }
        if (m.at<int32_t>(s) == 0xc && m.at<int32_t>(s + 0x1c) == 0)
            lightning_damage(game, battle, s);
        int life = m.at<int32_t>(rec + 0x4c);
        if (m.at<int32_t>(s + 0x1c) == 3)
            life *= 10;
        if (m.at<int32_t>(s + 0x10) > life)
            m.at<uint32_t>(s + 0x14) = 0;
        if (m.at<int32_t>(s) == 0xc && m.at<int32_t>(s + 0x1c) == 0 && m.at<uint32_t>(s + 0x14) != 0)
            lightning_spread(game, battle, s);
        if (m.at<uint8_t>(s + 0x65) && m.at<int32_t>(s + 0x1c) == 0 && m.at<uint32_t>(s + 0x14) != 0 &&
            (!m.at<uint8_t>(m.at<uint32_t>(s + 0x14)) || !m.at<uint8_t>(m.at<uint32_t>(s + 0x18))))
            m.at<uint32_t>(s + 0x14) = 0;
        // an ended shot frees its sounds (none in the port: +0x74..+0x7c stay -1) and bolts
        if (m.at<uint32_t>(s + 0x14) == 0 && m.at<int32_t>(s) == 0xc)
            for (uint32_t i = 0; i < 7; i++)
                drop_bolt(game, s + 0x8c + i * 4);
    }
}

// ShotEffects_UpdateTypeSprites (0x57e5b0)(type, index): each idle shot's sprite (+0x3c
// list, 0x4c each) gets +0x14 = 0; a shot in flight places its sprite and trail.
void update_type_sprites(Game& game, uint32_t battle, uint32_t type, int index)
{
    auto& m = game.mem;
    if (!m.at<uint8_t>(type))
        return;
    const bool no_frames = m.at<float>(type + 0x24) == 0.0f;
    const float scale = m.at<float>(battle + 0x1fd8);
    for (int k = 0; k < m.at<int32_t>(type + 0x14); k++) {
        const uint32_t s = m.at<uint32_t>(type + 0x74) + static_cast<uint32_t>(k) * 0xa8;
        const uint32_t sp = m.at<uint32_t>(type + 0x3c) + static_cast<uint32_t>(k) * 0x4c;
        const uint32_t src = m.at<uint32_t>(s + 0x14);
        if (src == 0) {
            m.at<uint32_t>(sp + 0x14) = 0;
            continue;
        }
        const int weapon = m.at<int32_t>(s);
        const int kind = m.at<int32_t>(s + 0x1c);
        if (m.at<int32_t>(type + 0x2c) == 8) {
            if (kind == 0) {
                const uint32_t t = m.at<uint32_t>(s + 0x18);
                for (uint32_t i = 0; i < 3; i++) {
                    m.at<float>(sp + i * 4) = f32(d(scale) * m.at<float>(src + 0x44 + i * 4));
                    m.at<float>(sp + 0x18 + i * 4) = f32(d(m.at<float>(src + 0x44 + i * 4)) - m.at<float>(t + 0x44 + i * 4));
                }
                vector_normalize(&m.at<float>(sp + 0x18));
            }
        } else {
            for (uint32_t i = 0; i < 3; i++)
                m.at<float>(sp + i * 4) = f32(d(m.at<float>(s + 0x2c + i * 4)) * scale);
        }
        const float size = f32(d(scale) * m.at<float>(type + 0x10));
        m.at<float>(sp + 0x10) = size;
        std::memcpy(m.ptr(sp + 0x18, 0x10), m.ptr(s + 0x4c, 0x10), 0x10);
        const uint32_t rec = m.at<uint32_t>(s + 0x6c);
        const int age = m.at<int32_t>(s + 0x10);
        int life = m.at<int32_t>(rec + 0x4c);
        if (kind == 3)
            life *= 10;
        const int alpha = m.at<int32_t>(0x702100 + static_cast<uint32_t>(m.at<int32_t>(rec + 0x54)) * 120);
        auto fade = [&](int from, int span) {
            const int a = (((age - from) * span) / life * (255 - alpha)) / 255 + alpha;
            return static_cast<uint32_t>(a) << 24 | 0xffffffu;
        };
        if (m.at<uint8_t>(rec + 0x5a)) {
            if (weapon != 8 && weapon != 0xb) {
                const int t = life * 9 / 10;
                m.at<uint32_t>(sp + 0xc) = age < t ? static_cast<uint32_t>(alpha) << 24 | 0xffffffu : fade(t, 2550);
            }
            if (!m.at<uint8_t>(s + 0x65)) {
                m.at<float>(sp + 0x14) = size;
            } else if (weapon == 0xb) {
                const int e = m.at<int32_t>(s + 0x68) - m.at<int32_t>(battle + 0xc4c) + age;
                const int left = life - e, a = age - e;
                const double v = a < left / 2 ? d(f32(static_cast<float>(a))) : d(f32(static_cast<float>(left))) - f32(static_cast<float>(a));
                const float w = f32(v / 20.0f);
                const double r = 80.0f - (80.0f - d(m.at<float>(type + 0x10))) * (1.0f / (d(w) + 1.0f));
                m.at<float>(sp + 0x14) = f32(r * scale);
            } else {
                const float q = f32(d(m.at<float>(m.at<uint32_t>(m.at<uint32_t>(s + 0x18) + 0x214) + 0x10)) * 1200.0f);
                const float dt = f32(d(f32(static_cast<float>(m.at<int32_t>(battle + 0xc4c) - m.at<int32_t>(s + 0x68)))) / 20.0f);
                const double r = d(q) - (0.1 / (d(dt) + 0.1)) * (d(q) - m.at<float>(type + 0x10));
                m.at<float>(sp + 0x14) = f32(r * scale);
            }
        } else if (weapon == 0xc) {
            m.at<float>(sp + 0x14) = 0.0f;
            const double c = d(f32(static_cast<float>(age))) * 255.0f / d(f32(static_cast<float>(life))) * d(f32(static_cast<float>(255 - alpha))) / 255.0f +
                             d(f32(static_cast<float>(alpha)));
            m.at<uint32_t>(sp + 0xc) = static_cast<uint32_t>(ftol(c)) << 24 | 0xffffffu;
        } else {
            const int half = life / 2;
            m.at<uint32_t>(sp + 0xc) = age < half ? static_cast<uint32_t>(alpha) << 24 | 0xffffffu : fade(half, 511);
            m.at<float>(sp + 0x14) = size;
        }
        if (no_frames) {
            m.at<float>(sp + 0x2c) = -1.0f;
        } else {
            const float f = f32(d(m.at<float>(type + 0x28)) + m.at<float>(sp + 0x2c));
            m.at<float>(sp + 0x2c) = f;
            if (f > m.at<float>(type + 0x24))
                m.at<float>(sp + 0x2c) = 0.0f;
        }
        // the trail particles (type +0x2c 1..7, with or without a scene), by their
        // rand() calls: 1 fire and smoke (5, 0.04, 0.3, 1.0), 2 three slow sparks, 3
        // five fast, 4 five scattered, 5 one green glow, 6 and 7 a glow
        switch (m.at<int32_t>(type + 0x2c)) {
        case 1:
            crt_skip(game, 1 * 8 + 4 * 7);
            break;
        case 2:
            crt_skip(game, 3 * 6);
            break;
        case 3:
        case 4:
            crt_skip(game, 5 * 6);
            break;
        case 5:
            crt_skip(game, 1);
            break;
        default:
            break;
        }
        if (index == 7 || weapon == 0xb) {
            const double a = d(f32(static_cast<float>(age))) / (index == 7 ? 3.0f : 10.0f);
            if (index == 7) {
                m.at<float>(sp + 0x18) = f32(std::sin(a));
                m.at<float>(sp + 0x1c) = f32(std::cos(a));
                vector_normalize(&m.at<float>(sp + 0x18));
            }
            if (weapon == 0xb) {
                const double b = d(f32(static_cast<float>(age))) / 10.0f;
                m.at<float>(sp + 0x18) = f32(std::sin(b));
                m.at<float>(sp + 0x1c) = f32(std::cos(b));
                vector_normalize(&m.at<float>(sp + 0x18));
            }
        }
    }
}

// the last present empire (+0xe09 list) hostile to side and with ships or wings there
// (+0xe1c & 3), -1 for none
int last_hostile_with_ships(Game& game, uint32_t battle, int side)
{
    auto& m = game.mem;
    int found = -1;
    for (int i = 0; i < m.at<int32_t>(battle + 0xe30); i++) {
        const int e = m.at<uint8_t>(battle + 0xe09 + static_cast<uint32_t>(i));
        if (m.at<uint8_t>(battle + 0xca0 + static_cast<uint32_t>(side * 19 + e)) == 1 && (m.at<uint8_t>(battle + 0xe1c + static_cast<uint32_t>(i)) & 3))
            found = e;
    }
    return found;
}

// Fighter_PickNearestShip (0x57f1e0)(empire, wing): of the empire's live visible ships
// the one with the smallest ftol(distance + 100 * damage / hull), 40 less when the
// ship's escort (+0x190) is on the wing's side; 0 for none.
uint32_t fighter_pick_nearest_ship(Game& game, uint32_t battle, int empire, uint32_t wing)
{
    auto& m = game.mem;
    int best = 0;
    uint32_t pick = 0;
    bool any = false;
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        if (!m.at<uint8_t>(o) || m.at<int32_t>(o + 0x14) != empire || m.at<uint8_t>(o + 0x1d7))
            continue;
        int w = m.at<int32_t>(o + 0x1c) != 0 ? mul32(m.at<int32_t>(o + 0x18), 100) / m.at<int32_t>(o + 0x1c) : 1;
        const uint32_t esc = m.at<uint32_t>(o + 0x190);
        if (esc != 0 && m.at<int32_t>(esc + 0x14) == m.at<int32_t>(wing + 0x70))
            w -= 40;
        const int score = ftol(d(vec3_distance(&m.at<float>(o + 0x44), &m.at<float>(wing + 4))) + d(static_cast<float>(w)));
        if (!any || score < best) {
            best = score;
            pick = o;
            any = true;
        }
    }
    return pick;
}

// Fighter_PickRandomGroup (0x57f340)(empire): one of the empire's live wings at random
// (a draw only when there is one); 0 for none.
uint32_t fighter_pick_random_group(Game& game, uint32_t battle, int empire)
{
    auto& m = game.mem;
    std::vector<int> list;
    for (int k = 0; k < m.at<int32_t>(battle + 0xc2c); k++) {
        const uint32_t w = m.at<uint32_t>(battle + 0xc24) + static_cast<uint32_t>(k) * 0xa8;
        if (m.at<uint8_t>(w) && m.at<int32_t>(w + 0x70) == empire)
            list.push_back(k);
    }
    if (list.empty())
        return 0;
    const int r = game.rng.draw(6, 0, static_cast<int>(list.size()) - 1);
    return m.at<uint32_t>(battle + 0xc24) + static_cast<uint32_t>(list[static_cast<std::size_t>(r)]) * 0xa8;
}

void fighter_target_ship(Game& game, uint32_t wing, uint32_t ship)
{
    auto& m = game.mem;
    m.at<uint32_t>(wing + 0x34) = ship;
    std::memcpy(m.ptr(wing + 0x14, 12), m.ptr(ship + 0x44, 12), 12);
    m.at<int32_t>(wing + 0x60) = 1;
    m.at<int32_t>(wing + 0x38) = 1;
}

void fighter_target_wing(Game& game, uint32_t wing, uint32_t other)
{
    auto& m = game.mem;
    m.at<uint32_t>(wing + 0x34) = other;
    std::memcpy(m.ptr(wing + 0x14, 12), m.ptr(other + 4, 12), 12);
    m.at<int32_t>(wing + 0x60) = 1;
    m.at<int32_t>(wing + 0x38) = 2;
}

// Fighter_AI_Update (0x57f5d0)(wing): a wing (+0x60 its state, +0x34 its target, +0x38
// the target's kind: 1 a ship, 2 a wing) that is idle and not closing in (+0x58 its
// distance, +0x5c the last one) draws 0..99 against its side's attack share (+0x40):
// below, the nearest ship of the last hostile empire, else one of its wings; at or
// above, the other way round. Closing in on its target within its size + 20 (a wing:
// 8), it flies on past it by as much again, with up to 1 of noise (state 2); in state 2
// within 7 it turns idle. A target ship that retreats, dies or hides is dropped.
void fighter_ai_update(Game& game, uint32_t battle, uint32_t wing)
{
    auto& m = game.mem;
    const bool closing = m.at<float>(wing + 0x58) < m.at<float>(wing + 0x5c);
    const int state = m.at<int32_t>(wing + 0x60);
    if (state == 0) {
        if (!closing) {
            const int side = m.at<int32_t>(wing + 0x70);
            const int r = game.rng.draw(6, 0, 99);
            if (r < m.at<int32_t>(battle + 0x40 + static_cast<uint32_t>(side) * 0x6c)) {
                const uint32_t ship = fighter_pick_nearest_ship(game, battle, last_hostile_with_ships(game, battle, side), wing);
                if (ship != 0) {
                    fighter_target_ship(game, wing, ship);
                } else {
                    const uint32_t other = fighter_pick_random_group(game, battle, last_hostile_with_ships(game, battle, side));
                    if (other != 0)
                        fighter_target_wing(game, wing, other);
                }
            } else {
                const uint32_t other = fighter_pick_random_group(game, battle, last_hostile_with_ships(game, battle, side));
                if (other != 0) {
                    fighter_target_wing(game, wing, other);
                } else {
                    const uint32_t ship = fighter_pick_nearest_ship(game, battle, last_hostile_with_ships(game, battle, side), wing);
                    if (ship != 0)
                        fighter_target_ship(game, wing, ship);
                }
            }
        }
    } else if (state == 1) {
        if (closing) {
            const int kind = m.at<int32_t>(wing + 0x38);
            const uint32_t t = m.at<uint32_t>(wing + 0x34);
            float reach;
            if (kind == 1)
                reach = f32(d(m.at<float>(m.at<uint32_t>(t + 0x214) + 0x10)) * 1024.0 + 20.0);
            else if (kind == 2)
                reach = 8.0f;
            else
                throw std::logic_error("Fighter_AI_Update: a wing closing in without a target kind (the reach is the wing's pointer as a float)");
            if (m.at<float>(wing + 0x58) < reach) {
                float target[3];
                std::memcpy(target, m.ptr(kind == 1 ? t + 0x44 : t + 4, 12), 12);
                const float pos[3] = {m.at<float>(wing + 4), m.at<float>(wing + 8), m.at<float>(wing + 0xc)};
                float off[3];
                subtract(target, pos, off);
                for (int a = 0; a < 3; a++) {
                    const int q = game.rng.draw(6, -100, 100) / 60;
                    off[a] = f32(d(static_cast<float>(q)) + off[a]);
                }
                m.at<float>(wing + 0x14) = f32(d(pos[0]) + off[0]);
                m.at<int32_t>(wing + 0x60) = 2;
                m.at<float>(wing + 0x18) = f32(d(pos[1]) + off[1]);
                m.at<float>(wing + 0x1c) = f32(d(pos[2]) + off[2]);
            }
        }
    } else if (state == 2 && m.at<float>(wing + 0x58) < 7.0f) {
        m.at<int32_t>(wing + 0x60) = 0;
        m.at<int32_t>(wing + 0x38) = 0;
        m.at<uint32_t>(wing + 0x34) = 0;
    }
    const uint32_t t = m.at<uint32_t>(wing + 0x34);
    if (t != 0 && m.at<int32_t>(wing + 0x38) == 1 && (m.at<uint8_t>(t + 0x1d4) || !m.at<uint8_t>(t) || m.at<uint8_t>(t + 0x1d7))) {
        m.at<int32_t>(wing + 0x60) = 0;
        m.at<int32_t>(wing + 0x38) = 0;
        m.at<uint32_t>(wing + 0x34) = 0;
    }
}

// Fighter_Steer (0x57ef30)(wing): toward its target (state 1) or its destination
// (+0x14); +0x58 the distance (the last in +0x5c); the heading (+0x40) turns toward the
// direction by the squared difference, at most 0.08 (+0x50).
void fighter_steer(Game& game, uint32_t wing)
{
    auto& m = game.mem;
    float dv[3];
    const uint32_t t = m.at<uint32_t>(wing + 0x34);
    const int kind = m.at<int32_t>(wing + 0x38);
    const float* pos = &m.at<float>(wing + 4);
    if (m.at<int32_t>(wing + 0x60) == 1 && t != 0 && kind != 0) {
        if (kind == 1)
            for (int a = 0; a < 3; a++)
                dv[a] = m.at<float>(t + 0x44 + static_cast<uint32_t>(a) * 4) - pos[a];
        else if (kind == 2)
            for (int a = 0; a < 3; a++)
                dv[a] = m.at<float>(t + 4 + static_cast<uint32_t>(a) * 4) - pos[a];
        else
            throw std::logic_error("Fighter_Steer: a target of an unknown kind (the direction is stack garbage)");
    } else {
        for (int a = 0; a < 3; a++)
            dv[a] = m.at<float>(wing + 0x14 + static_cast<uint32_t>(a) * 4) - pos[a];
    }
    m.at<float>(wing + 0x5c) = m.at<float>(wing + 0x58);
    m.at<float>(wing + 0x58) = magnitude(dv);
    float n[3];
    vector3_normalize(dv, n);
    float* dir = &m.at<float>(wing + 0x40);
    float e[3];
    for (int a = 0; a < 3; a++)
        e[a] = n[a] - dir[a];
    const float sq = f32(d(e[2]) * e[2] + d(e[1]) * e[1] + d(e[0]) * e[0]);
    float k = sq;
    if (sq > 0.08)
        k = 0.08f;
    if (x87_ne(sq, 0.0))
        for (int a = 0; a < 3; a++)
            dir[a] = f32(d(k) * e[a] + dir[a]);
    m.at<float>(wing + 0x50) = sq;
}

// FighterGroup_TryFire (0x57fbe0)(wing): a wing whose target (a ship of another side,
// or a wing) is nearer than 35 and ahead of it (heading within 0.6 of the direction)
// fires when its reload (+0x68) is out and reloads to the weapon's period plus a
// random third.
void fighter_try_fire(Game& game, uint32_t battle, uint32_t wing)
{
    auto& m = game.mem;
    for (int kind = 1; kind <= 2; kind++) {
        if (m.at<int32_t>(wing + 0x38) != kind)
            continue;
        const uint32_t t = m.at<uint32_t>(wing + 0x34);
        if (!m.at<uint8_t>(t) || m.at<int32_t>(t + (kind == 1 ? 0x14 : 0x70)) == m.at<int32_t>(wing + 0x70))
            continue;
        float dv[3];
        subtract(&m.at<float>(wing + 4), &m.at<float>(t + (kind == 1 ? 0x44 : 4)), dv);
        if (!(magnitude(dv) < 35.0f))
            continue;
        vector_normalize(dv);
        for (int a = 0; a < 3; a++)
            dv[a] = dv[a] - m.at<float>(wing + 0x40 + static_cast<uint32_t>(a) * 4);
        if (!(magnitude(dv) < 0.6) || m.at<int32_t>(wing + 0x68) > 0)
            continue;
        const int weapon = m.at<int32_t>(wing + 0x78) + 0x1e;
        process_ship_weaponry(game, battle, m.at<int32_t>(wing + 0x70), wing + 4, kind == 1 ? 1 : 5, wing, t, weapon,
                              kind == 1 ? 1 : m.at<int32_t>(wing + 0x80));
        const int reload = m.at<int32_t>(0x703e6c + static_cast<uint32_t>(m.at<int32_t>(wing + 0x78)) * 0x5c);
        m.at<int32_t>(wing + 0x68) = game.rng.draw(6, 0, reload / 3 - 1) + reload;
    }
}

// FighterGroup_Update (0x57ff40)(battle): each live wing thinks, steers, eases its speed
// (+0x54) toward 0.5 + 0.025 * (its index % 5) (seven times that when retreating) by at
// most 0.1, moves along its heading, and fires when its reload is out; +0x64 = 3..5.
void fighter_group_update(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    for (int k = 0; k < m.at<int32_t>(battle + 0xc2c); k++) {
        const uint32_t w = m.at<uint32_t>(battle + 0xc24) + static_cast<uint32_t>(k) * 0xa8;
        if (m.at<uint8_t>(w)) {
            fighter_ai_update(game, battle, w);
            fighter_steer(game, w);
            float t = f32(d(static_cast<float>(k % 5)) * 0.025f + 0.5f);
            if (m.at<uint8_t>(w + 0x88))
                t = f32(d(t) * 7.0);
            float dv = f32(d(t) - m.at<float>(w + 0x54));
            if (dv > 0.1)
                dv = 0.1f;
            if (x87_lt(dv, -0.1))
                dv = -0.1f;
            m.at<float>(w + 0x54) = f32(d(dv) + m.at<float>(w + 0x54));
            vector_normalize(&m.at<float>(w + 0x40));
            const float sp = m.at<float>(w + 0x54);
            m.at<float>(w + 0x24) = f32(d(sp) * m.at<float>(w + 0x40));
            m.at<float>(w + 0x28) = f32(d(m.at<float>(w + 0x44)) * sp);
            m.at<float>(w + 0x2c) = f32(d(m.at<float>(w + 0x48)) * sp);
            m.at<int32_t>(w + 0x64) = game.rng.draw(6, 0, 2) + 3;
            if (m.at<int32_t>(w + 0x68) <= 0)
                fighter_try_fire(game, battle, w);
            m.at<int32_t>(w + 0x68)--;
            m.at<int32_t>(w + 0x64)--;
            m.at<float>(w + 4) = f32(d(m.at<float>(w + 0x24)) + m.at<float>(w + 4));
            m.at<float>(w + 8) = f32(d(m.at<float>(w + 8)) + m.at<float>(w + 0x28));
            m.at<float>(w + 0xc) = f32(d(m.at<float>(w + 0x2c)) + m.at<float>(w + 0xc));
        }
        if (lightning_jump_step(game, w, w + 0x90, w + 4)) {
            // it kills an eighth of the damage vs class 1 over the wing's +0x84, 1 at least
            int n = std::max(m.at<int32_t>(0x7037fc) / 8, 1); // g_SpaceWeapon_Damage_DestructorVsClass1
            n = std::min(std::max(n / m.at<int32_t>(w + 0x84), 1), m.at<int32_t>(w + 0x80));
            if (n != 0)
                remove_ship_group(game, battle, w, n, 1, 1);
        }
    }
}

// SpaceBattle_UpdateShotSprites (0x5801f0)(battle): each wing's sprite (+0x15cc list of
// its kind +0xa0, entry +0xa4, 0x4c each) follows it, scaled by +0x1fd8; a dead wing's
// (or the one g_SpaceBattle_ShotCamHidden names) gets +0x14 = 0. For the screen.
void update_shot_sprites(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    for (int k = 0; k < m.at<int32_t>(battle + 0xc2c); k++) {
        const uint32_t w = m.at<uint32_t>(battle + 0xc24) + static_cast<uint32_t>(k) * 0xa8;
        const uint32_t sp = m.at<uint32_t>(battle + 0x15cc + m.at<uint32_t>(w + 0xa0) * 4) + m.at<uint32_t>(w + 0xa4) * 0x4c;
        if (!m.at<uint8_t>(w) || k == m.at<int32_t>(0x707e3c)) {
            m.at<uint32_t>(sp + 0x14) = 0;
            continue;
        }
        const float sc = m.at<float>(battle + 0x1fd8);
        m.at<float>(sp) = f32(d(m.at<float>(w + 4)) * sc);
        m.at<float>(sp + 4) = f32(d(m.at<float>(w + 8)) * sc);
        std::memcpy(m.ptr(sp + 0x18, 16), m.ptr(w + 0x40, 16), 16);
        m.at<float>(sp + 8) = f32(d(m.at<float>(w + 0xc)) * sc);
        m.at<uint32_t>(sp + 0x28) = 0;
        m.at<float>(sp + 0x14) = f32(d(m.at<float>(sp + 0x10)) * sc);
    }
}

// SpaceBattle_AnimateDebris (0x57b840): the 40 debris pieces of the scene, only with
// one, fly for 80 steps (their count +0x18 decides which slots are free, and so the
// rand() calls of SpaceBattle_SpawnDebris); moving and fading them is the screen's
void animate_debris(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    if (!m.at<uint8_t>(battle + 0x1f7c))
        return;
    for (uint32_t i = 0; i < 40; i++) {
        int32_t& flown = m.at<int32_t>(battle + 0x2070 + i * 0x1c);
        if (flown != 0 && ++flown > 0x50)
            flown = 0;
    }
}

// RemoveShipGroupFromSpaceBattle (0x57c7b0)(wing, n, sound, remove_units), thiscall on
// the battle: n fighters of the wing die (the explosion sound only in the scene); with
// remove_units the owner fleet (+0x7c) loses n of the wing's design (+0x6c) and is
// deleted once it has neither ships nor tanks (+0x54, +0x58). A wing left without
// fighters (+0x80) dies and drops its beam effect (+0x90, +0x94). The list of present
// empires is rebuilt.
void remove_ship_group(Game& game, uint32_t battle, uint32_t wing, int n, int sound, int remove_units)
{
    auto& m = game.mem;
    if (sound)
        explosion_flash(game, battle);
    if (remove_units) {
        const int fleet = m.at<int32_t>(wing + 0x7c);
        if (fleet < 0)
            unported_step("RemoveShipGroupFromSpaceBattle (a planet's wing: the fleet record at a negative index)");
        tanks_delete(game, fleet, m.at<int32_t>(wing + 0x6c), n);
        if (field<int32_t>(game.fleet(fleet), 0x54) == 0 && field<int32_t>(game.fleet(fleet), 0x58) == 0)
            fleet_delete(game, fleet);
    }
    const int left = m.at<int32_t>(wing + 0x80) - n;
    m.at<int32_t>(wing + 0x80) = left;
    if (left == 0) {
        m.at<uint8_t>(wing) = 0;
        if (m.at<uint32_t>(wing + 0x90) != 0) {
            drop_bolt(game, wing + 0x90);
            m.at<uint32_t>(wing + 0x94) = 0;
        }
    }
    reset_battle_state(game, battle);
}

void toggle_ship_selection(Game& game, uint32_t battle, int k);

// SpaceBattle_DetachUnit (0x57b980)(object, i), thiscall on the battle: the object's
// i-th unit (+0x28 list) leaves its owner. A planet's unit (negative, -n: the n-th of
// the planet's orbit list, +0x100 words, count +0x114) only in a battle at a planet
// (+0xc8c, planet +0x1f78): the list closes up and the count drops. A fleet's ship is
// freed (Fleet_RemoveUnit); a fleet left with neither ships nor tanks (+0x54, +0x58) is
// deleted, and its entry in the battle's fleet list (+0xe80, 0x30 each, count +0x1420)
// gets +0x1c = 2 when the object was retreating (+0x1d4), else 1. (Ghidra shows both
// stores; the code takes one or the other.)
void detach_unit(Game& game, uint32_t battle, uint32_t o, int i)
{
    auto& m = game.mem;
    const int u = m.at<int32_t>(m.at<uint32_t>(o + 0x28) + static_cast<uint32_t>(i) * 4);
    if (u < 0) {
        const int p = m.at<int32_t>(battle + 0x1f78);
        if (m.at<int32_t>(battle + 0xc8c) == 0 || p == 0)
            return;
        const uint32_t rec = g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize;
        int n = -u;
        if (n <= m.at<int32_t>(rec + 0x114) - 1) {
            do {
                m.at<int16_t>(rec + 0xfe + static_cast<uint32_t>(n) * 2) = m.at<int16_t>(rec + 0x100 + static_cast<uint32_t>(n) * 2);
                n++;
            } while (n <= m.at<int32_t>(rec + 0x114) - 1);
        }
        m.at<int32_t>(rec + 0x114)--;
        return;
    }
    const int fleet = field<int16_t>(game.fleet_unit(u), 0);
    fleet_remove_unit(game, u);
    if (field<int32_t>(game.fleet(fleet), 0x54) != 0 || field<int32_t>(game.fleet(fleet), 0x58) != 0)
        return;
    fleet_delete(game, fleet);
    const int n = m.at<int32_t>(battle + 0x1420);
    int j = 0;
    while (j < n && m.at<int32_t>(battle + 0xea0 + static_cast<uint32_t>(j) * 0x30) != fleet)
        j++;
    if (j < n)
        m.at<int32_t>(battle + 0xe80 + static_cast<uint32_t>(j) * 0x30 + 0x1c) = m.at<uint8_t>(o + 0x1d4) ? 2 : 1;
}

// RemoveShipFromSpaceBattle (0x57ba90)(object, i, killer, count_kill, remove_units),
// thiscall on the battle; the killer is not read. With remove_units the owner's losses
// (+0x58 + empire * 0x6c) first grow by the value (design +0x2c) of every ship of the
// object (a planet's object: by its weapons' +0x28), whichever of them dies. An object of
// one ship, or without remove_units, dies: alive 0, its model dropped (+0x244, +0x248;
// the screen's), +0x17c counted with count_kill, taken out of the selection (+0x181;
// +0x15ac, +0x15b0, +0x15c0 for the player's, a recount when it was the one shown),
// +0xc50 = +0xc58, and with remove_units its unit i leaves (count +0x1b0 down). Otherwise
// one ship goes: unit i leaves and the list closes up; the damage (+0x18) and each
// weapon's +8 count (1 to 0, otherwise at least 1) scale by count/(count + 1).
void remove_ship_from_battle(Game& game, uint32_t battle, uint32_t o, int i, int count_kill, int remove_units)
{
    auto& m = game.mem;
    const int empire = m.at<int32_t>(o + 0x14);
    if (remove_units && empire != 0) {
        const uint32_t list = m.at<uint32_t>(o + 0x28);
        int32_t& lost = m.at<int32_t>(battle + 0x58 + static_cast<uint32_t>(empire) * 0x6c);
        if (m.at<int32_t>(list) < 0) {
            for (int k = 0; k < m.at<int32_t>(o + 0x218); k++)
                lost += m.at<int32_t>(m.at<uint32_t>(o + 0x21c) + static_cast<uint32_t>(k) * 0x70 + 0x28);
        } else {
            for (int k = 0; k < m.at<int32_t>(o + 0x1b0); k++) {
                const int u = m.at<int32_t>(list + static_cast<uint32_t>(k) * 4);
                if (u >= 0)
                    lost += field<int32_t>(unit_design(game, empire, field<int16_t>(game.fleet_unit(u), 2)), 0x2c);
            }
        }
    }
    if (m.at<int32_t>(o + 0x1b0) == 1 || !remove_units) {
        m.at<uint8_t>(o) = 0;
        if (m.at<uint32_t>(o + 0x244) != 0) {
            drop_bolt(game, o + 0x244);
            m.at<uint32_t>(o + 0x248) = 0;
        }
        if (count_kill)
            m.at<int32_t>(o + 0x17c)++;
        if (m.at<uint8_t>(o + 0x181)) {
            m.at<int32_t>(battle + 0x15ac)--;
            m.at<uint8_t>(o + 0x181) = 0;
            m.at<int32_t>(battle + 0x15b0)--;
            if (m.at<int32_t>(o + 0x14) == m.at<int32_t>(battle + 0xc3c))
                m.at<int32_t>(battle + 0x15c0)--;
            if (m.at<int32_t>(battle + 0x15bc) == 1 && m.at<int32_t>(battle + 0x15b8) == m.at<int32_t>(o + 0x19c))
                count_selection(game, battle);
        }
        m.at<int32_t>(battle + 0xc50) = m.at<int32_t>(battle + 0xc58);
        if (remove_units && m.at<int32_t>(o + 0x14) != 0) {
            m.at<int32_t>(o + 0x1b0)--;
            detach_unit(game, battle, o, i);
        }
    } else if (m.at<int32_t>(o + 0x14) != 0) {
        detach_unit(game, battle, o, i);
        const int c = --m.at<int32_t>(o + 0x1b0);
        const uint32_t list = m.at<uint32_t>(o + 0x28);
        for (int k = i; k < c; k++)
            m.at<int32_t>(list + static_cast<uint32_t>(k) * 4) = m.at<int32_t>(list + static_cast<uint32_t>(k + 1) * 4);
        const float ratio = f32(d(f32(static_cast<double>(c))) / f32(static_cast<double>(c + 1)));
        m.at<int32_t>(o + 0x18) = ftol(d(f32(static_cast<double>(m.at<int32_t>(o + 0x18)))) * ratio);
        for (int k = 0; k < m.at<int32_t>(o + 0x218); k++) {
            int32_t& v = m.at<int32_t>(m.at<uint32_t>(o + 0x21c) + static_cast<uint32_t>(k) * 0x70 + 8);
            if (v == 1) {
                v = 0;
            } else {
                v = ftol(d(f32(static_cast<double>(v))) * ratio);
                if (v == 0)
                    v = 1;
            }
        }
    }
    reset_battle_state(game, battle);
}

namespace {

// Fleet_StepTowardHome (0x5c1e60)(fleet): a fleet of an empire (+0x15 not 0xff) moves 6
// toward its empire's home (g_AI_HomeX/Y): the offsets as floats, their ftol squares'
// sum's square root plus 0.001 as the length.
void fleet_step_toward_home(Game& game, int fleet)
{
    auto& m = game.mem;
    uint8_t* F = game.fleet(fleet); // g_Fleets
    const uint8_t e = F[0x15];
    if (e == 0xff)
        return;
    const float dx = f32(d(static_cast<float>(m.at<int32_t>(0x9ff6e8 + e * 4u))) - field<float>(F, 0x30));
    const float dy = f32(d(static_cast<float>(m.at<int32_t>(0x9ff734 + e * 4u))) - field<float>(F, 0x34));
    const int ix = ftol(dx), iy = ftol(dy);
    const float len = f32(std::sqrt(static_cast<double>(iy * iy + ix * ix)) + 0.001);
    field<float>(F, 0x30) = f32(d(dx) * 6.0 / len + field<float>(F, 0x30));
    field<float>(F, 0x34) = f32(d(dy) * 6.0 / len + field<float>(F, 0x34));
}

// SpaceBattle_ProcessRetreat (0x58c930)(empire), thiscall on the battle. Unless it is the
// player's side in a story battle that forbids it (g_StoryBattle_NoPlayerRetreat), a side
// that may retreat (+0x68) does:
//  - each of its live ships (+0x1c8) that is not a carried one (+0x1c0), not already
//    retreating (+0x1d4) and not held (+0x1c4), and whose model can move (+0x14), starts
//    retreating: +0x1d4 = 1, +0x1d0 = (0..2 on stream 6) == 0 (it may jump away); it
//    leaves the selection;
//  - each of its fighter wings (+0xc24, 0xa8 each; owner +0x70) not yet leaving (+0x88)
//    flies 600 away from the battle's centre (+0x1fb4; along x when on it), state 3
//    (+0x60), +0x89 = (0..2 on stream 6) == 0;
//  - either marks +0x2de0 (the player's side) or +0x2de1 (another); then each of the
//    side's fleets in the battle (+0xe9c, 0x30 each, +0x1420 of them) not yet at state 2
//    steps toward its home and gets state 2. The speech that follows is the screen's.
void process_retreat(Game& game, uint32_t battle, int empire)
{
    auto& m = game.mem;
    const int player_side = m.at<int32_t>(battle + 0xc3c);
    if ((empire == player_side && m.at<int32_t>(0xba1430) != 0) || !m.at<uint8_t>(battle + 0x68 + static_cast<uint32_t>(empire) * 0x6c))
        return;
    auto mark = [&] { m.at<uint8_t>(battle + (empire == player_side ? 0x2de0 : 0x2de1)) = 1; };
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        if (!m.at<uint8_t>(o) || m.at<int32_t>(o + 0x1c8) != empire || m.at<int32_t>(o + 0x1c0) != 0 || m.at<uint8_t>(o + 0x1d4) ||
            m.at<int32_t>(o + 0x1c4) != 0 || m.at<float>(m.at<uint32_t>(o + 0x214) + 0x14) == 0.0f)
            continue;
        m.at<uint8_t>(o + 0x1d4) = 1;
        m.at<int32_t>(o + 0x1d0) = game.rng.draw(6, 0, 2) < 1 ? 1 : 0;
        if (m.at<uint8_t>(o + 0x181)) {
            m.at<int32_t>(battle + 0x15ac)--;
            m.at<uint8_t>(o + 0x181) = 0;
            m.at<int32_t>(battle + 0x15b0)--;
            if (m.at<int32_t>(o + 0x14) == player_side)
                m.at<int32_t>(battle + 0x15c0)--;
            if (m.at<int32_t>(battle + 0x15bc) == 1 && m.at<int32_t>(battle + 0x15b8) == m.at<int32_t>(o + 0x19c))
                count_selection(game, battle);
        }
        mark();
    }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc2c); k++) {
        const uint32_t w = m.at<uint32_t>(battle + 0xc24) + static_cast<uint32_t>(k) * 0xa8;
        if (!m.at<uint8_t>(w) || m.at<int32_t>(w + 0x70) != empire || m.at<uint8_t>(w + 0x88))
            continue;
        float dir[3];
        subtract(&m.at<float>(battle + 0x1fb4), &m.at<float>(w + 4), dir);
        if (magnitude(dir) == 0.0f) {
            dir[0] = 1.0f;
            dir[1] = dir[2] = 0.0f;
        }
        vector_normalize(dir);
        zero(game, w + 0x34, 8);
        m.at<int32_t>(w + 0x60) = 3;
        m.at<uint8_t>(w + 0x88) = 1;
        for (uint32_t a = 0; a < 3; a++)
            m.at<float>(w + 0x14 + a * 4) = f32(d(dir[a]) * 600.0 + m.at<float>(w + 4 + a * 4));
        m.at<uint8_t>(w + 0x89) = game.rng.draw(6, 0, 2) < 1 ? 1 : 0;
        m.at<int32_t>(w + 0x8c) = 0;
        mark();
    }
    if (m.at<uint8_t>(battle + 0x2de0) || m.at<uint8_t>(battle + 0x2de1)) {
        bool leaves = false;
        for (int k = 0; k < m.at<int32_t>(battle + 0x1420); k++) {
            const uint32_t e = battle + 0xe9c + static_cast<uint32_t>(k) * 0x30;
            const int fleet = m.at<int32_t>(e + 4);
            if (game.fleet(fleet)[0x15] == static_cast<uint8_t>(empire) && m.at<int32_t>(e) != 2) {
                fleet_step_toward_home(game, fleet);
                m.at<int32_t>(e) = 2;
                leaves = true;
            }
        }
        if (leaves)
            battle_speech(game, battle, 1, empire == m.at<int32_t>(battle + 0xc3c) ? 3 : 10);
    }
}

} // namespace

void space_battle_speech_frame(Game& game)
{
    int32_t& frames = game.mem.at<int32_t>(0xad2580); // g_SpaceBattleSpeech_CooldownTick
    if (++frames <= 10)
        return;
    frames = 0;
    for (auto& voice : game.battle_speech_rest)
        for (int8_t& rest : voice)
            if (rest > 0)
                rest--;
}

// ApplyDamageToShip (0x57bd30)(object, i, hits, killer), thiscall on the battle. Unless
// the battle's +0xc54 is set (then nothing is taken), the shield (+0x20 taken of +0x24)
// soaks what it has room for and the rest goes on the hull (+0x18). Then, with left =
// float(hull +0x1c - damage +0x18) after the hit:
//  - one ship: left < 0 kills it (ship i); a ship (kind < 8) whose damage + 2 * hits
//    passes its hull and is over 0.9 of it draws 0..2 (stream 6) for a cry on the screen;
//  - more ships: left < 0 or damage > hull kills them all (ship 0 each time);
//    otherwise hits / (hull / +0x1b4) ships die: one is ship i; several are ship
//    0 each; none, while damage / hull is above 1.5 / count, still kills ship i.
void apply_damage_to_ship(Game& game, uint32_t battle, uint32_t o, int i, int hits, uint32_t killer)
{
    (void)killer;
    auto& m = game.mem;
    if (m.at<int32_t>(battle + 0xc54) == 0) {
        const int room = m.at<int32_t>(o + 0x24) - m.at<int32_t>(o + 0x20);
        if (room > 0) {
            if (room < hits) {
                m.at<int32_t>(o + 0x20) += room;
                hits -= room;
            } else {
                m.at<int32_t>(o + 0x20) += hits;
                hits = 0;
            }
        }
        m.at<int32_t>(o + 0x18) += hits;
    }
    const int hull = m.at<int32_t>(o + 0x1c);
    const float left = f32(static_cast<double>(hull - m.at<int32_t>(o + 0x18)));
    const int count = m.at<int32_t>(o + 0x1b0);
    if (count == 1) {
        const int voice = m.at<int32_t>(o + 0x19c) % 3 + 1;
        if (left < 0.0f) {
            if (m.at<int32_t>(o + 8) < 8) // its captain's last words
                battle_speech(game, battle, voice, m.at<int32_t>(o + 0x14) == m.at<int32_t>(battle + 0xc3c) ? 7 : 9);
            remove_ship_from_battle(game, battle, o, i, 1, 1);
            return;
        }
        if (m.at<int32_t>(o + 8) >= 8)
            return;
        const int dmg = m.at<int32_t>(o + 0x18);
        if (dmg + 2 * hits <= hull)
            return;
        if (!(d(f32(static_cast<double>(dmg))) / f32(static_cast<double>(hull)) > 0.9))
            return;
        if (game.rng.draw(6, 0, 2) == 0)
            battle_speech(game, battle, voice, 6); // a cry for help
        return;
    }
    if (left < 0.0f || m.at<int32_t>(o + 0x18) > hull) {
        for (int k = 0; k < count; k++)
            remove_ship_from_battle(game, battle, o, 0, 1, 1);
        return;
    }
    if (hull == 0 || m.at<int32_t>(o + 0x1b4) == 0 || count == 0)
        return;
    const float per = f32(d(f32(static_cast<double>(hull))) / f32(static_cast<double>(m.at<int32_t>(o + 0x1b4))));
    if (per == 0.0f)
        return;
    const int n = ftol(d(f32(static_cast<double>(hits))) / per);
    if (n < 1) {
        const double ratio = d(f32(static_cast<double>(m.at<int32_t>(o + 0x18)))) / f32(static_cast<double>(hull));
        if (1.5 / static_cast<double>(count) < ratio)
            remove_ship_from_battle(game, battle, o, i, 1, 1);
    } else if (n == 1) {
        remove_ship_from_battle(game, battle, o, i, 1, 1);
    } else {
        for (int k = 0; k < n; k++)
            remove_ship_from_battle(game, battle, o, 0, 1, 1);
    }
}

// Projectile_HitTarget (0x57c240)(shot), thiscall on the battle: the shot (+0x18 target
// object) hits a ship that is alive and not retreating (+0x1d4); the 9 and 10 weapons do
// nothing to a structure (kind +8 >= 8). One of the object's ships is drawn (0..count-1,
// stream 6). The damage is ftol(float(record[+8 + kind * 4] * level) * shot damage),
// divided by (4 - |facing - direction|^2) / 4 + 1 (the facing +0x110 against the shot's
// normalized direction +0x4c: from behind does up to double), at least 1. A beam (record
// +0x5a) stops on the target (velocity and speed 0, stuck, at its position, stick tick
// +0xc4c); other shots make an explosion (rand(), the screen's). Weapon 9 stuns
// (+0x1c0 = life +0x4c - age, the turn +0x154..+0x15c zeroed) unless it already is (the
// shot loses its source); weapon 10 takes the ship over (owner = the shot's empire,
// unselected when it was the player's and selected; +0x1c4 the same way; +0x15c = 1).
// A planet gun's shot (kind 2) counts a hit on its gun (+0x10, +0x88). The damage is
// applied with the killer when a ship shot it (kind 0). A shot that is not a beam is
// spent (+0x14 = 0).
void projectile_hit_target(Game& game, uint32_t battle, uint32_t s)
{
    auto& m = game.mem;
    const uint32_t o = m.at<uint32_t>(s + 0x18);
    const uint32_t rec = m.at<uint32_t>(s + 0x6c);
    if (!m.at<uint8_t>(o) || m.at<uint8_t>(o + 0x1d4)) {
        if (!m.at<uint8_t>(rec + 0x5a))
            m.at<uint32_t>(s + 0x14) = 0;
        return;
    }
    if (m.at<int32_t>(o + 8) >= 8 && (m.at<int32_t>(s) == 9 || m.at<int32_t>(s) == 0xa)) {
        m.at<uint32_t>(s + 0x14) = 0;
        return;
    }
    const int ship = game.rng.draw(6, 0, m.at<int32_t>(o + 0x1b0) - 1);
    const int raw = m.at<int32_t>(rec + 8 + static_cast<uint32_t>(m.at<int32_t>(o + 8)) * 4) * m.at<int32_t>(s + 8);
    const int damage = ftol(d(f32(static_cast<double>(raw))) * m.at<float>(s + 0xc));
    float dir[4], facing[4], diff[3];
    std::memcpy(dir, &m.at<float>(s + 0x4c), sizeof dir);
    std::memcpy(facing, &m.at<float>(o + 0x110), sizeof facing);
    vector_normalize(dir);
    subtract(dir, facing, diff);
    const float sq = f32(magnitude_sq(diff));
    int hits = ftol(d(f32(static_cast<double>(damage))) / ((4.0 - sq) / 4.0 + 1.0));
    if (hits < 1)
        hits = 1;
    if (!m.at<uint8_t>(rec + 0x5a)) {
        crt_skip(game, 4); // the explosion's place and size
        explosion_flash(game, battle);
    } else {
        m.at<float>(s + 0x3c) = 0.0f;
        m.at<float>(s + 0x40) = 0.0f;
        m.at<float>(s + 0x44) = 0.0f;
        m.at<float>(s + 0x60) = 0.0f;
        m.at<uint8_t>(s + 0x65) = 1;
        std::memcpy(&m.at<float>(s + 0x2c), &m.at<float>(o + 0x44), 16);
        m.at<int32_t>(s + 0x68) = m.at<int32_t>(battle + 0xc4c);
    }
    if (m.at<int32_t>(s) == 9) {
        if (m.at<int32_t>(o + 0x1c0) != 0) {
            m.at<uint32_t>(s + 0x14) = 0;
        } else {
            m.at<int32_t>(o + 0x15c) = 0;
            m.at<int32_t>(o + 0x154) = 0;
            m.at<int32_t>(o + 0x158) = 0;
            m.at<int32_t>(o + 0x1c0) = m.at<int32_t>(rec + 0x4c) - m.at<int32_t>(s + 0x10);
        }
    }
    if (m.at<int32_t>(s) == 0xa) {
        if (m.at<int32_t>(o + 0x1c4) != 0) {
            m.at<uint32_t>(s + 0x14) = 0;
        } else {
            if (m.at<int32_t>(o + 0x14) == m.at<int32_t>(battle + 0xc3c) && m.at<uint8_t>(o + 0x181))
                toggle_ship_selection(game, battle, static_cast<int>((o - m.at<uint32_t>(battle + 0xc20)) / 600));
            m.at<int32_t>(o + 0x14) = m.at<int32_t>(s + 4);
            m.at<int32_t>(o + 0x1c4) = m.at<int32_t>(rec + 0x4c) - m.at<int32_t>(s + 0x10);
        }
        m.at<int32_t>(o + 0x15c) = 1;
        m.at<int32_t>(o + 0x154) = 0;
        m.at<int32_t>(o + 0x158) = 0;
    }
    const uint32_t src = m.at<uint32_t>(s + 0x14);
    if (m.at<int32_t>(s + 0x1c) == 2 && src != 0) {
        m.at<int32_t>(src + 0x10)++;
        m.at<uint8_t>(src + 0x88) = 1;
    }
    apply_damage_to_ship(game, battle, o, ship, hits, m.at<int32_t>(s + 0x1c) == 0 ? src : 0);
    if (m.at<uint8_t>(battle + 0x1f7c) && m.at<uint8_t>(0x6eff10) && !m.at<uint8_t>(rec + 0x5a)) // g_SoundEnabled
        crt_skip(game, 1); // the hit's sound, one of two
    if (!m.at<uint8_t>(rec + 0x5a))
        m.at<uint32_t>(s + 0x14) = 0;
}

// SpaceBattle_SpawnPlanetHitRing (0x585bb0)(at, centre), thiscall on the battle: the
// first of the 20 ring slots (+0x1a88, 0x10 each: +0 the scene object, +8 tick, +0xc
// size) whose size is 0 gets the tick (+0xc4c) and size 0.6; none free, nothing. Its
// placing and turning toward the planet's centre are the scene's.
void spawn_planet_hit_ring(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    for (int i = 0; i < 20; i++) {
        const uint32_t slot = battle + 0x1a88 + static_cast<uint32_t>(i) * 0x10;
        if (m.at<float>(slot + 0xc) == 0.0f) {
            m.at<int32_t>(slot + 8) = m.at<int32_t>(battle + 0xc4c);
            m.at<uint32_t>(slot + 0xc) = 0x3f19999a;
            return;
        }
    }
}

// Projectile_HitPlanetDefence (0x57c970)(shot), thiscall on the battle: a shot on one
// of the planet's structures (+0x18; weapons 9..12 do nothing). On a structure with
// armour +0xa0 above 1 a hit ring is spawned. A structure standing for a building
// (+0x84, the planet +0x1f78's building slot) takes
// ftol(ftol(float(record +0x1c * level) * damage / armour) * 13.333333333333334) on the
// building (Building_AddDamage: while below the type's hit points; reaching them
// removes the building). When the building is then at or past its type's hit points
// (read again: a removed one is type 0) the structure goes: out of the selection (+0x89;
// +0x15ac, +0x15b4, +0x15c0 when the planet's owner +0xc8c is the player, a recount when
// it was the one shown), no building, owner -1, the battle state reset. The shot is
// spent (+0x14 = 0) whenever it hit a building's structure.
void projectile_hit_planet_defence(Game& game, uint32_t battle, uint32_t s)
{
    auto& m = game.mem;
    const int weapon = m.at<int32_t>(s);
    if (weapon == 9 || weapon == 0xa || weapon == 0xb || weapon == 0xc)
        return;
    uint32_t st = m.at<uint32_t>(s + 0x18);
    if (m.at<float>(st + 0xa0) > 1.0f)
        spawn_planet_hit_ring(game, battle);
    const int slot = m.at<int32_t>(st + 0x84);
    if (slot == 0)
        return;
    const int planet = m.at<int32_t>(battle + 0x1f78);
    const int raw = m.at<int32_t>(m.at<uint32_t>(s + 0x6c) + 0x1c) * m.at<int32_t>(s + 8);
    const int dmg = ftol(d(f32(static_cast<double>(raw))) * m.at<float>(s + 0xc) / m.at<float>(st + 0xa0));
    const int amount = ftol(static_cast<double>(dmg) * 13.333333333333334);
    // Building_AddDamage (0x464020)(building, amount, slot)
    {
        BuildingRecord& b = game.buildings.at(static_cast<std::size_t>(planet)).at(static_cast<std::size_t>(slot));
        const int hp = g::BuildingType_HitPoints(m, b.type());
        if (b.get<int32_t>(4) < hp) {
            const int now = b.get<int32_t>(4) + amount;
            b.set<int32_t>(4, now);
            if (hp <= now)
                remove_building_from_planet(game, b.raw[10], slot);
        }
    }
    const BuildingRecord& b = game.buildings.at(static_cast<std::size_t>(planet)).at(static_cast<std::size_t>(slot));
    if (g::BuildingType_HitPoints(m, b.type()) <= b.get<int32_t>(4)) {
        st = m.at<uint32_t>(s + 0x18);
        if (st != 0 && m.at<uint8_t>(st + 0x89)) {
            m.at<uint8_t>(st + 0x89) = 0;
            m.at<int32_t>(battle + 0x15b4)--;
            m.at<int32_t>(battle + 0x15ac)--;
            if (m.at<int32_t>(battle + 0xc8c) == m.at<int32_t>(battle + 0xc3c))
                m.at<int32_t>(battle + 0x15c0)--;
            if (m.at<int32_t>(battle + 0x15bc) == 2 && m.at<int32_t>(battle + 0x15b8) == m.at<int32_t>(st + 0xa4))
                count_selection(game, battle);
        }
        st = m.at<uint32_t>(s + 0x18);
        m.at<int32_t>(st + 0x84) = 0;
        m.at<int32_t>(st + 0x14) = -1;
        reset_battle_state(game, battle);
    }
    m.at<uint32_t>(s + 0x14) = 0;
}

// FighterGroup_Service (0x580fe0)(battle): a retreating wing (+0x88) counts its time
// (+0x8c); one that may jump (+0x89) leaves when a 20..260 draw is below its time and a
// 0..5 draw is 0; one farther from the centre (+0x1fb4) than +0x834 leaves the field.
void fighter_group_service(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    for (int k = 0; k < m.at<int32_t>(battle + 0xc2c); k++) {
        const uint32_t w = m.at<uint32_t>(battle + 0xc24) + static_cast<uint32_t>(k) * 0xa8;
        if (!m.at<uint8_t>(w) || !m.at<uint8_t>(w + 0x88))
            continue;
        m.at<int32_t>(w + 0x8c)++;
        if (m.at<uint8_t>(w + 0x89) && game.rng.draw(6, 0x14, 0x104) < m.at<int32_t>(w + 0x8c) && game.rng.draw(6, 0, 5) < 1)
            remove_ship_group(game, battle, w, m.at<int32_t>(w + 0x80), 1, 1);
        if (m.at<float>(battle + 0x834) < vec3_distance(&m.at<float>(w + 4), &m.at<float>(battle + 0x1fb4)))
            remove_ship_group(game, battle, w, m.at<int32_t>(w + 0x80), 0, 0);
    }
}

// a ship's weapon (+0x21c list, 0x70 each: +0 kind, +4 class (2: bombs), +8 level, +0xc
// reload, +0x14 period, +0x60 range) ready to fire: reloaded and allowed by the fire
// mask +0x1bc
bool weapon_ready(Game& game, uint32_t ship, uint32_t w)
{
    auto& m = game.mem;
    return m.at<int32_t>(w + 0xc) < 0 && ((m.at<uint32_t>(ship + 0x1bc) >> (m.at<uint32_t>(w) & 0x1f)) & 1) != 0;
}

void weapon_reload(Game& game, uint32_t w)
{
    auto& m = game.mem;
    const int period = m.at<int32_t>(w + 0x14);
    const int r = game.rng.draw(6, mul32(period, 2) / 3, period - 1);
    m.at<int32_t>(w + 0xc) = r;
    m.at<int32_t>(w + 0x10) = r;
}

// the orbital structures still standing (+0x84) and selectable (+0x88)
std::vector<int> standing_structures(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    std::vector<int> list;
    for (int k = 0; k < m.at<int32_t>(battle + 0xc90); k++) {
        const uint32_t s = m.at<uint32_t>(battle + 0xc94) + static_cast<uint32_t>(k) * 0xa8;
        if (m.at<uint8_t>(s + 0x88) && m.at<int32_t>(s + 0x84) != 0)
            list.push_back(k);
    }
    return list;
}

// Ship_DropBombsOnPlanet (0x57b0b0)(ship): against a hostile planet, each ready bomb
// bay drops on a random standing structure.
void ship_drop_bombs(Game& game, uint32_t battle, uint32_t ship)
{
    auto& m = game.mem;
    if (m.at<uint8_t>(battle + 0xca0 + static_cast<uint32_t>(m.at<int32_t>(battle + 0xc8c) + m.at<int32_t>(ship + 0x14) * 19)) != 1)
        return;
    for (int k = 0; k < m.at<int32_t>(ship + 0x218); k++) {
        const uint32_t w = m.at<uint32_t>(ship + 0x21c) + static_cast<uint32_t>(k) * 0x70;
        if (!(m.at<int32_t>(w + 0xc) < 0 && m.at<int32_t>(w + 4) == 2 && weapon_ready(game, ship, w)))
            continue;
        const std::vector<int> list = standing_structures(game, battle);
        if (list.empty())
            continue;
        weapon_reload(game, w);
        const int r = game.rng.draw(6, 0, static_cast<int>(list.size()) - 1);
        process_ship_weaponry(game, battle, m.at<int32_t>(ship + 0x14), ship + 0x44, 3, ship,
                              m.at<uint32_t>(battle + 0xc94) + static_cast<uint32_t>(list[static_cast<std::size_t>(r)]) * 0xa8,
                              m.at<int32_t>(w), m.at<int32_t>(w + 8));
    }
}

// Ship_FireAtShip (0x57afd0)(ship, target, distance): each ready weapon but the bombs
// whose range reaches
void ship_fire_at_ship(Game& game, uint32_t battle, uint32_t ship, uint32_t target, float dist)
{
    auto& m = game.mem;
    for (int k = 0; k < m.at<int32_t>(ship + 0x218); k++) {
        const uint32_t w = m.at<uint32_t>(ship + 0x21c) + static_cast<uint32_t>(k) * 0x70;
        if (!(weapon_ready(game, ship, w) && m.at<int32_t>(w + 4) != 2 && dist < static_cast<float>(m.at<int32_t>(w + 0x60))))
            continue;
        weapon_reload(game, w);
        process_ship_weaponry(game, battle, m.at<int32_t>(ship + 0x14), ship + 0x44, 0, ship, target, m.at<int32_t>(w), m.at<int32_t>(w + 8));
    }
}

// Ship_FireAtFighters (0x57b380)(ship, wing): each ready weapon of the kinds 0..4
void ship_fire_at_fighters(Game& game, uint32_t battle, uint32_t ship, uint32_t wing)
{
    auto& m = game.mem;
    for (int k = 0; k < m.at<int32_t>(ship + 0x218); k++) {
        const uint32_t w = m.at<uint32_t>(ship + 0x21c) + static_cast<uint32_t>(k) * 0x70;
        if (!(m.at<int32_t>(w + 0xc) < 0 && m.at<int32_t>(w) < 5 && weapon_ready(game, ship, w)))
            continue;
        weapon_reload(game, w);
        process_ship_weaponry(game, battle, m.at<int32_t>(ship + 0x14), ship + 0x44, 4, ship, wing, m.at<int32_t>(w), m.at<int32_t>(w + 8));
    }
}

// Ship_FireAtPlanetDefence (0x57b230)(ship, structure): against a hostile planet, each
// ready weapon (bombs too, at any range) while any structure stands
void ship_fire_at_planet_defence(Game& game, uint32_t battle, uint32_t ship, uint32_t structure)
{
    auto& m = game.mem;
    if (m.at<uint8_t>(battle + 0xca0 + static_cast<uint32_t>(m.at<int32_t>(battle + 0xc8c) + m.at<int32_t>(ship + 0x14) * 19)) != 1)
        return;
    for (int k = 0; k < m.at<int32_t>(ship + 0x218); k++) {
        const uint32_t w = m.at<uint32_t>(ship + 0x21c) + static_cast<uint32_t>(k) * 0x70;
        if (!weapon_ready(game, ship, w) || standing_structures(game, battle).empty())
            continue;
        weapon_reload(game, w);
        process_ship_weaponry(game, battle, m.at<int32_t>(ship + 0x14), ship + 0x44, 3, ship, structure, m.at<int32_t>(w), m.at<int32_t>(w + 8));
    }
}

// SpaceBattle_ToggleShipSelection (0x588f60)(object)
void toggle_ship_selection(Game& game, uint32_t battle, int k)
{
    auto& m = game.mem;
    if (k < 0)
        return;
    const int player = m.at<int32_t>(battle + 0xc3c);
    if (m.at<int32_t>(battle + 0x15ac) == 0) {
        for (int j = 0; j < m.at<int32_t>(battle + 0xc28); j++)
            m.at<uint8_t>(object_at(game, battle, j) + 0x181) = 0;
        for (int j = 0; j < m.at<int32_t>(battle + 0xc90); j++)
            m.at<uint8_t>(m.at<uint32_t>(battle + 0xc94) + static_cast<uint32_t>(j) * 0xa8 + 0x89) = 0;
        for (uint32_t f : {0x15ac, 0x15b0, 0x15b4, 0x15c0, 0x15bc})
            m.at<int32_t>(battle + f) = 0;
        m.at<int32_t>(battle + 0x15b8) = k;
        m.at<int32_t>(battle + 0x15bc) = m.at<int32_t>(battle + 0x1d24);
        m.at<int32_t>(battle + 0x15ac) = 1;
        m.at<int32_t>(battle + 0x15b0) = 1;
        const uint32_t o = object_at(game, battle, k);
        m.at<uint8_t>(o + 0x181) = 1;
        if (m.at<int32_t>(o + 0x14) == player)
            m.at<int32_t>(battle + 0x15c0) = 1;
        return;
    }
    const uint32_t o = object_at(game, battle, k);
    if (m.at<int32_t>(o + 0x14) != player)
        return;
    const int step = m.at<uint8_t>(o + 0x181) ? -1 : 1;
    m.at<uint8_t>(o + 0x181) = step > 0;
    m.at<int32_t>(battle + 0x15ac) += step;
    m.at<int32_t>(battle + 0x15b0) += step;
    m.at<int32_t>(battle + 0x15c0) += step;
}

// SpaceBattle_UpdateShipFire (0x57b440)(battle): each live ship forgets its target
// index (+0x198), drops bombs (unless escorting), counts down +0x1c0 and its borrowed
// side (+0x1c4: back to +0x1c8 at the end), fires at its ordered target (+0x154 when
// attacking, +0x15c == 3) within range or at the structure it attacks; one without an
// ordered target in reach, when +0xc44 has run below 0 (each step), fires at the
// nearest hostile wing and the nearest visible hostile ship within its range
// (+0x16c), and at the last standing structure of a hostile planet.
void update_ship_fire(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    m.at<int32_t>(battle + 0xc44)--;
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        uint32_t o = object_at(game, battle, k);
        if (!m.at<uint8_t>(o))
            continue;
        const uint32_t target = m.at<uint32_t>(o + 0x154);
        bool out_of_reach = false;
        m.at<int32_t>(o + 0x198) = -1;
        if (m.at<int32_t>(o + 0x158) != 2)
            ship_drop_bombs(game, battle, o);
        if (m.at<int32_t>(o + 0x1c0) != 0)
            m.at<int32_t>(o + 0x1c0)--;
        if (m.at<int32_t>(o + 0x1c4) != 0 && --m.at<int32_t>(o + 0x1c4) == 0) {
            if (m.at<uint8_t>(o + 0x181))
                toggle_ship_selection(game, battle, k);
            m.at<int32_t>(o + 0x14) = m.at<int32_t>(o + 0x1c8);
        }
        if (m.at<int32_t>(o + 0x15c) == 3) {
            if (m.at<uint32_t>(o + 0x154) != 0 && m.at<int32_t>(o + 0x158) == 1) {
                if (!m.at<uint8_t>(target)) {
                    m.at<int32_t>(o + 0x15c) = 0;
                    m.at<uint32_t>(o + 0x154) = 0;
                    m.at<int32_t>(o + 0x158) = 0;
                } else {
                    const float dist = vec3_distance(&m.at<float>(o + 0x44), &m.at<float>(target + 0x44));
                    if (dist >= m.at<float>(o + 0x16c)) {
                        out_of_reach = true;
                    } else {
                        ship_fire_at_ship(game, battle, o, target, dist);
                        m.at<int32_t>(o + 0x198) = m.at<int32_t>(target + 0x19c);
                    }
                }
            }
            if (m.at<int32_t>(o + 0x15c) == 3 && m.at<uint32_t>(o + 0x154) != 0 && m.at<int32_t>(o + 0x158) == 2) {
                const uint32_t s = m.at<uint32_t>(object_at(game, battle, k) + 0x154);
                if (m.at<int32_t>(s + 0x84) != 0)
                    ship_fire_at_planet_defence(game, battle, o, s);
            }
        }
        o = object_at(game, battle, k);
        if ((m.at<int32_t>(o + 0x15c) == 3 && m.at<uint32_t>(o + 0x154) != 0 && !out_of_reach) || m.at<int32_t>(battle + 0xc44) >= 0)
            continue;
        const float range = m.at<float>(o + 0x16c);
        float lim = f32(d(range) * range);
        int best = -1;
        for (int j = 0; j < m.at<int32_t>(battle + 0xc2c); j++) {
            const uint32_t w = m.at<uint32_t>(battle + 0xc24) + static_cast<uint32_t>(j) * 0xa8;
            if (!m.at<uint8_t>(w) ||
                m.at<uint8_t>(battle + 0xca0 + static_cast<uint32_t>(m.at<int32_t>(o + 0x14) * 19 + m.at<int32_t>(w + 0x70))) != 1)
                continue;
            const float d2 = f32(vec3_distance_sq(&m.at<float>(o + 0x44), &m.at<float>(w + 4)));
            if (d2 <= lim) {
                lim = d2;
                best = j;
            }
        }
        if (best != -1)
            ship_fire_at_fighters(game, battle, o, m.at<uint32_t>(battle + 0xc24) + static_cast<uint32_t>(best) * 0xa8);
        lim = m.at<float>(o + 0x16c);
        best = -1;
        for (int j = 0; j < m.at<int32_t>(battle + 0xc28); j++) {
            const uint32_t q = object_at(game, battle, j);
            const int e = m.at<int32_t>(q + 0x14);
            if (!m.at<uint8_t>(q) || m.at<uint8_t>(battle + 0xca0 + static_cast<uint32_t>(m.at<int32_t>(o + 0x14) * 19 + e)) != 1 || e == 0 ||
                m.at<uint8_t>(q + 0x1d7))
                continue;
            const float dist = vec3_distance(&m.at<float>(o + 0x44), &m.at<float>(q + 0x44));
            if (dist <= lim) {
                lim = dist;
                best = j;
            }
        }
        if (best != -1) {
            m.at<int32_t>(o + 0x198) = best;
            ship_fire_at_ship(game, battle, o, object_at(game, battle, best), lim);
        }
        if (m.at<uint8_t>(battle + 0xca0 + static_cast<uint32_t>(m.at<int32_t>(battle + 0xc8c) * 19 + m.at<int32_t>(o + 0x14))) == 1) {
            int last = -1;
            for (int j = 0; j < m.at<int32_t>(battle + 0xc90); j++)
                if (m.at<int32_t>(m.at<uint32_t>(battle + 0xc94) + static_cast<uint32_t>(j) * 0xa8 + 0x84) != 0)
                    last = j;
            if (last != -1)
                ship_fire_at_planet_defence(game, battle, o, m.at<uint32_t>(battle + 0xc94) + static_cast<uint32_t>(last) * 0xa8);
        }
    }
    if (m.at<int32_t>(battle + 0xc44) < 0)
        m.at<int32_t>(battle + 0xc44) = 0;
}

// ---- the ships' path finder (SpaceBattle_FindPath and its helpers). Every global
// stays at its own address: the back trace reads cost words beyond the grid's edges,
// which land in the open list and the other globals in front of the cost grid.
namespace bpath {
constexpr uint32_t kY = 0xbcbad4, kX = 0xbcbad8, kZ = 0xbcbadc, kBest = 0xbcbae0, kEst = 0xbcbae4, kOneStep = 0xbcbae8,
                   kHeap = 0xbcbaf0, kSwapLo = 0xbcda38, kSwapHi = 0xbcda3c, kGrown = 0xbcda40, kOpen = 0xbcda44,
                   kLastX = 0xbcda48, kLastY = 0xbcda4c, kSteps = 0xbcda50, kLastZCopy = 0xbcda54, kCostLimit = 0xbcda58,
                   kNoMove = 0xbcda5c, kLastZ = 0xbcda60, kTemp = 0xbcda64, kReached = 0xbcda6c, kGoalX = 0xbcda70,
                   kGoalY = 0xbcda74, kGoalZ = 0xbcda78, kCost = 0xbcda7c, kPopped = 0xc0da84, kStepZero = 0xc0da88,
                   kUnder = 0xc0da8c, kStepX = 0xbca358, kStepY = 0xbcab2c, kStepZ = 0xbcb300, kTraceDone = 0xbcbad2;

uint16_t& cost(Game& game, int idx) { return game.mem.at<uint16_t>(kCost + static_cast<uint32_t>(idx) * 2); }
int32_t& g(Game& game, uint32_t a) { return game.mem.at<int32_t>(a); }
uint16_t& heap(Game& game, uint32_t i, int field) { return game.mem.at<uint16_t>(kHeap + i * 8 + static_cast<uint32_t>(field) * 2); }
int cell(int x, int y, int z) { return z + (x * 0x80 + y) * 8; }

// the estimate to the goal: 7 per step of the larger of the x, y distances, 2 per the
// smaller and the z one, and 5 more per z step beyond the larger
int estimate(Game& game, int x, int y, int z)
{
    const int ax = std::abs(x - g(game, kGoalX)), ay = std::abs(y - g(game, kGoalY)), az = std::abs(z - g(game, kGoalZ));
    const int mn = ax < ay ? ax : ay, mx = ax > ay ? ax : ay;
    const int t = az - mx;
    return (t > 0 ? t : 0) * 5 + (mn + az) * 2 + mx * 7;
}

void set_best(Game& game, int score, int x, int y, int z)
{
    g(game, kBest) = score;
    g(game, kY) = y;
    g(game, kX) = x;
    g(game, kZ) = z;
}

// BattlePath_VisitCell (0x655cf0)(x, y, z, cost, step)
void visit(Game& game, int xa, int ya, int za, uint32_t base, int step)
{
    auto& m = game.mem;
    const int x = xa & 0xffff, y = ya & 0xffff, z = za & 0xffff;
    if (x > m.at<int32_t>(kGridW) - 1 || y > m.at<int32_t>(kGridH) - 1 || z > m.at<int32_t>(kGridD) - 1)
        return;
    const uint32_t c = base + static_cast<uint32_t>(step);
    const uint16_t c16 = static_cast<uint16_t>(c);
    const int idx = cell(x, y, z);
    const uint16_t cur = cost(game, idx);
    if (cur == 0) { // the goal area
        const int score = estimate(game, x, y, z) * 5 + c16 * 2;
        if (g(game, kBest) > score || (!m.at<uint8_t>(kReached) && !m.at<uint8_t>(kGrown)))
            set_best(game, score, x, y, z);
        m.at<uint8_t>(kReached) = 1;
        return;
    }
    if (m.at<uint8_t>(kReached) || c16 >= cur || cur > 65000)
        return;
    const int h = estimate(game, x, y, z);
    const uint16_t pr = static_cast<uint16_t>(static_cast<uint32_t>(h) + c);
    if (static_cast<int>(pr) > g(game, kCostLimit) || h > g(game, kEst))
        return;
    int est = g(game, kEst);
    if (est >= h * 2 + 0x23) {
        est = h * 2 + 0x23;
        g(game, kEst) = est;
    }
    if (est <= 0x8c)
        g(game, kEst) = 0x8c;
    const int score = h * 5 + c16 * 2;
    if (g(game, kBest) > score)
        set_best(game, score, x, y, z);
    uint32_t pos = 0;
    bool found = false;
    if (cost(game, idx) < 65000) {
        const uint32_t n = static_cast<uint32_t>(g(game, kOpen));
        for (uint32_t i = 1; i <= n; i++)
            if (heap(game, i, 0) == x && heap(game, i, 1) == y && heap(game, i, 2) == z) {
                pos = i;
                found = true;
                break;
            }
    }
    if (!found) {
        int n = g(game, kOpen);
        if (n >= 1000)
            n--;
        n++;
        g(game, kOpen) = n;
        pos = static_cast<uint32_t>(n);
        while (pos > 1) {
            const uint32_t par = pos >> 1;
            if (heap(game, par, 3) <= pr)
                break;
            std::memcpy(m.ptr(kHeap + pos * 8, 8), m.ptr(kHeap + par * 8, 8), 8);
            pos = par;
        }
    }
    heap(game, pos, 0) = static_cast<uint16_t>(x);
    heap(game, pos, 1) = static_cast<uint16_t>(y);
    heap(game, pos, 2) = static_cast<uint16_t>(z);
    heap(game, pos, 3) = pr;
    cost(game, idx) = c16;
}

// BattlePath_ExpandNext (0x656020): pops the open list's best cell and visits its 26
// neighbours. An empty list ends the search.
void expand_next(Game& game)
{
    auto& m = game.mem;
    int n = g(game, kOpen);
    if (n <= 0) {
        m.at<uint8_t>(kReached) = 1;
        return;
    }
    if (m.at<uint8_t>(kReached))
        return;
    const int x = heap(game, 1, 0), y = heap(game, 1, 1), z = heap(game, 1, 2);
    g(game, kLastY) = y;
    g(game, kLastX) = x;
    g(game, kLastZCopy) = z;
    std::memcpy(m.ptr(kHeap + 8, 8), m.ptr(kHeap + static_cast<uint32_t>(n) * 8, 8), 8);
    const uint32_t c = cost(game, cell(x, y, z));
    m.at<uint8_t>(kPopped) = 1;
    g(game, kOpen) = --n;
    for (int i = 1;;) {
        const int l = i * 2, r = l + 1;
        int s = i;
        if (l <= n && heap(game, static_cast<uint32_t>(l), 3) < heap(game, static_cast<uint32_t>(i), 3))
            s = l;
        if (r <= n && heap(game, static_cast<uint32_t>(r), 3) < heap(game, static_cast<uint32_t>(s), 3))
            s = r;
        if (s == i)
            break;
        g(game, kSwapLo) = m.at<int32_t>(kHeap + static_cast<uint32_t>(i) * 8);
        g(game, kSwapHi) = m.at<int32_t>(kHeap + static_cast<uint32_t>(i) * 8 + 4);
        std::memcpy(m.ptr(kHeap + static_cast<uint32_t>(i) * 8, 8), m.ptr(kHeap + static_cast<uint32_t>(s) * 8, 8), 8);
        m.at<int32_t>(kHeap + static_cast<uint32_t>(s) * 8) = g(game, kSwapLo);
        m.at<int32_t>(kHeap + static_cast<uint32_t>(s) * 8 + 4) = g(game, kSwapHi);
        i = s;
    }
    g(game, kLastZ) = z;
    for (int dz : {-1, 0, 1}) {
        const int diag = dz == 0 ? 6 : 8, side = dz == 0 ? 5 : 7;
        visit(game, x - 1, y - 1, z + dz, c, diag);
        visit(game, x, y - 1, z + dz, c, side);
        visit(game, x + 1, y - 1, z + dz, c, diag);
        visit(game, x - 1, y, z + dz, c, side);
        visit(game, x + 1, y, z + dz, c, side);
        visit(game, x - 1, y + 1, z + dz, c, diag);
        visit(game, x, y + 1, z + dz, c, side);
        visit(game, x + 1, y + 1, z + dz, c, diag);
    }
    visit(game, x, y, z - 1, c, 5);
    visit(game, x, y, z + 1, c, 5);
}

int clamp_cell(int v, int hi) { return v >= hi + 1 ? hi : (v < 0 ? 0 : v); }

// BattlePath_BlockBox (0x656380)(x0, y0, z0, x1, y1, z1): the box's cells to 65001
void block_box(Game& game, int x0, int y0, int z0, int x1, int y1, int z1)
{
    x0 = clamp_cell(x0, 0x7f);
    x1 = clamp_cell(x1, 0x7f);
    y0 = clamp_cell(y0, 0x7f);
    y1 = clamp_cell(y1, 0x7f);
    z0 = clamp_cell(z0, 7);
    z1 = clamp_cell(z1, 7);
    for (int x = x0; x <= x1; x++)
        for (int y = y0; y <= y1; y++)
            for (int z = z0; z <= z1; z++)
                cost(game, cell(x, y, z)) = 0xfde9;
}

// BattlePath_HasLineOfSight (0x6566b0)(from, to): no blocked cell on the steps of
// 1 / (the longest axis distance + 1) along the line (up to 1.001, rounded half up)
bool line_of_sight(Game& game, int sx, int sy, int sz, int ex, int ey, int ez)
{
    const int ax = std::abs(sx - ex), ay = std::abs(sy - ey), az = std::abs(sz - ez);
    int n = ax > ay ? ax : ay;
    if (n <= az)
        n = az;
    const float step = f32(1.0 / static_cast<float>(n + 1));
    const float fx = static_cast<float>(ex - sx), fy = static_cast<float>(ey - sy), fz = static_cast<float>(ez - sz);
    const float bx = static_cast<float>(sx), by = static_cast<float>(sy), bz = static_cast<float>(sz);
    for (float t = step; d(t) <= 1.001; t = f32(d(t) + step)) {
        const int x = ftol(d(fx) * t + bx + 0.5), y = ftol(d(fy) * t + by + 0.5), z = ftol(d(fz) * t + bz + 0.5);
        if (cost(game, cell(x, y, z)) == 0xfde9)
            return false;
    }
    return true;
}

// SpaceBattle_FindPath (0x656930)(from, goal, radius, object, objects, count): an A*
// over the 128 x 128 x 8 grid from the object's cell to any free cell within the radius
// of the goal (the radius grows until one is free), the other ships' boxes blocked
// (hidden enemies' not). The result (X, Y, Z) is the farthest cell along the found path
// in a straight free line from the start; OneStep and NoMove tell a path of one step
// or none.
void find_path(Game& game, int sx, int sy, int sz, int gx, int gy, int gz, int r, int self, uint32_t objects, int count)
{
    auto& m = game.mem;
    sx = clamp_cell(sx, 0x7f);
    sy = clamp_cell(sy, 0x7f);
    sz = clamp_cell(sz, 7);
    gx = clamp_cell(gx, 0x7f);
    gy = clamp_cell(gy, 0x7f);
    gz = clamp_cell(gz, 7);
    g(game, kGoalX) = gx;
    g(game, kGoalY) = gy;
    g(game, kGoalZ) = gz;
    if (r < 1)
        r = 1;
    g(game, kBest) = 500000;
    g(game, kX) = sx;
    g(game, kY) = sy;
    g(game, kZ) = sz;
    auto done = [&] {
        if (g(game, kX) == sx && g(game, kY) == sy && g(game, kZ) == sz)
            g(game, kNoMove) = 1;
    };
    if ((gz - sz) * (gz - sz) + (gy - sy) * (gy - sy) + (gx - sx) * (gx - sx) < r * r) {
        g(game, kNoMove) = 1;
        return;
    }
    g(game, kOpen) = 0;
    for (uint32_t k = 0; k < 0x10000; k++)
        m.at<uint32_t>(kCost + k * 4) = 0xfde8fde8;
    heap(game, 1, 0) = static_cast<uint16_t>(sx);
    heap(game, 1, 1) = static_cast<uint16_t>(sy);
    g(game, kOpen) = 1;
    heap(game, 1, 2) = static_cast<uint16_t>(sz);
    const int goal = cell(gx, gy, gz), start = cell(sx, sy, sz);
    cost(game, goal) = 0;
    heap(game, 1, 3) = 50000;
    cost(game, start) = 1;
    if (cost(game, goal) == 1) {
        g(game, kNoMove) = 1;
        return;
    }
    m.at<uint8_t>(kUnder) = g(game, kStepZero) != 500;
    const int h0 = estimate(game, sx, sy, sz);
    g(game, kCostLimit) = h0 * 2 + 0x46;
    if (g(game, kCostLimit) <= 0x70)
        g(game, kCostLimit) = 0x70;
    g(game, kEst) = h0 * 2 + 0x23;
    if (g(game, kEst) <= 0x8c)
        g(game, kEst) = 0x8c;
    g(game, kBest) = h0 * 5 + 2;
    // the other ships' boxes; one around the start is opened toward the start on its
    // farthest axis
    const uint32_t mine = objects + static_cast<uint32_t>(self) * 600;
    const int a = m.at<int32_t>(m.at<uint32_t>(mine + 0x214) + 0x28) - 1, b = m.at<int32_t>(m.at<uint32_t>(mine + 0x214) + 0x2c) - 1;
    for (int j = 0; j < count; j++) {
        const uint32_t q = objects + static_cast<uint32_t>(j) * 600;
        if (!m.at<uint8_t>(q) || j == self)
            continue;
        if (m.at<int32_t>(q + 0x14) != m.at<int32_t>(mine + 0x14) && m.at<uint8_t>(q + 0x1d7))
            continue;
        const uint32_t t = m.at<uint32_t>(q + 0x214);
        const int size = m.at<int32_t>(t + 0x28);
        const int ex = size + a - 1, ez = m.at<int32_t>(t + 0x2c) + b - 1;
        const uint32_t at = size <= 1 ? q + 0xc4 : q + 0x54;
        const int cx = m.at<int32_t>(at), cy = m.at<int32_t>(at + 4), cz = m.at<int32_t>(at + 8);
        int x0 = cx - ex, x1 = cx + ex, y0 = cy - ex, y1 = cy + ex, z0 = cz - ez, z1 = cz + ez;
        if (x0 <= sx && sx <= x1 && y0 <= sy && sy <= y1 && z0 <= sz && sz <= z1) {
            const int ax = std::abs(cx - sx), ay = std::abs(cy - sy), az = std::abs(cz - sz);
            int mx = ay > az ? ay : az;
            if (ax > mx)
                mx = ax;
            if (mx == cx - sx)
                x0 = sx + 1;
            if (mx == sx - cx)
                x1 = sx - 1;
            if (mx == cy - sy)
                y0 = sy + 1;
            if (mx == sy - cy)
                y1 = sy - 1;
            if (mx == cz - sz)
                z0 = sz + 1;
            if (mx == sz - cz)
                z1 = sz - 1;
        }
        block_box(game, x0, y0, z0, x1, y1, z1);
    }
    if (cost(game, goal) == 0xfde8)
        cost(game, goal) = 0;
    cost(game, start) = 1;
    m.at<uint8_t>(kGrown) = 0;
    // the goal area: the free cells within the radius, grown until there is one; the
    // start inside it ends the search
    for (;;) {
        int found = cost(game, goal) == 0;
        for (int x = std::max(gx - r, 0); x <= std::min(gx + r, m.at<int32_t>(kGridW) - 1); x++)
            for (int y = std::max(gy - r, 0); y <= std::min(gy + r, m.at<int32_t>(kGridH) - 1); y++)
                for (int z = std::max(gz - r, 0); z <= std::min(gz + r, m.at<int32_t>(kGridD) - 1); z++) {
                    if ((gx - x) * (gx - x) + (gy - y) * (gy - y) + (gz - z) * (gz - z) >= r * r)
                        continue;
                    uint16_t& c = cost(game, cell(x, y, z));
                    if (c == 1) {
                        g(game, kNoMove) = 1;
                        return;
                    }
                    if (c == 0xfde8) {
                        c = 0;
                        found++;
                    }
                }
        if (found)
            break;
        r++;
        m.at<uint8_t>(kGrown) = 1;
    }
    m.at<uint8_t>(kReached) = 0;
    do
        expand_next(game);
    while (!m.at<uint8_t>(kReached));
    auto dist = [](int x, int y, int z) {
        const float fx = static_cast<float>(x), fy = static_cast<float>(y), fz = static_cast<float>(z);
        return f32(std::sqrt(d(fz) * fz + d(fy) * fy + d(fx) * fx));
    };
    if (!(dist(g(game, kX) - gx, g(game, kY) - gy, g(game, kZ) - gz) < dist(sx - gx, sy - gy, sz - gz))) {
        g(game, kX) = sx;
        g(game, kY) = sy;
        g(game, kZ) = sz;
    }
    // the back trace from the reached cell down the costs to the start
    static constexpr int kNeighbours[26][3] = {
        {-1, -1, 0}, {0, -1, 0}, {1, -1, 0}, {-1, 0, 0}, {1, 0, 0}, {-1, 1, 0}, {0, 1, 0}, {1, 1, 0}, {-1, -1, -1},
        {0, -1, -1}, {1, -1, -1}, {-1, 0, -1}, {1, 0, -1}, {-1, 1, -1}, {0, 1, -1}, {1, 1, -1}, {-1, -1, 1}, {0, -1, 1},
        {1, -1, 1}, {-1, 0, 1}, {1, 0, 1}, {-1, 1, 1}, {0, 1, 1}, {1, 1, 1}, {0, 0, -1}, {0, 0, 1}};
    int cx = g(game, kX), cy = g(game, kY), cz = g(game, kZ), moves = 0, steps = 0;
    for (;;) {
        steps++;
        g(game, kSteps) = steps;
        m.at<uint16_t>(kStepZ + static_cast<uint32_t>(steps) * 2) = static_cast<uint16_t>(cz);
        m.at<uint16_t>(kStepY + static_cast<uint32_t>(steps) * 2) = static_cast<uint16_t>(cy);
        m.at<uint16_t>(kStepX + static_cast<uint32_t>(steps) * 2) = static_cast<uint16_t>(cx);
        const int idx = cell(cx, cy, cz);
        uint32_t best = cost(game, idx);
        if (best == 0)
            best = 64000;
        int nx = cx, ny = cy, nz = cz;
        for (int j = 0; j < 26; j++) {
            const int* n = kNeighbours[j];
            const uint32_t v = cost(game, idx + n[0] * 0x400 + n[1] * 8 + n[2]);
            if (j == 25)
                g(game, kTemp) = static_cast<int32_t>(v);
            if (v < best && v != 0) {
                best = v;
                nx = cx + n[0];
                ny = cy + n[1];
                nz = cz + n[2];
            }
        }
        const bool moved = nx != cx || ny != cy || nz != cz;
        if (moved)
            moves++;
        if (best == 1 || !moved)
            break;
        g(game, kX) = nx;
        cx = nx;
        cy = ny;
        cz = nz;
    }
    g(game, kOneStep) = moves == 1;
    g(game, kNoMove) = moves == 0;
    g(game, kZ) = cz;
    g(game, kY) = cy;
    m.at<uint8_t>(kTraceDone) = 1;
    int lx = 0, ly = 0, lz = 0;
    for (int i = steps; i >= 1; i--) {
        const int x = m.at<uint16_t>(kStepX + static_cast<uint32_t>(i) * 2), y = m.at<uint16_t>(kStepY + static_cast<uint32_t>(i) * 2),
                  z = m.at<uint16_t>(kStepZ + static_cast<uint32_t>(i) * 2);
        if (line_of_sight(game, sx, sy, sz, x, y, z)) {
            lx = x;
            ly = y;
            lz = z;
        }
    }
    if (lx > 0) {
        g(game, kX) = lx;
        g(game, kY) = ly;
        g(game, kZ) = lz;
    }
    done();
}

} // namespace bpath

// Ship_Steer (0x578030)(object, retreating): turns the heading (+0x110) toward the
// target point (+0xb4) by at most the turn rate (a quarter of the angle at most),
// speeds up while the angle is small (an object on its last step, +0x180, brakes to
// arrive) and slows down otherwise; the velocity (+0xd4) is the heading times the
// speed. A retreating object has ten times the top speed and the full acceleration and
// turn rate, others two fifths of them. Returns true when an object on its last step is
// within 0.1 of the point.
bool ship_steer(Game& game, uint32_t o, bool retreat)
{
    auto& m = game.mem;
    const uint32_t tpl = m.at<uint32_t>(o + 0x214);
    float top, acc, turn;
    if (retreat) {
        top = f32(d(m.at<float>(tpl + 0x14)) * 10.0f);
        acc = m.at<float>(tpl + 0x1c);
        turn = m.at<float>(tpl + 0x24);
    } else {
        top = f32(d(m.at<float>(tpl + 0x14)) / 2.5);
        acc = f32(d(m.at<float>(tpl + 0x1c)) / 2.5);
        turn = f32(d(m.at<float>(tpl + 0x24)) / 2.5);
    }
    if (d(top) < 0.01)
        return false;
    const bool last = m.at<uint8_t>(o + 0x180) != 0;
    bool no_turn = false;
    float h[3] = {m.at<float>(o + 0x110), m.at<float>(o + 0x114), m.at<float>(o + 0x118)};
    float dv[3];
    subtract(&m.at<float>(o + 0x44), &m.at<float>(o + 0xb4), dv);
    const float dist = magnitude(dv);
    if (d(dist) < 0.1) {
        if (last)
            return true;
        std::memcpy(dv, h, sizeof h);
        no_turn = true;
    }
    vector_normalize(dv);
    vector_normalize(h);
    float half_way[3] = {f32((d(h[0]) + dv[0]) / 2.0), f32((d(h[1]) + dv[1]) / 2.0), f32((d(h[2]) + dv[2]) / 2.0)};
    vector_normalize(half_way);
    m.at<float>(o + 0x120) = half_way[0];
    m.at<float>(o + 0x124) = half_way[1];
    m.at<float>(o + 0x128) = half_way[2]; // +0x12c from a stack word never set; left
    const float angle = vector_angle(dv, h);
    float rot = 0.0f;
    if (!(d(angle) <= 0.01) && !no_turn) {
        float axis[3];
        cross(h, dv, axis);
        if (d(axis[2]) * axis[2] + d(axis[1]) * axis[1] + d(axis[0]) * axis[0] <= 0.0)
            axis[0] = 1.0f;
        if (angle > 3.0f && d(h[0]) < 0.1) {
            axis[0] = 1.0f;
            axis[1] = 0.0f;
            axis[2] = 0.0f;
        }
        vector_normalize(axis);
        const float q = f32(d(angle) / 4.0);
        const float lim = q < turn ? q : turn;
        rot = angle <= lim ? angle : lim;
        float r[9];
        rotation_matrix(axis, rot, r);
        float out[3];
        transform(h, out, r);
        m.at<float>(o + 0x110) = out[0];
        m.at<float>(o + 0x114) = out[1];
        m.at<float>(o + 0x118) = out[2];
    }
    m.at<float>(o + 0x160) = rot;
    const float thr = f32(d(f32(d(dist) / 3.0f)) / 2.5);
    float& speed = m.at<float>(o + 0x108);
    if (angle < thr) {
        float inc = acc;
        if (last) {
            bool check = true;
            if (dist == 0.0f) {
                inc = 0.0f;
                check = false;
            } else if (speed == 0.0f) {
                inc = f32(d(acc) / 2.0f);
            } else {
                const float t = f32((d(dist) + dist) / speed);
                inc = f32(d(speed) / t);
            }
            if (check && inc != 0.0f)
                inc = inc < acc ? acc : -inc;
        }
        speed = f32(d(inc) + speed);
        if (speed > top)
            speed = top;
    } else {
        speed = f32(d(speed) - acc);
        if (speed < 0.0f)
            speed = 0.0f;
    }
    const float v[3] = {m.at<float>(o + 0x110), m.at<float>(o + 0x114), m.at<float>(o + 0x118)};
    m.at<float>(o + 0xd4) = f32(d(v[0]) * speed);
    m.at<float>(o + 0xd8) = f32(d(v[1]) * speed);
    m.at<float>(o + 0xdc) = f32(d(v[2]) * speed);
    return false;
}

// the object's cells from its position (+0x48 x, +0x4c y, +0x44 z)
void position_cells(Game& game, uint32_t battle, uint32_t o)
{
    auto& m = game.mem;
    m.at<int32_t>(o + 0x54) = pos_to_cell(game, m.at<float>(o + 0x48), m.at<float>(battle + 0x804), kGridW);
    m.at<int32_t>(o + 0x58) = pos_to_cell(game, m.at<float>(o + 0x4c), m.at<float>(battle + 0x808), kGridH);
    m.at<int32_t>(o + 0x5c) = pos_to_cell(game, m.at<float>(o + 0x44), m.at<float>(battle + 0x80c), kGridD);
}

void add_velocity(Game& game, uint32_t o)
{
    auto& m = game.mem;
    for (uint32_t k = 0; k < 3; k++)
        m.at<float>(o + 0x44 + k * 4) = f32(d(m.at<float>(o + 0xd4 + k * 4)) + m.at<float>(o + 0x44 + k * 4));
}

void clamp_goal_cell(Game& game, uint32_t o)
{
    auto& m = game.mem;
    for (uint32_t k = 0; k < 3; k++) {
        int32_t& v = m.at<int32_t>(o + 0x74 + k * 4);
        const int hi = k == 2 ? 7 : 0x7f;
        if (v > hi)
            v = hi;
        if (v < 1)
            v = 1;
    }
}

// SpaceBattle_MoveShips (0x5788b0)(battle): a retreating object heads 300 away from the
// battle's centre at retreat speed. Another live one with an order replans its path
// once it has left 1.6 (compared with a squared distance) of where it last planned or
// after 50 steps: an attacker's goal is its target's cell kept two cells inside the
// field, its radius its range in cells (1 for a move); one on its last step toward its
// target replans from the next cell. The path's next cell becomes the target point it
// steers to. On arrival it takes that cell; a move's waypoint list (+0x2c, +0x74 0x10
// each) moves on to the next waypoint. A stuck mover (no path six times) drops its
// order; an attacker drops a target that has turned hidden. The player's ships drift
// (+0x148), idle ones bob on x, and every object's model is placed.
void move_ships(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    const bool editor = m.at<uint8_t>(0xad2564) != 0;
    const float cw = m.at<float>(battle + 0x804), ch = m.at<float>(battle + 0x808), cd = m.at<float>(battle + 0x80c);
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        if (m.at<uint8_t>(o + 0x1d4)) {
            float dv[3];
            subtract(&m.at<float>(battle + 0x1fb4), &m.at<float>(o + 0x44), dv);
            if (magnitude(dv) == 0.0f) {
                dv[0] = 1.0f;
                dv[1] = 0.0f;
                dv[2] = 0.0f;
            }
            vector_normalize(dv);
            for (uint32_t i = 0; i < 3; i++)
                m.at<float>(o + 0xb4 + i * 4) = f32(d(dv[i]) * 300.0f + m.at<float>(o + 0x44 + i * 4));
            ship_steer(game, o, true);
            add_velocity(game, o);
            position_cells(game, battle, o);
        } else if (m.at<uint8_t>(o) && m.at<int32_t>(o + 0x15c) != 0) {
            const double moved = vec3_distance_sq(&m.at<float>(o + 0x44), &m.at<float>(o + 0x130));
            if (d(cw) * 1.6 < moved || m.at<int32_t>(battle + 0xc4c) - m.at<int32_t>(o + 0x140) > 0x32) {
                const int order = m.at<int32_t>(o + 0x15c);
                m.at<uint8_t>(o + 0x180) = 0;
                const bool chase = order == 3 && m.at<int32_t>(o + 0x158) == 1;
                if (chase) {
                    std::memcpy(m.ptr(o + 0x74, 0x10), m.ptr(m.at<uint32_t>(o + 0x154) + 0x54, 0x10), 0x10);
                    m.at<float>(o + 0x68) = cell_to_pos(game, m.at<int32_t>(o + 0x74), kGridW, cw);
                    m.at<float>(o + 0x6c) = cell_to_pos(game, m.at<int32_t>(o + 0x78), kGridH, ch);
                    m.at<float>(o + 0x64) = cell_to_pos(game, m.at<int32_t>(o + 0x7c), kGridD, cd);
                    const struct { uint32_t at, lo; float size; } axes[3] = {{0x68, 0x81c, cw}, {0x6c, 0x824, ch}, {0x64, 0x82c, cd}};
                    for (const auto& ax : axes) {
                        const float two = f32(d(ax.size) + ax.size);
                        const float lo = f32(d(two) + m.at<float>(battle + ax.lo));
                        float& v = m.at<float>(o + ax.at);
                        if (v < lo)
                            v = lo;
                        const float hi = f32(d(m.at<float>(battle + ax.lo + 4)) - two);
                        if (v > hi)
                            v = hi;
                    }
                    m.at<int32_t>(o + 0x74) = pos_to_cell(game, m.at<float>(o + 0x68), cw, kGridW);
                    m.at<int32_t>(o + 0x78) = pos_to_cell(game, m.at<float>(o + 0x6c), ch, kGridH);
                    m.at<int32_t>(o + 0x7c) = pos_to_cell(game, m.at<float>(o + 0x64), cd, kGridD);
                }
                const int radius = order == 1 ? 1 : ftol(d(m.at<float>(o + 0x168)) / cw);
                bool close = false;
                if (chase) {
                    const float dx = static_cast<float>(m.at<int32_t>(o + 0x54) - m.at<int32_t>(o + 0xc4));
                    const float dy = static_cast<float>(m.at<int32_t>(o + 0x58) - m.at<int32_t>(o + 0xc8));
                    const float dz = static_cast<float>(m.at<int32_t>(o + 0x5c) - m.at<int32_t>(o + 0xcc));
                    close = d(f32(std::sqrt(d(dz) * dz + d(dy) * dy + d(dx) * dx))) < 1.5;
                }
                const uint32_t objects = m.at<uint32_t>(battle + 0xc20);
                const int count = m.at<int32_t>(battle + 0xc28);
                if (close) {
                    clamp_goal_cell(game, o);
                    bpath::find_path(game, m.at<int32_t>(o + 0xc4), m.at<int32_t>(o + 0xc8), m.at<int32_t>(o + 0xcc), m.at<int32_t>(o + 0x74),
                                     m.at<int32_t>(o + 0x78), m.at<int32_t>(o + 0x7c), radius, k, objects, count);
                } else if (!m.at<uint8_t>(o + 0x180)) {
                    clamp_goal_cell(game, o);
                    bpath::find_path(game, m.at<int32_t>(o + 0x54), m.at<int32_t>(o + 0x58), m.at<int32_t>(o + 0x5c), m.at<int32_t>(o + 0x74),
                                     m.at<int32_t>(o + 0x78), m.at<int32_t>(o + 0x7c), radius, k, objects, count);
                    if ((m.at<int32_t>(bpath::kOneStep) != 0 || m.at<int32_t>(bpath::kNoMove) != 0) && m.at<int32_t>(o + 0x15c) < 3) {
                        if (++m.at<int32_t>(o + 0x254) > 6)
                            m.at<int32_t>(o + 0x15c) = 0;
                    } else {
                        m.at<int32_t>(o + 0x254) = 0;
                    }
                }
                m.at<uint8_t>(o + 0x180) = m.at<int32_t>(bpath::kOneStep) != 0 || m.at<int32_t>(bpath::kNoMove) != 0;
                m.at<int32_t>(o + 0xc4) = m.at<int32_t>(bpath::kX);
                m.at<int32_t>(o + 0xc8) = m.at<int32_t>(bpath::kY);
                m.at<int32_t>(o + 0xcc) = m.at<int32_t>(bpath::kZ);
                m.at<float>(o + 0xb8) = cell_to_pos(game, m.at<int32_t>(o + 0xc4), kGridW, cw);
                m.at<float>(o + 0xbc) = cell_to_pos(game, m.at<int32_t>(o + 0xc8), kGridH, ch);
                std::memcpy(m.ptr(o + 0x130, 0x10), m.ptr(o + 0x44, 0x10), 0x10);
                m.at<int32_t>(o + 0x140) = m.at<int32_t>(battle + 0xc4c);
                m.at<float>(o + 0xb4) = cell_to_pos(game, m.at<int32_t>(o + 0xcc), kGridD, cd);
            }
            if (ship_steer(game, o, false)) {
                std::memcpy(m.ptr(o + 0x44, 0x10), m.ptr(o + 0xb4, 0x10), 0x10);
                std::memcpy(m.ptr(o + 0x54, 0x10), m.ptr(o + 0xc4, 0x10), 0x10);
                m.at<float>(o + 0x108) = 0.0f;
                m.at<int32_t>(o + 0x144) = 0;
                zero(game, o + 0xd4, 0xc);
                if (m.at<int32_t>(o + 0x15c) == 1 && m.at<int32_t>(o + 0xc4) == m.at<int32_t>(o + 0x74) &&
                    m.at<int32_t>(o + 0xc8) == m.at<int32_t>(o + 0x78) && m.at<int32_t>(o + 0xcc) == m.at<int32_t>(o + 0x7c)) {
                    if (m.at<int32_t>(o + 0x2c) > 1) {
                        // the next waypoint: the move is ordered with the x for the
                        // height too
                        const float x = cell_to_pos(game, m.at<int32_t>(o + 0x74), kGridW, cw);
                        const float z = cell_to_pos(game, m.at<int32_t>(o + 0x7c), kGridD, cd);
                        space_battle_order_move(game, battle, z, x, x, k);
                        for (int i = 0; i < m.at<int32_t>(o + 0x2c) - 1; i++)
                            std::memmove(m.ptr(o + 0x74 + static_cast<uint32_t>(i) * 0x10, 0x10),
                                         m.ptr(o + 0x84 + static_cast<uint32_t>(i) * 0x10, 0x10), 0x10);
                        m.at<int32_t>(o + 0x2c)--;
                    } else {
                        m.at<int32_t>(o + 0x15c) = 0;
                    }
                }
            }
            add_velocity(game, o);
            position_cells(game, battle, o);
            const uint32_t target = m.at<uint32_t>(o + 0x154);
            if (m.at<uint8_t>(o) && m.at<int32_t>(o + 0x15c) == 3 && target != 0 && m.at<int32_t>(o + 0x158) == 1 &&
                m.at<uint8_t>(target + 0x1d7)) {
                m.at<int32_t>(o + 0x15c) = 0;
                m.at<uint32_t>(o + 0x154) = 0;
                m.at<int32_t>(o + 0x158) = 0;
            }
        }
        if (m.at<int32_t>(o + 0x14) == 0 && !editor) {
            const uint32_t uk = static_cast<uint32_t>(k);
            const float r1 = f32(d(static_cast<float>(static_cast<int32_t>(uk * 0xc4845fu) % 0x2b)) / 1500.0f);
            const float r2 = f32(d(static_cast<float>(static_cast<int32_t>(uk * 0xbc6e0fu) % 0x2b)) / 1500.0f);
            const float r3 = f32(d(static_cast<float>(static_cast<int32_t>(uk * 0xc47f50u) % 0x2b)) / 1500.0f);
            m.at<float>(o + 0x148) = f32(d(r1) + m.at<float>(o + 0x148));
            m.at<float>(o + 0x14c) = f32(d(r2) + m.at<float>(o + 0x14c));
            m.at<float>(o + 0x150) = f32(d(r3) + m.at<float>(o + 0x150));
        }
        if (d(m.at<float>(o + 0x108)) > 0.01)
            m.at<int32_t>(o + 0x220) = 0;
        else
            m.at<int32_t>(o + 0x220)++;
        if (!editor) {
            const float r = static_cast<float>(static_cast<int32_t>(static_cast<uint32_t>(k) * 0x16df2bu) % 0x2a);
            const float den = f32(d(r) / 4.0f + 5.0f);
            const double q = d(static_cast<float>(m.at<int32_t>(o + 0x220))) / den;
            m.at<float>(o + 0x44) = f32(std::sin(q) * 0.01 + m.at<float>(o + 0x44));
        }
        place_object_model(game, battle, k);
        if (lightning_jump_step(game, o, o + 0x244, o + 0x44))
            for (int i = 0; i < m.at<int32_t>(o + 0x1b0); i++) { // half the damage vs its class, to every unit
                const int hits = m.at<int32_t>(0x7037f8 + static_cast<uint32_t>(m.at<int32_t>(o + 8)) * 4) / 2; // g_SpaceWeapon_Damage_Destructor
                apply_damage_to_ship(game, battle, o, i, hits, m.at<uint32_t>(m.at<uint32_t>(o + 0x248) + 0x14));
            }
    }
}

// Ship_UpdateAndExplosions (0x5807f0)(battle): the player's live ships turn a little
// more (+0x148 by the fraction of k * 1.23 / 0.015, times 0.015, plus 0.005) and are
// placed again; a retreating ship counts its steps (+0x1cc) and leaves the battle once
// it may jump (+0x1d0) faster than 3, or once it is farther from the centre than
// +0x834. A destroyed ship's explosion (+0x17c counting up) sounds and throws debris
// (the scene's).
void ship_update_and_explosions(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        if (m.at<uint8_t>(o)) {
            if (m.at<int32_t>(o + 0x14) == 0 && !m.at<uint8_t>(0xad2564)) {
                const double v = d(static_cast<float>(k)) * 1.23 / 0.015;
                m.at<float>(o + 0x148) = f32((v - std::floor(v)) * 0.015 + m.at<float>(o + 0x148) + 0.005);
                place_object_model(game, battle, k);
            }
            if (m.at<uint8_t>(o) && m.at<uint8_t>(o + 0x1d4)) {
                m.at<int32_t>(o + 0x1cc)++;
                if (m.at<int32_t>(o + 0x1d0) != 0 && m.at<float>(o + 0x108) > 3.0f)
                    remove_ship_from_battle(game, battle, o, 0, 1, 1); // jumps away
                if (vec3_distance(&m.at<float>(o + 0x44), &m.at<float>(battle + 0x1fb4)) > m.at<float>(battle + 0x834))
                    remove_ship_from_battle(game, battle, o, 0, 0, 0); // has left the field
            }
        }
        // a destroyed ship's explosion: +0x17c counts the steps; its flashes, sounds and
        // debris are the scene's, but their rand() calls are made here (each place is
        // three). A ship destroyed while retreating (+0x1d4) flashes until step 20 and
        // keeps counting; any other flashes now and then (40 of 100) until step 9 and
        // between 26 and 45, always at 16 and 17, and is done after 45 (+0x17c back to 0).
        if (!m.at<uint8_t>(o) && m.at<int32_t>(o + 0x17c) > 0) {
            const int n = ++m.at<int32_t>(o + 0x17c);
            const auto burst = [&] {
                explosion_flash(game, battle);
                explosion_sound(game, battle);
                for (int i = 0; i < 2; i++) {
                    crt_skip(game, 1); // the piece's size
                    spawn_debris(game, battle);
                }
            };
            if (m.at<uint8_t>(o + 0x1d4)) {
                if (n < 0x14) {
                    explosion_flash(game, battle);
                    explosion_sound(game, battle);
                }
            } else if (n < 10) {
                if (game.crt.rand() % 100 < 40) {
                    crt_skip(game, 3);
                    burst();
                }
            } else {
                if (n == 0x10 || n == 0x11) {
                    crt_skip(game, 3);
                    burst();
                }
                if (n == 0x14)
                    explosion_sound(game, battle); // the big one, one of three
                if (n >= 0x1a && n <= 0x2d && game.crt.rand() % 100 < 40) {
                    crt_skip(game, 5); // one unused, the place, which list of flashes
                    burst();
                }
                if (n > 0x2d)
                    m.at<int32_t>(o + 0x17c) = 0;
            }
        }
    }
}

void space_battle_run_step(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    if (!m.at<uint8_t>(battle + 0x1f7e))
        return;
    m.at<int32_t>(battle + 0xc4c)++;
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        const int busy = m.at<int32_t>(o + 0x1c0);
        for (int w = 0; w < m.at<int32_t>(o + 0x218); w++)
            if (busy == 0)
                m.at<int32_t>(m.at<uint32_t>(o + 0x21c) + static_cast<uint32_t>(w) * 0x70 + 0xc)--; // the reloads
        if (m.at<float>(o + 0x170) == 0.0f && m.at<uint8_t>(o))
            m.at<float>(o + 0x170) = f32(static_cast<double>(m.at<float>(m.at<uint32_t>(o + 0x214) + 0x10)) * 1000.0);
    }
    if (!m.at<uint8_t>(0x990cf9)) { // g_Game_Paused
        if (m.at<uint8_t>(battle + 0x2dd4))
            m.at<uint8_t>(battle + 0x2dd6) = 1;
        const float t = f32(static_cast<double>(m.at<float>(battle + 0xc40)) - 1.0);
        m.at<uint8_t>(battle + 0x2dd4) = 0;
        m.at<float>(battle + 0xc40) = t;
        if (t < 0.0f) { // the computer players' turn, every 10 steps
            m.at<float>(battle + 0xc40) = 10.0f;
            g_form_stack = {};
            for (int e = 0; e < 19; e++) {
                const uint32_t sr = battle + static_cast<uint32_t>(e) * 0x6c;
                if (m.at<int32_t>(0x9a301c) != 0 || !m.at<uint8_t>(sr + 0x50)) // g_Debug_AIDisabled; a computer side
                    continue;
                m.at<int32_t>(battle + 0x1424) = e;
                m.at<uint32_t>(battle + 0x1428) = battle + 0xca0 + static_cast<uint32_t>(e) * 19;
                if (m.at<int32_t>(sr + 0x4c) == 0) {
                    ai_form_groups(game, battle, e, 2);
                    m.at<int32_t>(battle + 0x4c + static_cast<uint32_t>(m.at<int32_t>(battle + 0x1424)) * 0x6c)++;
                } else {
                    ai_check_retreat(game, battle);
                    ai_move_groups(game, battle);
                }
            }
        }
        find_nearest_attackers(game, battle);
        fire_planet_defences(game, battle);
        std::vector<uint32_t> asteroids;
        for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
            const uint32_t o = object_at(game, battle, k);
            if (m.at<uint8_t>(o) && m.at<int32_t>(o + 0x14) == 0)
                asteroids.push_back(o);
        }
        add_object_lines(game, battle);
        int type = 0;
        for (uint32_t t = 0x7020e0; t < 0x7033a0; t += 0x78, type++) {
            move_type_shots(game, battle, t, asteroids);
            update_type_sprites(game, battle, t, type);
        }
        update_jammers_and_cloaks(game, battle);
        fighter_group_update(game, battle);
        update_shot_sprites(game, battle);
        update_ship_fire(game, battle);
        move_ships(game, battle);
        emit_exhaust(game, battle);
        animate_debris(game, battle);
        ship_update_and_explosions(game, battle);
        fighter_group_service(game, battle);
    }
    if (m.at<uint8_t>(battle + 0x1f7c)) {
        for (uint32_t k = 0; k < 5; k++)
            update_particles(game, m.at<uint32_t>(battle + 0x142c + k * 0x38), m.at<uint32_t>(battle + 0x143c + k * 0x38));
        update_particles(game, m.at<uint32_t>(battle + 0x15c8), m.at<uint32_t>(battle + 0x16bc));
    }
    animate_scene(game, battle);
    if (!m.at<uint8_t>(0xad2564) && !m.at<uint8_t>(battle + 0x2008) && check_end(game, battle)) {
        m.at<uint8_t>(battle + 0x200a) = 1;
        const int view = game.screen_view >= 0 ? game.screen_view : m.at<int32_t>(0x99c008);
        if (view == 0xb) {
            int32_t& requested = m.at<int32_t>(0x98fd50); // g_RequestedViewMode
            if (m.at<uint8_t>(0x96e40c)) { // g_UI_AnimInProgress
                requested = 2;
                return;
            }
            if (m.at<uint8_t>(battle + 0x1f7c) && requested != 3) {
                requested = 2; // back to the starmap
                set_game_speed(game, 1, false); // ResumeNormalGameSpeed
                // a battle at a planet (+0x2054) not yet invading (+0x2055): the side's
                // (+0xe98) ships left and its fleet (+0xea0) carrying troops (+0x5c) invade
                // the planet (+0x1f78)
                const int fleet = m.at<int32_t>(battle + 0xea0);
                if (m.at<uint8_t>(battle + 0x2054) && !m.at<uint8_t>(battle + 0x2055) &&
                    m.at<int32_t>(battle + 0x2b90 + static_cast<uint32_t>(m.at<int32_t>(battle + 0xe98)) * 4) > 0 &&
                    field<int32_t>(game.fleet(fleet), 0x5c) > 0) {
                    start_planet_invasion(game, fleet, m.at<int32_t>(battle + 0x1f78));
                    m.at<uint8_t>(battle + 0x2055) = 1;
                }
            }
        }
    }
}

void space_battles_update_all(Game& game)
{
    auto& m = game.mem;
    const int current = m.at<int32_t>(0xabb210);
    for (int b = 0; b < 10; b++) {
        const uint32_t battle = 0xa9e6c8 + static_cast<uint32_t>(b) * 0x2dec;
        m.at<uint32_t>(0x6f1490) = battle;
        m.at<int32_t>(0xabb210) = b;
        if (!m.at<uint8_t>(battle + 0x1f7e))
            continue;
        if (m.at<uint32_t>(battle + 0x2de4) != 0)
            throw std::logic_error("SpaceBattle_Update: the battle's script objects (+0x2de4) are not ported");
        for (int k = 0; k < m.at<int32_t>(0x96e434); k++) // g_BattleSpeedMultiplier
            space_battle_run_step(game, battle);
    }
    m.at<uint32_t>(0x6f1490) = 0xa9e6c8 + static_cast<uint32_t>(current) * 0x2dec;
    m.at<int32_t>(0xabb210) = current;
}

// SpaceBattle_EnterView (0x569f30, on the view request 0xb): the screen frame that
// opens the battle screen sets up the current battle's scene (SpaceBattle_SetupScene,
// 0x5764c0) once (+0x1f7e running, +0x1f7c not yet set). Its simulation state: the
// scene flag, the end flag +0x2008 cleared, the scene scale +0x1fd8 = 0.0004, the
// centre +0x1fb4 zeroed, all the player's ships selected (SpaceBattle_SelectAllOwn),
// one SpaceBattle_AnimateScene (asteroid spins, and the jammers' countdown: one more
// step of it than the battle's own steps), the wings' sprites,
// SpaceBattle_AddObjectLines, +0x1fe8 = 1 and +0x200c, +0x200b, +0x1d31 cleared. The
// camera glide that follows ends in SpaceBattle_ScaleScene(2500) (0x58a67c): the scale
// becomes 1. The models, sprites, stars (with their own srand and rand), camera and
// panel are the screen's. The port runs the glide's end at once: the original's frames
// finish it while the battle waits paused.
void space_battle_enter_view(Game& game)
{
    auto& m = game.mem;
    const uint32_t battle = 0xa9e6c8 + static_cast<uint32_t>(m.at<int32_t>(0xabb210)) * 0x2dec;
    if (!space_battle_setup_scene_state(game))
        return;
    // SpaceBattle_ScaleScene(2500)
    m.at<float>(battle + 0x1fd8) = f32(2500.0 * d(m.at<float>(battle + 0x1fd8)));
}

// SpaceBattle_SetupScene's simulation state (see space_battle_enter_view), without the
// glide's ScaleScene(2500): for the battle screen, whose glide ends in
// space_battle_scale_scene. False when there is no scene to set up.
bool space_battle_setup_scene_state(Game& game)
{
    auto& m = game.mem;
    const uint32_t battle = 0xa9e6c8 + static_cast<uint32_t>(m.at<int32_t>(0xabb210)) * 0x2dec;
    if (!m.at<uint8_t>(battle + 0x1f7e) || m.at<uint8_t>(battle + 0x1f7c))
        return false;
    m.at<uint32_t>(0x6f1490) = battle;
    m.at<uint8_t>(battle + 0x1f7c) = 1;
    m.at<uint8_t>(battle + 0x2008) = 0;
    m.at<uint32_t>(battle + 0x1fd8) = 0x39d1b717;
    zero(game, battle + 0x1fb4, 0xc);
    select_all_own(game, battle);
    animate_scene(game, battle);
    update_shot_sprites(game, battle);
    add_object_lines(game, battle);
    m.at<uint8_t>(battle + 0x1fe8) = 1;
    m.at<int32_t>(battle + 0x200c) = 0;
    m.at<uint8_t>(battle + 0x200b) = 0;
    m.at<uint8_t>(battle + 0x1d31) = 0;
    return true;
}

// SpaceBattle_ScaleScene (0x58b510)(f)'s battle part: the scene scale +0x1fd8 times f,
// +0x1d31 cleared, SpaceBattle_AddObjectLines, the wings' sprites
// (SpaceBattle_UpdateShotSprites) and each shot type's (SpaceBattle_UpdateTypeSprites,
// the types 0x7020e0.. 0x78 apart up to 0x7033a0). The camera, the scene's objects and
// the starmap's are the screen's.
// The bolts to draw (SpaceBattle_DrawCombatEffects, 0x56e420): the seven of each
// lightning shot, then the live ships' and the live wings'
std::vector<uint32_t> lightning_bolts(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    std::vector<uint32_t> out;
    const uint32_t type = 0x7020e0 + 0x15 * 0x78;
    const uint32_t shots = m.at<uint32_t>(type + 0x74);
    for (int k = 0; shots != 0 && k < m.at<int32_t>(type + 0x14); k++) {
        const uint32_t s = shots + static_cast<uint32_t>(k) * 0xa8;
        if (m.at<uint32_t>(s + 0x14) != 0 && m.at<int32_t>(s + 0x1c) == 0)
            for (uint32_t i = 0; i < 7; i++)
                out.push_back(m.at<uint32_t>(s + 0x8c + i * 4));
    }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++) {
        const uint32_t o = object_at(game, battle, k);
        if (m.at<uint8_t>(o) && m.at<uint32_t>(o + 0x244) != 0)
            out.push_back(m.at<uint32_t>(o + 0x244));
    }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc2c); k++) {
        const uint32_t w = m.at<uint32_t>(battle + 0xc24) + static_cast<uint32_t>(k) * 0xa8;
        if (m.at<uint8_t>(w) && m.at<uint32_t>(w + 0x90) != 0)
            out.push_back(m.at<uint32_t>(w + 0x90));
    }
    return out;
}

void space_battle_scale_scene(Game& game, uint32_t battle, float f)
{
    auto& m = game.mem;
    m.at<uint8_t>(battle + 0x1d31) = 0;
    m.at<float>(battle + 0x1fd8) = m.at<float>(battle + 0x1fd8) * f;
    add_object_lines(game, battle);
    update_shot_sprites(game, battle);
    for (uint32_t t = 0x7020e0, i = 0; t < 0x7033a0; t += 0x78, i++)
        update_type_sprites(game, battle, t, static_cast<int>(i));
    for (uint32_t b : lightning_bolts(game, battle))
        bolt_scale(game, b, f);
}

// SpaceBattle_FreeScene (0x58a890)'s battle part, once +0x1f7c is set: the scene's
// handles (0xe4 dwords from +0x16f4) cleared, each object's model +0x34, the scene
// flag +0x1f7c cleared.
void space_battle_free_scene_state(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    if (!m.at<uint8_t>(battle + 0x1f7c))
        return;
    const int n = m.at<int32_t>(battle + 0xc28);
    for (int i = 0; i < n; i++)
        m.at<uint32_t>(m.at<uint32_t>(battle + 0xc20) + static_cast<uint32_t>(i) * 600 + 0x34) = 0;
    zero(game, battle + 0x16f4, 0xe4 * 4);
    m.at<float>(0xb821f4) = 0; // g_SpaceBattle_EnterProgress
    m.at<uint8_t>(battle + 0x1f7c) = 0;
}

// SpaceBattle_AddObjectLines, for the battle screen's SpaceBattle_ShiftScene
void space_battle_add_object_lines(Game& game, uint32_t battle)
{
    add_object_lines(game, battle);
}

void space_battle_set_weapon_mask(Game& game, uint32_t battle, int object, uint32_t and_mask, uint32_t or_mask)
{
    auto& m = game.mem;
    const uint32_t o = m.at<uint32_t>(battle + 0xc20) + static_cast<uint32_t>(object) * 600;
    if (m.at<uint8_t>(o))
        m.at<uint32_t>(o + 0x1bc) = (and_mask & m.at<uint32_t>(o + 0x1bc)) | or_mask;
}

// The battle screen's orders as the commands 0x71..0x77 give them (Net_ProcessSpaceBattleCommands)
void space_battle_order_ship_attack(Game& game, uint32_t battle, int ship, int target)
{
    order_ship_attack(game, battle, ship, target);
}

void space_battle_process_retreat(Game& game, uint32_t battle, int empire)
{
    process_retreat(game, battle, empire);
}

// SpaceBattle_OrderAttackDefence (0x5797d0)(ship, defence): a ship with weapons attacks
// a planet defence (+0xc94, 0xa8 each): +0x158 = 2, +0x15c = 3, +0x154 the defence.
void space_battle_order_attack_defence(Game& game, uint32_t battle, int ship, int defence)
{
    auto& m = game.mem;
    if (defence == -1)
        return;
    const uint32_t o = object_at(game, battle, ship);
    if (m.at<float>(o + 0x168) == 0.0f)
        return;
    m.at<int32_t>(o + 0x158) = 2;
    m.at<int32_t>(o + 0x15c) = 3;
    m.at<uint32_t>(o + 0x154) = m.at<uint32_t>(battle + 0xc94) + static_cast<uint32_t>(defence) * 0xa8;
}

// SpaceBattle_SetDefenceTarget (0x579840)(defence, target): the defence's +0x98.
void space_battle_set_defence_target(Game& game, uint32_t battle, int defence, int target)
{
    if (target != -1)
        game.mem.at<int32_t>(game.mem.at<uint32_t>(battle + 0xc94) + 0x98 + static_cast<uint32_t>(defence) * 0xa8) = target;
}

// Command 0x76: every ship of the object leaves the battle as killed
void space_battle_remove_object(Game& game, uint32_t battle, int object)
{
    auto& m = game.mem;
    for (int n = m.at<int32_t>(object_at(game, battle, object) + 0x1b0); n > 0; n--)
        remove_ship_from_battle(game, battle, m.at<uint32_t>(battle + 0xc20) + static_cast<uint32_t>(object) * 600, 0, 1, 1);
}

// InitSpaceBattleData (0x573ea0)(battle): a running battle's (+0x1f7e) heap blocks
// freed: every used shot type's lists (+0x3c sprites, +0x74 shots), each object's unit
// list (+0x28), +0x1ca4, +0xc1c, the objects (+0xc20), the five particle lists
// (+0x142c, 0x38 apart) and each of the 19 sides' group lists (+8, 0x1c each with its
// +0x18 member list) and +0x5c; then +0x1f7e and +0x1f7c cleared.
void init_space_battle_data(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    if (!m.at<uint8_t>(battle + 0x1f7e))
        return;
    auto release = [&](uint32_t slot) {
        if (m.at<uint32_t>(slot))
            m.free(m.at<uint32_t>(slot));
        m.at<uint32_t>(slot) = 0;
    };
    for (uint32_t b : lightning_bolts(game, battle)) // (left behind in the original)
        bolt_free(game, b);
    for (uint32_t t = 0x7020e0; t < 0x7033a0; t += 0x78)
        if (m.at<uint8_t>(t)) {
            release(t + 0x3c);
            release(t + 0x74);
        }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc28); k++)
        release(m.at<uint32_t>(battle + 0xc20) + static_cast<uint32_t>(k) * 600 + 0x28);
    release(battle + 0x1ca4);
    release(battle + 0xc1c);
    release(battle + 0xc20);
    for (uint32_t k = 0; k < 5; k++)
        release(battle + 0x142c + k * 0x38);
    for (uint32_t e = 0; e < 19; e++) {
        const uint32_t sr = battle + e * 0x6c;
        for (int g = 0; g < m.at<int32_t>(sr + 4); g++)
            release(m.at<uint32_t>(sr + 8) + static_cast<uint32_t>(g) * 0x1c + 0x18);
        release(sr + 8);
        release(sr + 0x5c);
    }
    m.at<uint8_t>(battle + 0x1f7e) = 0;
    m.at<uint8_t>(battle + 0x1f7c) = 0;
}

// SpaceBattle_Finish (0x580730)(battle): the winner (+0xc48) to g_SpaceBattle_Winner,
// Story_OnSpaceBattleEnd (0x5dc871)(the battle's fleet table +0xe80, its +0x1420
// entries, with a story pass), then InitSpaceBattleData.
// SpaceBattle_UpdateStatus (0x58d7b0)(battle), thiscall, from the battle screen's tick
// (SpaceBattleUI_Tick) every 6th frame (+0x2050 counts down from 5). Not here: the
// panel totals (+0x2014..+0x204c), screen-only.
//  - each empire's strength (+0x54 + e * 0x6c): its ships' firepower (design +0x2c per
//    unit; an object without units (+0x28 list starts below 0) the +0x28 of its
//    +0x21c wings, 0x70 bytes each, +0x218 of them), also kept per object (+0x250);
//    the orbital stacks (+0xc24, 0xa8 bytes: design +0x6c, empire +0x70, count +0x80)
//    and the planet's guns (+0xc94 records with +0x14 >= 0: the building's item
//    firepower) for the planet's owner (+0xc8c);
//  - +0x68 + e * 0x6c: the empire still has a ship that can act (not leaving
//    +0x1c0, not jammed +0x1d4, not captured +0x1c4, design speed +0x14 not 0) or an
//    orbital stack not gone (+0x88);
//  - once per battle (+0x2de8, set by ClearSpaceBattleSlot): an empire with strength
//    below a third of one of its enemies' (+0xca0 = 1) is marked (+0 + e * 0x6c),
//    and each fleet unit of a marked empire's ship gains a crew level (unit +4).
//    Bug: the ship is never advanced: it is the one the loops above left, the last
//    object, whose units each gain as many levels as the battle has objects
//    (freegame, tick ~148,000: a unit of fleet 30 went from 0 to 29; the level
//    scales its shots' damage in later battles, +0x1a4).
void space_battle_update_status(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    const int n = m.at<int32_t>(battle + 0xc28);
    const auto designs = [&](int e, int d) { return field<int32_t>(unit_design(game, e, d), 0x2c); };
    for (uint32_t e = 0; e < 19; e++)
        m.at<int32_t>(battle + 0x54 + e * 0x6c) = 0;
    for (int k = 0; k < n; k++) {
        const uint32_t o = object_at(game, battle, k);
        const int owner = m.at<int32_t>(o + 0x14);
        if (!m.at<uint8_t>(o) || owner == 0)
            continue;
        const uint32_t units = m.at<uint32_t>(o + 0x28);
        int sum = 0;
        if (m.at<int32_t>(units) < 0) {
            for (int w = 0; w < m.at<int32_t>(o + 0x218); w++)
                sum += m.at<int32_t>(m.at<uint32_t>(o + 0x21c) + static_cast<uint32_t>(w) * 0x70 + 0x28);
        } else {
            for (int u = 0; u < m.at<int32_t>(o + 0x1b0); u++) {
                const int unit = m.at<int32_t>(units + static_cast<uint32_t>(u) * 4);
                if (unit >= 0)
                    sum += designs(m.at<int32_t>(o + 0x1c8), field<int16_t>(game.fleet_unit(unit), 2));
            }
        }
        m.at<int32_t>(o + 0x250) = sum;
        m.at<int32_t>(battle + 0x54 + static_cast<uint32_t>(owner) * 0x6c) += sum;
    }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc2c); k++) {
        const uint32_t s = m.at<uint32_t>(battle + 0xc24) + static_cast<uint32_t>(k) * 0xa8;
        if (!m.at<uint8_t>(s))
            continue;
        const int e = m.at<int32_t>(s + 0x70);
        m.at<int32_t>(battle + 0x54 + static_cast<uint32_t>(e) * 0x6c) += designs(e, m.at<int32_t>(s + 0x6c)) * m.at<int32_t>(s + 0x80);
    }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc90); k++) {
        const uint32_t g = m.at<uint32_t>(battle + 0xc94) + static_cast<uint32_t>(k) * 0xa8;
        const int b = m.at<int32_t>(g + 0x84);
        if (m.at<int32_t>(g + 0x14) < 0 || b == 0)
            continue;
        const unsigned type = game.buildings[static_cast<std::size_t>(m.at<int32_t>(battle + 0x1f78))].at(static_cast<std::size_t>(b)).type();
        if (type != 0)
            m.at<int32_t>(battle + 0x54 + static_cast<uint32_t>(m.at<int32_t>(battle + 0xc8c)) * 0x6c) +=
                m.at<int32_t>(0x6a18b4 + m.at<uint8_t>(0x6a2288 + type * 0x24u) * 4u); // g_Item_Firepower, g_BuildingTypeData
    }
    for (uint32_t e = 0; e < 19; e++)
        m.at<uint8_t>(battle + 0x68 + e * 0x6c) = 0;
    for (int k = 0; k < n; k++) {
        const uint32_t o = object_at(game, battle, k);
        if (m.at<uint8_t>(o) && m.at<int32_t>(o + 0x1c0) == 0 && !m.at<uint8_t>(o + 0x1d4) && m.at<int32_t>(o + 0x1c4) == 0 &&
            m.at<float>(m.at<uint32_t>(o + 0x214) + 0x14) != 0.0f)
            m.at<uint8_t>(battle + 0x68 + static_cast<uint32_t>(m.at<int32_t>(o + 0x1c8)) * 0x6c) = 1;
    }
    for (int k = 0; k < m.at<int32_t>(battle + 0xc2c); k++) {
        const uint32_t s = m.at<uint32_t>(battle + 0xc24) + static_cast<uint32_t>(k) * 0xa8;
        if (m.at<uint8_t>(s) && !m.at<uint8_t>(s + 0x88))
            m.at<uint8_t>(battle + 0x68 + static_cast<uint32_t>(m.at<int32_t>(s + 0x70)) * 0x6c) = 1;
    }
    if (!m.at<uint8_t>(battle + 0x2de8))
        return;
    m.at<uint8_t>(battle + 0x2de8) = 0;
    for (uint32_t e = 0; e < 19; e++) {
        const int own = m.at<int32_t>(battle + 0x54 + e * 0x6c);
        if (own == 0)
            continue;
        for (uint32_t f = 0; f < 19; f++)
            if (m.at<uint8_t>(battle + 0xca0 + e * 19 + f) == 1 && own < m.at<int32_t>(battle + 0x54 + f * 0x6c) * 3)
                m.at<uint8_t>(battle + e * 0x6c) = 1;
    }
    if (n <= 0)
        return;
    const uint32_t o = object_at(game, battle, n - 1); // the bug: the same object every time
    for (int k = 0; k < n; k++) {
        const int owner = m.at<int32_t>(o + 0x14);
        const uint32_t units = m.at<uint32_t>(o + 0x28);
        if (!m.at<uint8_t>(o) || owner == 0 || m.at<int32_t>(units) < 0 || m.at<int32_t>(o + 0x1b0) <= 0)
            continue;
        if (!m.at<uint8_t>(battle + static_cast<uint32_t>(owner) * 0x6c))
            continue;
        for (int u = 0; u < m.at<int32_t>(o + 0x1b0); u++) {
            const int unit = m.at<int32_t>(units + static_cast<uint32_t>(u) * 4);
            if (unit < 0) // only the first entry is checked: the original writes before g_FleetUnits
                unported_step("SpaceBattle_UpdateStatus (a crew level for a lost unit, below the unit table)");
            game.fleet_unit(unit)[4]++;
        }
    }
}

void space_battle_finish(Game& game, uint32_t battle)
{
    auto& m = game.mem;
    m.at<uint8_t>(0x993a21) = 0; // g_SpaceBattle_FinishClearedByte_NeverRead
    m.at<int32_t>(0x96e320) = m.at<int32_t>(battle + 0xc48); // g_SpaceBattle_Winner
    const int n = m.at<int32_t>(battle + 0x1420);
    m.at<uint8_t>(0xba137c) = 0; // g_StoryTrig_SpaceBattlePlayerSide_Unused
    for (int i = 0; i < n; i++)
        if (m.at<int32_t>(battle + 0xe80 + 0x18 + static_cast<uint32_t>(i) * 0x30) == m.at<int32_t>(0x6d2c68)) // g_Player_EmpireID
            m.at<uint8_t>(0xba137c) = 1;
    m.at<uint32_t>(0xba426c) = battle + 0xe80; // g_StoryActiveObjectPtr
    m.at<int32_t>(0xba1378) = n;               // g_StoryActiveObjectType
    m.at<uint8_t>(0xba24ab) = 1;               // g_StoryTrig_SpaceBattleEnded
    m.at<int32_t>(0xba1420) = 0;               // g_StoryBattle_NoWarDeclaration
    update_story_state(game, true);
    init_space_battle_data(game, battle);
}

// SpaceBattle_LeaveView (0x56a1b0; the view change away from the battle screen),
// single player. Its first call (+0x2008 clear) only starts the zoom-out
// (SpaceBattle_StartLeaving: +0x2008 = 1, the camera's) and pauses the game; the second,
// once the zoom-out is over, frees the scene and, for an ended battle (+0x200a),
// finishes it (SpaceBattle_Finish). The checker calls this when the recording's view
// leaves 0xb: both calls have happened by then. The freed scene (+0x1f7c clear) is
// set up again when the player comes back to the battle (campaign2, tick 96,871: the
// options screen and back; without it +0x2008 stayed set and the scene was not
// animated or its ships selected again, and a wing fired a battle frame late at
// tick 97,164).
void space_battle_leave_view(Game& game)
{
    auto& m = game.mem;
    const uint32_t battle = 0xa9e6c8 + static_cast<uint32_t>(m.at<int32_t>(0xabb210)) * 0x2dec;
    m.at<uint32_t>(0x6f1490) = battle;
    if (!m.at<uint8_t>(battle + 0x1f7c))
        return;
    m.at<uint8_t>(battle + 0x2008) = 1;
    space_battle_free_scene_state(game, battle);
    if (m.at<uint8_t>(battle + 0x200a)) {
        if (m.at<uint8_t>(0x99c582))
            throw std::logic_error("SpaceBattle_LeaveView: a network game's end (message 0x44d) is not ported");
        space_battle_finish(game, battle);
        m.at<int32_t>(0x99c690) = 0; // g_SpaceBattle_SpeedLocked
    } else {
        m.at<int32_t>(0x99c690) = 1;
    }
}

} // namespace ig2
