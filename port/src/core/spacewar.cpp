#include "core/spacewar.h"

#include "core/game.h"
#include "core/globals.h"

#include <cmath>
#include <cstring>
#include <stdexcept>

namespace ig2 {

namespace {

// __ftol on the x87 (truncation toward zero; out of the int range: 0x80000000)
int32_t ftol(double v)
{
    if (!(v > -2147483649.0 && v < 2147483648.0))
        return static_cast<int32_t>(0x80000000u);
    return static_cast<int32_t>(v);
}

float f32(double v) { return static_cast<float>(v); }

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

// CreateRotationMatrixFromEuler (0x4019c0)(a, b, c, out[9])
void rotation_from_euler(float a, float b, float c, float* out)
{
    const float sa = f32(std::sin(static_cast<double>(a))), ca = f32(std::cos(static_cast<double>(a)));
    const float sb = f32(std::sin(static_cast<double>(b))), cb = f32(std::cos(static_cast<double>(b)));
    const float sc = f32(std::sin(static_cast<double>(c))), cc = f32(std::cos(static_cast<double>(c)));
    out[6] = sb;
    out[0] = f32(static_cast<double>(cc) * cb);
    const float t = f32(static_cast<double>(cc) * sb);
    out[1] = f32(-(static_cast<double>(t) * sa) - static_cast<double>(sc) * ca);
    out[2] = f32(static_cast<double>(sc) * sa - static_cast<double>(t) * ca);
    out[3] = f32(static_cast<double>(sc) * cb);
    const float u = f32(static_cast<double>(sc) * sb);
    out[4] = f32(static_cast<double>(cc) * ca - static_cast<double>(u) * sa);
    out[5] = f32(-(static_cast<double>(u) * ca) - static_cast<double>(cc) * sa);
    out[7] = f32(static_cast<double>(cb) * sa);
    out[8] = f32(static_cast<double>(cb) * ca);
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
        const double r = static_cast<double>(m.at<float>(kTemplateScale + row)) * 1024.0 / m.at<float>(battle + 0x804);
        m.at<int32_t>(0x6fbe98 + row) = ftol(r / 2.0 + 1.0); // g_SpaceBattle_ModelExtentA_Unused
        m.at<int32_t>(0x6fbe9c + row) = ftol(r / 2.0);       // g_SpaceBattle_ModelExtentB_Unused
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
            if (seen != -1) {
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

} // namespace ig2
