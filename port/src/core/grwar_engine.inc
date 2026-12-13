// The played ground battle (grwar.cpp of the original, 0x40f650..0x425a60): what
// GrWar_UpdateProjectiles runs each tick for the planet on the colony screen. Included
// by grwar.cpp inside an anonymous namespace, after the helpers it uses.
//
// The x87 runs at 53-bit precision: intermediates are doubles, each fstp DWORD is an
// f32(). The colony screen's own objects (CreateVisualEffect's particles at the
// battle's +0, the shots' 3D objects, sounds) are not made: nothing in the simulation
// reads them. The C runtime rand() calls for them are not mirrored either (the checker
// sets the C runtime state at each tick).

using x87::d;
using x87::f32;

constexpr double kPi = 3.1415;  // 0x67e490
constexpr double k2Pi = 6.283;  // 0x67e480
constexpr int kNone = 10000;    // no target

double planet_w(Game& game) { return game.mem.at<float>(0x6aea8c); } // g_PlanetWidth
double planet_h(Game& game) { return game.mem.at<float>(0x6aea90); } // g_PlanetHeight
int speed_mult(Game& game) { return game.mem.at<int32_t>(0x96e434); } // g_BattleSpeedMultiplier
int not_paused(Game& game) { return game.mem.at<uint8_t>(0x990cf9) == 0 ? 1 : 0; } // g_Game_Paused

[[noreturn]] void engine_not_ported(const char* what)
{
    throw std::logic_error(std::string("ground battle: ") + what + " (not ported)");
}

// The group's live member count, cached at +0x128 while +0x125 is set (cleared at
// the start of each UpdateUnitGroup and when members come or go).
int live_members(GroundUnit& u)
{
    if (!u.raw[0x125]) {
        int n = 0;
        for (int i = 0; i < u.get<int32_t>(0x190); i++)
            if (u.list154.at(static_cast<std::size_t>(i)) > 0)
                n++;
        u.raw[0x125] = 1;
        u.set<int32_t>(0x128, n);
    }
    return u.get<int32_t>(0x128);
}

// A building's centre on the colony map from its grid cell (+0xc, +0x10, truncated):
// the cell halved, /99*100, then x = -(W*a/99 - W/2), y = H*b/99 - H/2.
void building_point(Game& game, const BuildingRecord& r, float& x, float& y)
{
    const double w = planet_w(game), h = planet_h(game);
    float a = f32(ftol_x87(r.get<float>(0xc)));
    float b = f32(ftol_x87(r.get<float>(0x10)));
    a = f32(d(a) / 2.0);
    b = f32(d(b) / 2.0);
    a = f32(d(a) / 99.0 * 100.0);
    b = f32(d(b) / 99.0 * 100.0);
    x = f32(-(w * a / 99.0 - w / 2.0));
    y = f32(h * b / 99.0 - h / 2.0);
}

// A grid cell's centre (the path's next cell): (cell + 0.5) halved, /99*100, then as
// building_point.
void cell_point(Game& game, int gx, int gy, float& x, float& y)
{
    const double w = planet_w(game), h = planet_h(game);
    float a = f32(static_cast<double>(gx) + 0.5), b = f32(static_cast<double>(gy) + 0.5);
    a = f32(d(a) / 2.0);
    b = f32(d(b) / 2.0);
    a = f32(d(a) / 99.0 * 100.0);
    b = f32(d(b) / 99.0 * 100.0);
    x = f32(-(d(a) * w / 99.0 - w / 2.0));
    y = f32(d(b) * h / 99.0 - h / 2.0);
}

// The grid cell (0..198) of a map position: floor(((W/2 - x)*99/W/100)*198) and
// floor(((H/2 + y)*99/H/100)*198), each first stored as a float.
void position_cell(Game& game, float x, float y, int& gx, int& gy)
{
    const double w = planet_w(game), h = planet_h(game);
    const float fx = f32((w / 2.0 - x) * 99.0 / w / 100.0 * 198.0);
    const float fy = f32((h / 2.0 + y) * 99.0 / h / 100.0 * 198.0);
    gx = ftol_x87(std::floor(d(fx)));
    gy = ftol_x87(std::floor(d(fy)));
}

void set_unit_cell(Game& game, GroundUnit& u)
{
    int gx, gy;
    position_cell(game, u.get<float>(0x1d4), u.get<float>(0x1d8), gx, gy);
    u.set<int32_t>(0x1a0, gx);
    u.set<int32_t>(0x1a4, gy);
}

// The target's map point: a group's position, a building's centre.
void target_point(Game& game, int p, int target, float& x, float& y)
{
    if (target < 0) {
        building_point(game, building_at(game, p, -target), x, y);
    } else {
        GroundUnit& t = unit_at(game, p, target);
        x = t.get<float>(0x1d4);
        y = t.get<float>(0x1d8);
    }
}

// The target's grid cell: a group's +0x1a0/+0x1a4, a building's +0xc/+0x10 truncated.
void target_cell(Game& game, int p, int target, int& gx, int& gy)
{
    if (target < 0) {
        const BuildingRecord& r = building_at(game, p, -target);
        gx = ftol_x87(r.get<float>(0xc));
        gy = ftol_x87(r.get<float>(0x10));
    } else {
        GroundUnit& t = unit_at(game, p, target);
        gx = t.get<int32_t>(0x1a0);
        gy = t.get<int32_t>(0x1a4);
    }
}

// sqrt(dy*dy + dx*dx) of two grid-cell differences (each to a float first), to a float.
float cell_distance(int dx, int dy)
{
    const float fx = f32(dx), fy = f32(dy);
    return f32(std::sqrt(d(fy) * fy + d(fx) * fx));
}

// --- the unit's position on the terrain ---------------------------------------------

// The terrain map coordinates of a position (Colony_GetTerrainHeight's x, y).
void terrain_xy(Game& game, float x, float y, float& fx, float& fy)
{
    const double w = planet_w(game), h = planet_h(game);
    fx = f32(49.0 - (w / 2.0 + x) / w * 50.0 * 49.0 / 50.0);
    fy = f32((h / 2.0 + y) / h * 50.0 * 49.0 / 50.0);
}

float terrain_at(Game& game, float x, float y, int planet_index)
{
    float fx, fy;
    terrain_xy(game, x, y, fx, fy);
    return colony_get_terrain_height(game, fx, fy, planet_index);
}

// TransformCoordinate_ViewToGrid (0x408e20)(x, y, angle, planet, M, out): out is the
// point on the terrain (height, x, y); M the orientation of a unit standing there,
// facing angle: from the terrain heights 1/100 ahead (Q1) and to the side (Q2).
void view_to_grid(Game& game, float x, float y, float angle, int planet_index, float* mat, float* out)
{
    const float h = terrain_at(game, x, y, planet_index);
    float p[3] = {h, x, y};
    const float a = f32(std::sin(-d(angle)) / 100.0);
    const float b = f32(std::cos(-d(angle)) / 100.0);
    float q1[3] = {0, f32(d(a) + x), f32(d(b) + y)};
    float q2[3] = {0, f32(d(b) + x), f32(d(-a) + y)};
    q1[0] = terrain_at(game, q1[1], q1[2], planet_index);
    q2[0] = terrain_at(game, q2[1], q2[2], planet_index);
    float o0[3], o1[3];
    x87::subtract(q1, p, o0);
    x87::subtract(q2, p, o1);
    x87::vector_normalize(o0);
    x87::vector_normalize(o1);
    float mv[9], e[9];
    x87::view_matrix(o1, o0, mv);
    uint32_t bits = 0xbfc90e56u;
    float turn;
    std::memcpy(&turn, &bits, sizeof turn);
    x87::rotation_from_euler(0, 0, turn, e);
    x87::mat_mul(e, mv, mat);
    std::memcpy(out, p, sizeof p);
}

// GrWar_SetMoveTarget (0x419ee0)(M, angle, S, snap): S, the unit's smoothed
// orientation, follows M turned back by the heading: each row jumps when within 0.3,
// else moves 0.3 toward it and is normalized. M becomes S turned by the heading.
void set_move_target(float* mat, float angle, float* s, bool snap)
{
    const float axis[3] = {1, 0, 0};
    float r[9], rt[9], t[9];
    x87::rotation_matrix(axis, angle, r);
    x87::transpose(r, rt);
    x87::mat_mul(mat, rt, t);
    if (snap) {
        std::memcpy(s, t, sizeof t);
    } else {
        float diff[3][3], dist[3];
        const float zero[3] = {0, 0, 0};
        for (int i = 0; i < 3; i++) {
            for (int k = 0; k < 3; k++)
                diff[i][k] = f32(d(t[i * 3 + k]) - s[i * 3 + k]);
            dist[i] = x87::vector3_distance(zero, diff[i]);
        }
        for (int i = 0; i < 3; i++) {
            float* row = s + i * 3;
            if (d(dist[i]) < 0.3) {
                std::memcpy(row, t + i * 3, 3 * sizeof(float));
                continue;
            }
            x87::vector_normalize(diff[i]);
            float v[3];
            for (int k = 0; k < 3; k++)
                v[k] = row[k] = f32(d(diff[i][k]) * 0.3 + row[k]);
            x87::vector_normalize(v);
            std::memcpy(row, v, sizeof v);
        }
    }
    x87::mat_mul(s, r, mat);
}

// GrWar_UpdateUnitPosition (0x41a360), thiscall on the unit: the height and
// orientation from the terrain where it stands (of the planet on screen,
// g_CurrentPlanetID - 1, not the unit's), its speed factor (+0x150, 3 + twice the
// slope) and the turret's matrix (+0x64). Turrets: only +0x284 is cleared.
void update_unit_position(Game& game, GroundUnit& u)
{
    auto& m = game.mem;
    float mat[9], s[9], out[3];
    std::memcpy(mat, u.raw.data() + 0x40, sizeof mat);
    std::memcpy(s, u.raw.data() + 0x1c, sizeof s);
    std::memcpy(out, u.raw.data() + 0x88, sizeof out);
    const bool turret = u.get<uint32_t>(0x188) & 0x4000000u;
    if (!turret) {
        view_to_grid(game, u.get<float>(0x1d4), u.get<float>(0x1d8), u.get<float>(0x1c0),
                     m.at<int32_t>(0x982960) - 1, mat, out);
        set_move_target(mat, u.get<float>(0x1c0), s, u.raw[0x284] != 0);
    }
    u.raw[0x284] = 0;
    if (turret)
        return;
    u.set<float>(0x150, f32(d(s[7]) * 2.0 + 3.0));
    const float axis[3] = {mat[2], mat[5], mat[8]};
    float rot[9], turned[9];
    x87::rotation_matrix(axis, f32(-(d(u.get<float>(0x1c4)) - u.get<float>(0x1c0))), rot);
    x87::mat_mul(mat, rot, turned);
    std::memcpy(u.raw.data() + 0x40, mat, sizeof mat);
    std::memcpy(u.raw.data() + 0x1c, s, sizeof s);
    std::memcpy(u.raw.data() + 0x64, turned, sizeof turned);
    std::memcpy(u.raw.data() + 0x88, out, sizeof out);
    u.set<float>(0x1d4, out[1]);
    u.set<float>(0x1d8, out[2]);
    u.set<float>(0x1dc, out[0]);
}

// --- shots and effects ----------------------------------------------------------------

using Object = std::vector<uint8_t>;

template <class T> T field(const Object& o, std::size_t off)
{
    T v;
    std::memcpy(&v, o.data() + off, sizeof v);
    return v;
}
template <class T> void set_field(Object& o, std::size_t off, T v) { std::memcpy(o.data() + off, &v, sizeof v); }

// The first free slot of a list, or a new one at the end (realloc_or_array_resize).
Object& new_object(Game& game, int p, std::vector<Object>& list, uint32_t ptr, uint32_t count, std::size_t size)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(p);
    const int n = m.at<int32_t>(b + count);
    int k = 0;
    while (k < n && !list.at(static_cast<std::size_t>(k)).empty())
        k++;
    if (k == n) {
        list.resize(static_cast<std::size_t>(n + 1));
        m.at<int32_t>(b + count) = n + 1;
        game.heap_pointer(b + ptr, true);
    }
    Object& o = list.at(static_cast<std::size_t>(k));
    o.assign(size, 0);
    return o;
}

PlanetGroundUnits& ground(Game& game, int p) { return game.ground_units.at(static_cast<std::size_t>(p - 1)); }

// The aim point of a shot: a group's height less zoff (not rounded) and position, or
// a building's height and centre.
double shot_target(Game& game, int p, int target, double zoff, float& x, float& y)
{
    if (target < 0) {
        const BuildingRecord& r = building_at(game, p, -target);
        building_point(game, r, x, y);
        return r.get<float>(0x14);
    }
    GroundUnit& t = unit_at(game, p, target);
    x = t.get<float>(0x1d4);
    y = t.get<float>(0x1d8);
    return d(t.get<float>(0x1dc)) - zoff;
}

// CreateRocketAttackEffect (0x427780): a missile (+0xd4) toward the target, at twice
// the unit direction (4 lower).
void create_rocket(Game& game, int p, float z, float x, float y, int life, int target, float accel, int damage,
                   int attacker, bool homing)
{
    float tx, ty;
    const double tz = shot_target(game, p, target, 15.0, tx, ty);
    float v[3] = {f32(tz - z), f32(d(tx) - x), f32(d(ty) - y)};
    x87::vector_normalize(v);
    v[0] = f32(d(v[0]) + v[0]);
    v[1] = f32(d(v[1]) + v[1]);
    v[2] = f32(d(v[2]) + v[2]);
    v[0] = f32(d(v[0]) - 4.0);
    Object& o = new_object(game, p, ground(game, p).shots_d4, 0xd4, 0xe0, 0x38);
    set_field(o, 0x14, z);
    set_field(o, 0x18, x);
    set_field(o, 0x1c, y);
    set_field(o, 0x8, v[0]);
    set_field(o, 0xc, v[1]);
    set_field(o, 0x10, v[2]);
    set_field<int32_t>(o, 0x20, life);
    set_field<int32_t>(o, 0x24, target);
    set_field(o, 0x28, accel);
    set_field<int32_t>(o, 0x2c, damage);
    set_field<int32_t>(o, 0x30, attacker);
    o[0x34] = homing ? 0 : 1;
}

// The effects at +0xd8 (0x44 bytes): velocity +8, position +0x14, aim point +0x20
// (each z, x, y), life +0x2c, damage +0x30, target +0x34, kind +0x38, attacker +0x40.
Object& new_effect(Game& game, int p, const float* pos, const float* vel, const float* aim, int life, int damage,
                   int target, int kind, int attacker)
{
    Object& o = new_object(game, p, ground(game, p).effects_d8, 0xd8, 0xe8, 0x44);
    for (int k = 0; k < 3; k++) {
        set_field(o, 0x8 + 4 * static_cast<std::size_t>(k), vel[k]);
        set_field(o, 0x14 + 4 * static_cast<std::size_t>(k), pos[k]);
        set_field(o, 0x20 + 4 * static_cast<std::size_t>(k), aim[k]);
    }
    set_field<int32_t>(o, 0x2c, life);
    set_field<int32_t>(o, 0x30, damage);
    set_field<int32_t>(o, 0x34, target);
    set_field<int32_t>(o, 0x38, kind);
    set_field<int32_t>(o, 0x40, attacker);
    return o;
}

// CreateLaserAttackEffect (0x427a20): kind 0, 20 per tick toward the target.
void create_laser(Game& game, int p, float z, float x, float y, int life, int target, int damage, int attacker)
{
    float tx, ty;
    const double tz = shot_target(game, p, target, 15.0, tx, ty);
    float v[3] = {f32(tz - z), f32(d(tx) - x), f32(d(ty) - y)};
    x87::vector_normalize(v);
    for (float& c : v)
        c = f32(d(c) * 20.0);
    const float pos[3] = {z, x, y};
    const float aim[3] = {f32(tz), tx, ty};
    new_effect(game, p, pos, v, aim, life, damage, target, 0, attacker);
}

// CreateTankAttackEffect (0x427e00): kinds 4 and 5 (6 is never made): 5 per tick
// times a factor, for kind 4 1.1 + GetRandom(10..20)/100.
void create_tank_shot(Game& game, int p, float z, float x, float y, int life, int target, int damage, int kind,
                      int attacker)
{
    float tx, ty;
    const float t0 = f32(shot_target(game, p, target, 0.0, tx, ty));
    const float t[3] = {t0, tx, ty};
    const float dz = f32(d(t[0]) - z), dx = f32(d(t[1]) - x), dy = f32(d(t[2]) - y);
    const float len = f32(std::sqrt(d(dz) * dz + d(dx) * dx + d(dy) * dy));
    float mf = 1.0f;
    if (kind == 4)
        mf = f32(game.rng.draw(2, 10, 20) / 100.0 + 1.1);
    else if (kind == 6)
        mf = f32(0.87 - game.rng.draw(2, 10, 20) / 100.0);
    const float v[3] = {f32(d(dz) / len * mf * 5.0), f32(d(dx) / len * mf * 5.0), f32(d(dy) / len * mf * 5.0)};
    const float pos[3] = {f32(d(z) - 10.0), x, y};
    const float aim[3] = {f32(d(t[0]) - 10.0), t[1], t[2]};
    new_effect(game, p, pos, v, aim, life, damage, target, kind, attacker);
}

// CreateCarrierAttackEffect (0x428200): kind 3 (the manipulator's takeover), 10 per
// tick; +0x30 is the owner's code (owner * 2 + 1, 0 for no effect) + members * 100.
void create_carrier(Game& game, int p, float z, float x, float y, int life, int target, int code, int attacker)
{
    float tx, ty;
    const float t0 = f32(shot_target(game, p, target, 0.0, tx, ty));
    const float t[3] = {t0, tx, ty};
    float v[3] = {f32(d(t[0]) - z), f32(d(t[1]) - x), f32(d(t[2]) - y)};
    x87::vector_normalize(v);
    for (float& c : v)
        c = f32(d(c) * 10.0);
    const float pos[3] = {f32(d(z) - 10.0), x, y};
    const float aim[3] = {f32(d(t[0]) - 10.0), t[1], t[2]};
    new_effect(game, p, pos, v, aim, life, code, target, 3, attacker);
}

// CreateSpecialWeaponEffect (0x428b50): the paralyser's shot (+0xdc, 0x38 bytes):
// position +0x14, aim +0x20, life +0x2c, target +0x30, +0x34 the owner + members * 100.
void create_paralyser(Game& game, int p, float z, float x, float y, int life, int target, int code)
{
    float tx, ty;
    const float t0 = f32(shot_target(game, p, target, 0.0, tx, ty));
    const float t[3] = {t0, tx, ty};
    float v[3] = {f32(d(t[0]) - z), f32(d(t[1]) - x), f32(d(t[2]) - y)};
    x87::vector_normalize(v);
    for (float& c : v)
        c = f32(d(c) * 10.0);
    Object& o = new_object(game, p, ground(game, p).shots_dc, 0xdc, 0xe4, 0x38);
    const float pos[3] = {f32(d(z) - 10.0), x, y};
    const float aim[3] = {f32(d(t[0]) - 10.0), t[1], t[2]};
    for (int k = 0; k < 3; k++) {
        set_field(o, 0x8 + 4 * static_cast<std::size_t>(k), v[k]);
        set_field(o, 0x14 + 4 * static_cast<std::size_t>(k), pos[k]);
        set_field(o, 0x20 + 4 * static_cast<std::size_t>(k), aim[k]);
    }
    set_field<int32_t>(o, 0x2c, life);
    set_field<int32_t>(o, 0x30, target);
    set_field<int32_t>(o, 0x34, code);
}

// The armour's side factor for a hit on a group (not a turret or a building's group):
// the angle between its heading and the shot's direction (dx, dy) picks the front,
// side or back (0, 1, 2), and the damage is divided by that armour's value.
int side_damage(Game& game, GroundUnit& t, float dx, float dy, int damage)
{
    float a[3] = {f32(std::cos(d(t.get<float>(0x1c0)))), f32(std::sin(d(t.get<float>(0x1c0)))), 0};
    float b[3] = {dx, dy, 0};
    x87::vector_normalize(a);
    x87::vector_normalize(b);
    const float angle = x87::vector_angle(a, b);
    const int side = d(angle) < 0.785375 ? 0 : d(angle) < 2.356125 ? 1 : 2;
    const int idx = t.get<int32_t>(0x134) * 3 + side;
    const float factor = f32(1.0 / d(game.mem.at<float>(0x6acedc + static_cast<uint32_t>(idx) * 4)));
    return ftol_x87(d(f32(damage)) * factor);
}

bool kills_unit_group(GroundUnit& t) { return !(t.get<uint32_t>(0x188) & 0x4020000u); }

// DamageTarget, and a destroyed group leaves (RemoveUnitGroup, ForgetGroupAsTarget).
void damage_and_remove(Game& game, int p, int target, int damage, int attacker)
{
    if (grwar_damage_target(game, p, target, damage, attacker)) {
        grwar_remove_unit_group(game, p, target);
        grwar_forget_group_as_target(game, p, target);
    }
}

// --- the unit's attack ------------------------------------------------------------------

// ProcessUnitAttack (0x416220)(target, battle, k), thiscall on the shooter: fires
// weapon k at the target when it is in the weapon's range (grid cells; +2 with flag
// 0x100000, plus half a building's width). Not when paralysed, nor from a turret whose
// building is off.
void process_unit_attack(Game& game, int p, GroundUnit& u, int target, int k)
{
    auto& m = game.mem;
    const uint32_t f = u.get<uint32_t>(0x188);
    if (f & 0x10000)
        return;
    const bool turret = f & 0x4000000u;
    if (turret) {
        const uint8_t on = building_at(game, u.get<int32_t>(0x280), u.get<int32_t>(0x238)).raw[0x19];
        if (!(on & 1) || (on & 0x20))
            return;
    }
    int gx, gy;
    target_cell(game, p, target, gx, gy);
    const float dist = cell_distance(gx - u.get<int32_t>(0x1a0), gy - u.get<int32_t>(0x1a4));
    const uint32_t table = turret ? 0x6acda8 : 0x6accc8; // g_GrWar_TurretWeapon_ / g_GrWar_TankWeapon_
    const uint32_t w = table + static_cast<uint32_t>(k) * 16;
    int range = m.at<int32_t>(w + 0xc) + static_cast<int>((f >> 20) & 1) * 2;
    if (target < 0)
        range += g::BuildingModel_CellsX(m, building_at(game, u.get<int32_t>(0x280), -target).type()) / 2;
    if (!(d(dist) <= d(f32(range))))
        return;
    u.raw[0x28c] = 1;
    const uint32_t weapons = u.get<uint32_t>(0x1d0);
    const auto roll = [&]() {
        return (u.get<uint32_t>(0x188) & 0x8000) ? 0 : game.rng.draw(2, m.at<int32_t>(w), m.at<int32_t>(w + 4));
    };
    const float z = u.get<float>(0x1dc), x = u.get<float>(0x1d4), y = u.get<float>(0x1d8);
    const int me = u.get<int32_t>(0x244);
    if ((weapons & 0x200) && k == 5) {
        const int dmg = roll();
        create_tank_shot(game, p, z, x, y, 300, target, live_members(u) * dmg, 4, me);
    }
    if ((weapons & 0x400) && k == 6) {
        const int dmg = roll();
        create_tank_shot(game, p, z, x, y, 300, target, live_members(u) * dmg, 5, me);
    }
    if ((weapons & 1) && k == 0) {
        const int dmg = roll();
        const int n = live_members(u);
        const int r = game.rng.draw(2, 0, 9);
        create_rocket(game, p, z, x, y, 0x50, target, 2.0f, n * dmg, me, r < 2);
    }
    if ((weapons & 0x2000) && k == 1) {
        const int dmg = roll();
        const int n = live_members(u);
        const int r = game.rng.draw(2, 0, 9);
        create_rocket(game, p, z, x, y, 0x50, target, 2.0f, n * dmg, me, r < 5);
    }
    if ((weapons & 0x1000) && k == 9) {
        if (target >= 0 && (unit_at(game, p, target).get<uint32_t>(0x188) & 0x1000000) && weapons == 0x1000) {
            u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & 0xfffff6ffu);
        } else {
            const int code = (u.get<uint32_t>(0x188) & 0x8000) ? 0 : u.get<int32_t>(0x194) * 2 + 1;
            create_carrier(game, p, z, x, y, 300, target, code + live_members(u) * 100, me);
        }
    }
    if ((weapons & 2) && k == 8) {
        const int dmg = roll();
        create_laser(game, p, f32(d(z) - 15.0), x, y, 300, target, live_members(u) * dmg, me);
    }
    if ((weapons & 4) && k == 3) {
        if (target >= 0 && (unit_at(game, p, target).get<uint32_t>(0x188) & 0x10000) && weapons == 4) {
            u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & 0xfffff6ffu);
        } else {
            const int code = (u.get<uint32_t>(0x188) & 0x8000) ? 0 : u.get<int32_t>(0x194);
            create_paralyser(game, p, z, x, y, 300, target, code + live_members(u) * 100);
        }
    }
    if ((weapons & 0x100) && k == 4)
        engine_not_ported("ProcessUnitAttack: the gun (weapon 4)");
    if ((weapons & 0x800) && k == 7)
        engine_not_ported("ProcessUnitAttack: weapon 7 (its combat effect object and the ray pick)");
}

// The fire loop (InitializeUnitGroup, UpdateUnitGroup): each loaded weapon fires and
// reloads with GetRandom(0..4) extra.
void fire_weapons(Game& game, int p, GroundUnit& u, bool read_target, int target)
{
    for (int k = 0; k < 14; k++) {
        const uint32_t a = 0xa8 + static_cast<uint32_t>(k) * 4;
        if (d(u.get<float>(a)) < d(u.get<float>(a + 0x148)))
            continue;
        process_unit_attack(game, p, u, read_target ? u.get<int32_t>(0x23c) : target, k);
        const int r = game.rng.draw(2, 0, 4);
        u.set<float>(a, f32(d(u.get<float>(a)) - u.get<float>(a + 0x148) + d(f32(r))));
    }
}

// GrWar_InitializeUnitGroup (0x413630)(target, battle), thiscall on the unit: the
// automatic aim at a target in range: the turret turns toward it (the snap is tested
// against the rate at +0xe4, the step uses +0xe0); aimed within 0.1 (or a building's
// group) it fires.
void initialize_unit_group(Game& game, int p, GroundUnit& u, int target)
{
    float tx, ty;
    target_point(game, p, target, tx, ty);
    const float dx = f32(d(tx) - u.get<float>(0x1d4)), dy = f32(d(ty) - u.get<float>(0x1d8));
    const float dist = f32(std::sqrt(d(dy) * dy + d(dx) * dx));
    const float ux = f32((d(tx) - u.get<float>(0x1d4)) / dist);
    const float uy = f32((d(ty) - u.get<float>(0x1d8)) / dist);
    float angle = f32(std::asin(d(uy)));
    if (d(ux) < 0.0)
        angle = f32(kPi - angle);
    u.set<float>(0x18, angle);
    float turret = u.get<float>(0x1c4);
    if (std::fabs(d(angle) - turret) < 0.1 || (u.get<uint32_t>(0x188) & 0x20000)) {
        fire_weapons(game, p, u, false, target);
        return;
    }
    if (angle == turret)
        return;
    if (std::fabs(d(turret) - angle) > kPi) {
        turret = (d(turret) - angle > 0.0) ? f32(d(turret) - k2Pi) : f32(d(turret) + k2Pi);
        u.set<float>(0x1c4, turret);
    }
    uint32_t f = u.get<uint32_t>(0x188) | 0x2000;
    const double mult = speed_mult(game);
    if (d(u.get<float>(0xe4)) / 5.0 * mult > std::fabs(d(turret) - angle)) {
        u.set<float>(0x1c4, angle);
        u.set<uint32_t>(0x188, (f & ~0x2000u) | 0x200);
        return;
    }
    const float diff = f32(d(turret) - angle);
    u.set<uint32_t>(0x188, f | 0x200);
    u.set<float>(0x1c4, f32(d(turret) - d(diff) / std::fabs(d(diff)) * u.get<float>(0xe0) / 5.0 *
                                            static_cast<double>(not_paused(game)) * mult));
}

// FindClosestEnemyUnit (0x40f650)(battle), thiscall on the unit: the nearest live
// enemy (by position, squared to a float, kept as an int) that is visible (+0x28c);
// only units that moved (+0x285, either side) count, unless the searcher is a turret.
int find_closest_enemy_unit(Game& game, int p, GroundUnit& u)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(p);
    int best = 10000000, found = kNone;
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
        if (!used_at(game, p, i))
            continue;
        GroundUnit& t = unit_at(game, p, i);
        const uint32_t f = t.get<uint32_t>(0x188);
        if ((f & 2) || (f & 0x40000000) || (t.raw[0x18c] & 4))
            continue;
        if (!u.raw[0x285] && !t.raw[0x285] && !(u.get<uint32_t>(0x188) & 0x4000000))
            continue;
        const float dx = f32(d(u.get<float>(0x1d4)) - t.get<float>(0x1d4));
        const float dy = f32(d(u.get<float>(0x1d8)) - t.get<float>(0x1d8));
        const float d2 = f32(d(dy) * dy + d(dx) * dx);
        if (!(d(f32(best)) > d(d2)))
            continue;
        if (u.get<int32_t>(0x194) == t.get<int32_t>(0x194) || !t.raw[0x28c])
            continue;
        best = ftol_x87(d2);
        found = i;
    }
    return found;
}

// The turn toward a heading: the shorter way round (each angle taken mod 6.283).
float turn_difference(float from, float to)
{
    const float a = f32(std::fmod(d(from), k2Pi));
    const float b = f32(std::fmod(d(to), k2Pi));
    const float diff = f32(d(b) - a);
    float alt = f32(k2Pi - std::fabs(d(diff)));
    if (d(diff) > 0.0)
        alt = -alt;
    return std::fabs(d(alt)) <= std::fabs(d(diff)) ? alt : diff;
}

// The heading toward (c, 10) from the position: the unit direction (+0x98, +0x9c)
// and, from it, 2*asin(|(1, 0) - dir| / 2) (6.283 minus it below the axis).
float heading_to_goal(GroundUnit& u)
{
    const float dx = f32(d(u.get<float>(0xc)) - u.get<float>(0x1d4));
    const float dy = f32(d(u.get<float>(0x10)) - u.get<float>(0x1d8));
    float len = f32(std::sqrt(d(dx) * dx + d(dy) * dy));
    if (len == 0.0f)
        len = 1.0f;
    const float ux = f32((d(u.get<float>(0xc)) - u.get<float>(0x1d4)) / len);
    const float uy = f32((d(u.get<float>(0x10)) - u.get<float>(0x1d8)) / len);
    u.set<float>(0x98, ux);
    u.set<float>(0x9c, uy);
    const float a = f32(1.0 - d(ux)), b = -uy;
    float l2 = f32(std::sqrt(d(b) * b + d(a) * a));
    if (d(l2) > 2.0)
        l2 = 2.0f;
    const double as = std::asin(d(l2) / 2.0);
    float heading = f32(as + as);
    u.set<float>(0x12c, heading);
    if (d(uy) < 0.0)
        u.set<float>(0x12c, f32(k2Pi - heading));
    return heading;
}

// CalculateDistance2D (0x409ff0)(a, b, &o1, &o2): the shell's arc for a target at
// distance a and height difference b; false when out of reach.
bool calculate_distance_2d(float a, float b, float& o1, float& o2)
{
    const float v = f32(d(625.0f) - d(b) * d(0.2499999850988388f) - d(a) * a * d(0.00039999998989515007f) -
                        d(b) * b * d(0.00029999998514540493f));
    if (d(v) < 0.0)
        return false;
    const float s = f32(std::sqrt(d(v)));
    const float w = f32((d(25.0f) - d(b) * d(0.009999999776482582f) - s) / d(0.00019999999494757503f));
    if (d(w) < 0.0)
        return false;
    const float r = f32(std::sqrt(d(w)));
    const float q = f32(d(a) / r);
    o1 = q;
    o2 = f32(std::sqrt(25.0 - d(q) * q));
    return true;
}

// --- the unit's own update --------------------------------------------------------------

struct PathStep {
    int x, y;
    bool arrived;
};

// GrWar_FindPath (0x658220)(x, y, goal x, goal y, range, unit, planet): the next cell
// toward the goal (g_TargetGridCoord_X/Y) and whether the unit is there
// (g_GrWarPath_Arrived).
PathStep find_path(Game&, int, int, int, int, int, int, int)
{
    engine_not_ported("GrWar_FindPath");
}

// One coasting step: the speed falls by 1.5 times the braking; the unit moves on
// along its direction, its goal following it.
void coast_step(Game& game, GroundUnit& u)
{
    const float sp = f32(d(u.get<float>(0x10c)) - d(u.get<float>(0x114)) * 1.5);
    u.set<float>(0x10c, sp);
    if (d(sp) < 0.0)
        u.set<float>(0x10c, 0.0f);
    const float x = f32(d(u.get<float>(0x98)) * u.get<float>(0x10c) + u.get<float>(0x1d4));
    u.set<float>(0x1d4, x);
    u.set<float>(0xc, x);
    const float y = f32(d(u.get<float>(0x9c)) * u.get<float>(0x10c) + u.get<float>(0x1d8));
    u.set<float>(0x1d8, y);
    u.set<float>(0x10, y);
    update_unit_position(game, u);
    u.raw[0x285] = 1;
    u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x40);
}

void coast(Game& game, GroundUnit& u)
{
    for (int i = 0; i < not_paused(game) * speed_mult(game); i++)
        if (u.get<float>(0x10c) != 0.0f)
            coast_step(game, u);
}

bool at_goal(GroundUnit& u)
{
    return u.get<float>(0xc) == u.get<float>(0x1d4) && u.get<float>(0x10) == u.get<float>(0x1d8);
}

// The path's next cell, every 15 ticks or at the goal: to the order's cell (flag 0x400,
// range 1) or toward the target (0x800, its attack distance as the range).
void path_recheck(Game& game, GroundUnit& u, bool to_target)
{
    u.set<int32_t>(0x118, 15);
    set_unit_cell(game, u);
    const int gx = u.get<int32_t>(0x1a0), gy = u.get<int32_t>(0x1a4);
    int range = 1;
    if (to_target) {
        range = ftol_x87(u.get<float>(u.get<int32_t>(0x23c) >= 0 ? 0x148 : 0x14c));
        const int ex = u.get<int32_t>(0x1b0), ey = u.get<int32_t>(0x1b4);
        if (ex < 0 || ex > 199 || ey < 0 || ey > 199) {
            u.set<int32_t>(0x1b4, gy);
            u.set<int32_t>(0x1b0, gx);
        }
    }
    const PathStep s = find_path(game, gx, gy, u.get<int32_t>(0x1b0), u.get<int32_t>(0x1b4), range,
                                 u.get<int32_t>(0x244), u.get<int32_t>(0x280));
    u.set<int32_t>(0x1a8, s.x);
    u.set<int32_t>(0x1ac, s.y);
    if (s.arrived) {
        u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & (to_target ? ~0x800u : ~0x400u));
        return;
    }
    if (gx == s.x && gy == s.y) {
        u.set<float>(0xc, u.get<float>(0x1d4));
        u.set<float>(0x10, u.get<float>(0x1d8));
        return;
    }
    float x, y;
    cell_point(game, s.x, s.y, x, y);
    u.set<float>(0xc, x);
    u.set<float>(0x10, y);
    heading_to_goal(u);
    if (!to_target) {
        u.set<float>(0x98, f32(std::cos(d(u.get<float>(0x12c)))));
        u.set<float>(0x9c, f32(std::sin(d(u.get<float>(0x12c)))));
    }
    if (u.get<float>(0x12c) != u.get<float>(0x1c0))
        u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x1000);
}

// The drive toward the goal (c, 10): accelerating when facing it within 1.496
// (braking after a push this tick), else braking; at the goal, coasting. True when it
// arrived (the unit's update ends there). Toward a target (0x800) the acceleration is
// added twice and an accelerating speed is not clamped at 0.
bool drive(Game& game, GroundUnit& u, bool to_target, bool pushed)
{
    const int n = not_paused(game) * speed_mult(game);
    if (at_goal(u)) {
        coast(game, u);
    } else {
        const float chosen = turn_difference(u.get<float>(0x1c0), u.get<float>(0x12c));
        const bool facing = std::fabs(d(chosen)) < 1.495952380952381;
        for (int i = 0; i < n; i++) {
            if (u.raw[0x104] || !facing) {
                const float sp = f32(d(u.get<float>(0x10c)) - u.get<float>(0x114));
                u.set<float>(0x10c, sp);
                if (d(sp) < 0.0)
                    u.set<float>(0x10c, 0.0f);
                continue;
            }
            float sp = pushed ? f32(d(u.get<float>(0x10c)) - u.get<float>(0x110))
                              : f32(d(u.get<float>(0x110)) + u.get<float>(0x10c));
            if (to_target)
                sp = f32(d(u.get<float>(0x110)) + sp);
            u.set<float>(0x10c, sp);
            if (d(u.get<float>(0x10c)) > d(u.get<float>(0x108)))
                u.set<float>(0x10c, u.get<float>(0x108));
            if (!to_target && d(u.get<float>(0x10c)) < 0.0)
                u.set<float>(0x10c, 0.0f);
        }
        if ((!u.raw[0x104] && facing) || u.get<float>(0x10c) != 0.0f) {
            heading_to_goal(u);
            const float c = f32(std::cos(d(u.get<float>(0x1c0))));
            const float s = f32(std::sin(d(u.get<float>(0x1c0))));
            u.set<float>(0x98, c);
            u.set<float>(0x9c, s);
            const float t = f32(static_cast<double>(not_paused(game)) * u.get<float>(0x10c));
            const float mf = f32(speed_mult(game));
            u.set<float>(0x1d4, f32(d(t) * mf * c + u.get<float>(0x1d4)));
            if (to_target)
                u.set<float>(0x1d8, f32(d(t) * mf * s + u.get<float>(0x1d8)));
            else
                u.set<float>(0x1d8, f32(d(t) * s * mf + u.get<float>(0x1d8)));
            update_unit_position(game, u);
            u.raw[0x285] = 1;
            u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x40);
        } else {
            u.raw[0x104] = 1;
        }
    }
    const float dy = f32(d(u.get<float>(0x10)) - u.get<float>(0x1d8));
    const float dx = f32(d(u.get<float>(0xc)) - u.get<float>(0x1d4));
    const float dist = f32(std::sqrt(d(dy) * dy + d(dx) * dx));
    if (!(d(f32(speed_mult(game))) * u.get<float>(0x10c) > d(dist)))
        return false;
    u.set<float>(0xc, u.get<float>(0x1d4));
    u.set<float>(0x10, u.get<float>(0x1d8));
    update_unit_position(game, u);
    set_unit_cell(game, u);
    u.raw[0x285] = 1;
    u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x40);
    return true;
}

// Halt: the order and the target are dropped (not for flag 0x20000000).
void halt_unit(GroundUnit& u)
{
    const uint32_t f = u.get<uint32_t>(0x188);
    if (f & 0x20000000)
        return;
    u.set<int32_t>(0x1b8, 0);
    u.set<uint32_t>(0x188, f & 0xfffff27fu);
    u.set<int32_t>(0x1bc, -1);
    u.set<int32_t>(0x23c, kNone);
    u.set<int32_t>(0x1b0, u.get<int32_t>(0x1a0));
    u.set<int32_t>(0x1b4, u.get<int32_t>(0x1a4));
}

// GrWar_UpdateUnitGroup (0x41d3e0)(battle), thiscall on the unit.
void update_unit_group(Game& game, int p, int self)
{
    auto& m = game.mem;
    GroundUnit& u = unit_at(game, p, self);
    const int mult = speed_mult(game);
    const int np = not_paused(game);
    u.raw[0x285] = 0;
    u.raw[0x125] = 0;
    if (u.get<int32_t>(0x118) != 0) {
        const int t = u.get<int32_t>(0x118) - mult;
        u.set<int32_t>(0x118, t < 0 ? 0 : t);
    }
    if (u.get<uint32_t>(0x188) & 0x10000) { // paralysed
        const int t = u.get<int32_t>(0x1e8) - mult;
        u.set<int32_t>(0x1e8, t);
        if (t < 1)
            u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & 0xfffeffffu);
    }
    if (u.get<uint32_t>(0x188) & 0x10000)
        return;
    for (int k = 0; k < 14; k++) { // reloading
        const uint32_t a = 0xa8 + static_cast<uint32_t>(k) * 4;
        if (d(u.get<float>(a)) < d(u.get<float>(a + 0x148)))
            u.set<float>(a, f32(d(f32(np * mult)) + u.get<float>(a)));
    }
    // mines, laid when the unit has moved to another cell
    const bool moved_cell =
        u.get<int32_t>(0x254) != u.get<int32_t>(0x1a0) || u.get<int32_t>(0x258) != u.get<int32_t>(0x1a4);
    if (u.get<uint32_t>(0x1d0) != 0 && u.raw[0x250] && !moved_cell)
        u.raw[0x250] = 0;
    if (u.get<uint32_t>(0x1d0) != 0 && u.raw[0x250] && moved_cell) {
        u.raw[0x250] = 0;
        if (u.get<int32_t>(0x120) > 0)
            engine_not_ported("GrWar_UpdateUnitGroup: laying mines (GrWar_PlaceMine)");
        u.set<int32_t>(0x254, u.get<int32_t>(0x1a0));
        u.set<int32_t>(0x258, u.get<int32_t>(0x1a4));
    }
    for (int k = 0; k < 14; k++) {
        const uint32_t a = 0xa8 + static_cast<uint32_t>(k) * 4;
        if (d(u.get<float>(a)) > d(u.get<float>(a + 0x148)))
            u.set<float>(a, u.get<float>(a + 0x148));
    }
    // regeneration up to half the hit points
    if (u.get<int32_t>(0x1cc) != 0 && !(u.get<uint32_t>(0x188) & 0x1000000)) {
        const int half = u.get<int32_t>(0x158) / 2;
        for (int i = 0; i < u.get<int32_t>(0x190); i++) {
            int32_t& hp = u.list154.at(static_cast<std::size_t>(i));
            if (hp < half) {
                hp += np * u.get<int32_t>(0x1cc) * mult;
                if (hp > half)
                    hp = half;
            }
        }
    }
    for (int i = 0; i < np * mult; i++)
        if (!(u.get<uint32_t>(0x188) & 0xc00) && u.get<float>(0x10c) != 0.0f)
            coast_step(game, u);
    uint32_t f = u.get<uint32_t>(0x188);
    if (f == 0x4000001 || f == 1)
        return;
    if (!(f & 0x1000))
        u.raw[0x104] = 0;
    if (f & 0x1000000) { // taken over: the time runs out
        const int t = u.get<int32_t>(0x1ec) - mult;
        u.set<int32_t>(0x1ec, t);
        if (t <= 0) {
            u.set<uint32_t>(0x188, f & 0xfeffffffu);
            halt_unit(u);
            u.raw[0x285] = 1;
            u.set<int32_t>(0x194, u.get<int32_t>(0x198));
        }
    }
    // the waypoints
    if (!(u.get<uint32_t>(0x188) & 0x400)) {
        if (u.get<int32_t>(0x22c) != u.get<int32_t>(0x230))
            engine_not_ported("GrWar_UpdateUnitGroup: a waypoint list");
        u.set<int32_t>(0x230, 0);
        u.set<int32_t>(0x22c, 0);
        u.set<int32_t>(0x234, 0);
    }
    if ((u.get<uint32_t>(0x188) & 4) && !(u.get<uint32_t>(0x188) & 0x1000000))
        engine_not_ported("GrWar_UpdateUnitGroup: StoryCheckSpyCaught");
    // the target: aim, fire, or close in
    if (u.get<uint32_t>(0x188) & 0x100) {
        const int target = u.get<int32_t>(0x23c);
        if (target >= 0) {
            GroundUnit& t = unit_at(game, p, target);
            if (t.get<int32_t>(0x194) != t.get<int32_t>(0x198))
                set_tank_target(game, p, self, kNone);
        }
    }
    if (u.get<uint32_t>(0x188) & 0x100) {
        const int target = u.get<int32_t>(0x23c);
        int gx, gy;
        target_cell(game, p, target, gx, gy);
        const float dist = cell_distance(gx - u.get<int32_t>(0x1a0), gy - u.get<int32_t>(0x1a4));
        float tx, ty;
        target_point(game, p, target, tx, ty);
        const float dx = f32(d(tx) - u.get<float>(0x1d4)), dy = f32(d(ty) - u.get<float>(0x1d8));
        const float len = f32(std::sqrt(d(dy) * dy + d(dx) * dx));
        const float ux = f32((d(tx) - u.get<float>(0x1d4)) / len);
        const float uy = f32((d(ty) - u.get<float>(0x1d8)) / len);
        float angle = f32(std::asin(d(uy)));
        if (d(ux) < 0.0)
            angle = f32(kPi - angle);
        u.set<float>(0x18, angle);
        const float tz = target < 0 ? building_at(game, p, -target).get<float>(0x14)
                                    : unit_at(game, p, target).get<float>(0x1dc);
        const float rise = f32(std::fabs(d(tz) - u.get<float>(0x1dc)));
        float o1, o2;
        if (calculate_distance_2d(len, rise, o1, o2)) {
            if (o1 == 0.0f)
                u.set<float>(0x1c8, 0.0f);
            else
                u.set<float>(0x1c8, f32(std::tan(d(o2) / o1) / 0.785375 * 101.0));
        }
        if (u.get<uint32_t>(0x188) & 0x20000)
            u.set<float>(0x1c4, u.get<float>(0x18));
        const float aim = u.get<float>(0x18);
        if (aim != u.get<float>(0x1c4)) {
            const float tur = u.get<float>(0x1c4);
            if (std::fabs(d(tur) - aim) > kPi)
                u.set<float>(0x1c4, d(tur) - aim > 0.0 ? f32(d(tur) - k2Pi) : f32(d(tur) + k2Pi));
            u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x2000);
        }
        if (u.get<uint32_t>(0x188) & 0x2000) {
            const float tur = u.get<float>(0x1c4);
            if (tur != aim) {
                if (d(u.get<float>(0xe4)) / 5.0 * mult > std::fabs(d(tur) - aim)) {
                    u.set<float>(0x1c4, aim);
                    u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & ~0x2000u);
                } else {
                    const float diff = f32(d(tur) - aim);
                    u.set<float>(0x1c4, f32(d(tur) - d(diff) / std::fabs(d(diff)) * u.get<float>(0xe0) / 5.0 *
                                                            static_cast<double>(np) * mult));
                }
            }
            u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x4000);
        }
        if (d(u.get<float>(0x18)) - u.get<float>(0x1c4) < 0.1) {
            const float range = f32(ftol_x87(u.get<float>(u.get<int32_t>(0x23c) >= 0 ? 0x148 : 0x14c)));
            if (d(dist) <= d(range)) {
                fire_weapons(game, p, u, true, 0);
            } else if (!(u.get<uint32_t>(0x188) & 0x2c020000)) {
                u.set<int32_t>(0x230, 0);
                u.set<int32_t>(0x22c, 0);
                u.set<int32_t>(0x234, 0);
                if (gx != u.get<int32_t>(0x1b0) || gy != u.get<int32_t>(0x1b4)) {
                    u.set<int32_t>(0x1bc, -1);
                    u.set<int32_t>(0x1b8, 0);
                }
                u.set<int32_t>(0x1b0, gx);
                u.set<int32_t>(0x1b4, gy);
                u.set<uint32_t>(0x188, (u.get<uint32_t>(0x188) & ~0x400u) | 0x800);
            }
        }
    }
    // the body turning toward its heading (+0x12c)
    if (u.get<uint32_t>(0x188) & 0x1000) {
        const float chosen = turn_difference(u.get<float>(0x1c0), u.get<float>(0x12c));
        const float a = f32(std::fmod(d(u.get<float>(0x1c0)), k2Pi));
        u.set<float>(0x1c0, a);
        if (d(a) < 0.0)
            u.set<float>(0x1c0, f32(k2Pi - a)); // (not + 6.283)
        u.set<float>(0x12c, f32(d(chosen) + u.get<float>(0x1c0)));
        const double rate = d(u.get<float>(0xe0)) / 5.0;
        if (std::fabs(d(chosen)) < 0.01) {
            u.raw[0x104] = 0;
            u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & ~0x1000u);
            u.set<float>(0x1c0, u.get<float>(0x12c));
        } else if (rate * mult <= std::fabs(d(u.get<float>(0x1c0)) - u.get<float>(0x12c))) {
            const float diff = f32(d(u.get<float>(0x1c0)) - u.get<float>(0x12c));
            const float body = f32(d(u.get<float>(0x1c0)) - d(diff) / std::fabs(d(diff)) * u.get<float>(0xe0) / 5.0 *
                                                                  static_cast<double>(np) * mult);
            u.set<float>(0x1c0, body);
            if (!(u.get<uint32_t>(0x188) & 0x2000)) {
                const float t = f32(d(body) - u.get<float>(0x12c));
                if (t != 0.0f)
                    u.set<float>(0x1c4, f32(d(u.get<float>(0x1c4)) - d(t) / std::fabs(d(t)) * u.get<float>(0xe0) /
                                                                         5.0 * static_cast<double>(np) * mult));
                if (d(u.get<float>(0x1c4)) >= k2Pi)
                    u.set<float>(0x1c4, f32(d(u.get<float>(0x1c4)) - k2Pi));
                if (d(u.get<float>(0x1c4)) < 0.0)
                    u.set<float>(0x1c4, f32(d(u.get<float>(0x1c4)) + k2Pi));
            }
            update_unit_position(game, u);
        } else {
            if (!(u.get<uint32_t>(0x188) & 0x2000)) {
                const float v = f32(d(u.get<float>(0x12c)) - u.get<float>(0x1c0) + u.get<float>(0x1c4));
                u.set<float>(0x1c4, v);
                if (d(v) >= k2Pi)
                    u.set<float>(0x1c4, f32(d(v) - k2Pi));
                if (d(u.get<float>(0x1c4)) < 0.0)
                    u.set<float>(0x1c4, f32(d(u.get<float>(0x1c4)) + k2Pi));
            }
            u.set<float>(0x1c0, u.get<float>(0x12c));
            update_unit_position(game, u);
            u.raw[0x104] = 0;
            u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & ~0x1000u);
        }
        u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x200);
    }
    // a push (flag 0x80): straight to (c, 10) at the slope's speed
    bool pushed = false;
    f = u.get<uint32_t>(0x188);
    if ((f & 0x80) && !(f & 0x1000)) {
        const float dy = f32(d(u.get<float>(0x10)) - u.get<float>(0x1d8));
        const float dx = f32(d(u.get<float>(0xc)) - u.get<float>(0x1d4));
        const float mf = f32(mult);
        if (d(mf) * u.get<float>(0x150) > std::sqrt(d(dx) * dx + d(dy) * dy)) {
            u.set<float>(0x1d8, u.get<float>(0x10));
            u.set<float>(0x1d4, u.get<float>(0xc));
            update_unit_position(game, u);
            u.raw[0x285] = 1;
            u.set<uint32_t>(0x188, (u.get<uint32_t>(0x188) & ~0x80u) | 0x40);
            return;
        }
        const float s = f32(d(f32(np)) * u.get<float>(0x150));
        u.set<float>(0x1d4, f32(d(s) * u.get<float>(0x98) * mf + u.get<float>(0x1d4)));
        u.set<float>(0x1d8, f32(d(s) * u.get<float>(0x9c) * mf + u.get<float>(0x1d8)));
        update_unit_position(game, u);
        set_unit_cell(game, u);
        u.raw[0x285] = 1;
        pushed = true;
        u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x40);
    }
    // the move to the order's cell
    if (u.get<uint32_t>(0x188) & 0x400) {
        if (at_goal(u) || u.get<int32_t>(0x118) == 0)
            path_recheck(game, u, false);
        if ((u.get<uint32_t>(0x188) & 0x400) && drive(game, u, false, pushed))
            return;
    }
    // the move toward the target
    f = u.get<uint32_t>(0x188);
    if ((f & 0x800) && !(f & 0x1000)) {
        if (at_goal(u) || u.get<int32_t>(0x118) == 0)
            path_recheck(game, u, true);
        if ((u.get<uint32_t>(0x188) & 0x800) && drive(game, u, true, pushed))
            return;
    }
    // a building's mine group: it goes off near an enemy group
    if ((u.get<uint32_t>(0x188) & 0x20000) && (u.get<uint32_t>(0x1d0) & 0xc000)) {
        const uint32_t b = grwar_battle(p);
        for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
            if (!used_at(game, p, i))
                continue;
            GroundUnit& t = unit_at(game, p, i);
            const uint32_t tf = t.get<uint32_t>(0x188);
            if ((tf & 2) || (tf & 0x40000000) || (t.raw[0x18c] & 4) || (tf & 0x20000) ||
                t.get<int32_t>(0x194) == u.get<int32_t>(0x194))
                continue;
            const float dx = f32(d(t.get<float>(0x1d4)) - u.get<float>(0x1d4));
            const float dy = f32(d(t.get<float>(0x1d8)) - u.get<float>(0x1d8));
            if (d(dy) * dy + d(dx) * dx < 3500.0) {
                const int me = u.get<int32_t>(0x244);
                grwar_remove_unit_group(game, p, me);
                grwar_forget_group_as_target(game, p, me);
                return;
            }
        }
    }
}

// --- the battle's tick ----------------------------------------------------------------

// pos += vel for a shot or effect (z, x, y at +0x14, velocity at +8).
void move_object(Object& o)
{
    for (std::size_t k = 0; k < 3; k++)
        set_field(o, 0x14 + 4 * k, f32(d(field<float>(o, 8 + 4 * k)) + field<float>(o, 0x14 + 4 * k)));
}

// The distance from an effect to its aim point (+0x20): the differences as floats,
// summed z, x, y.
float aim_distance(const Object& o)
{
    const float dz = f32(d(field<float>(o, 0x20)) - field<float>(o, 0x14));
    const float dx = f32(d(field<float>(o, 0x24)) - field<float>(o, 0x18));
    const float dy = f32(d(field<float>(o, 0x28)) - field<float>(o, 0x1c));
    return f32(std::sqrt(d(dz) * dz + d(dx) * dx + d(dy) * dy));
}

// The live member count used by the takeover and paralysis odds.
int members_of(Game& game, int p, int target) { return live_members(unit_at(game, p, target)); }

// The missiles (+0xd4): homing toward the target (jammed near a group with 0x40000),
// at most 20 per tick; a hit within 60.
void update_missiles(Game& game, int p)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(p);
    auto& list = ground(game, p).shots_d4;
    for (int i = 0; i < m.at<int32_t>(b + 0xe0); i++) {
        Object& o = list.at(static_cast<std::size_t>(i));
        if (o.empty())
            continue;
        const int life = field<int32_t>(o, 0x20) - 1;
        set_field<int32_t>(o, 0x20, life);
        if (life == 0) {
            o.clear();
            continue;
        }
        move_object(o);
        const int target = field<int32_t>(o, 0x24);
        if (target == kNone)
            continue;
        float tx, ty;
        float tz;
        if (target < 0) {
            const BuildingRecord& r = building_at(game, p, -target);
            tz = r.get<float>(0x14);
            building_point(game, r, tx, ty);
        } else {
            GroundUnit& t = unit_at(game, p, target);
            tz = t.get<float>(0x1dc);
            tx = t.get<float>(0x1d4);
            ty = t.get<float>(0x1d8);
        }
        const float dz = f32(d(tz) - field<float>(o, 0x14));
        const float dx = f32(d(tx) - field<float>(o, 0x18));
        const float dy = f32(d(ty) - field<float>(o, 0x1c));
        float n[3] = {dz, dx, dy};
        x87::vector_normalize(n);
        const float accel = field<float>(o, 0x28);
        for (float& c : n)
            c = f32(d(c) * accel);
        const float dist = f32(std::sqrt(d(dz) * dz + d(dx) * dx + d(dy) * dy));
        float jam = 0.0f;
        if (target >= 0 && (unit_at(game, p, target).get<uint32_t>(0x188) & 0x40000) && d(dist) < 500.0) {
            const int r = game.rng.draw(2, 0, 0x45);
            const float x = f32(-((500.0 - dist) / 500.0) * (r / 100.0 + 0.3));
            jam = f32(d(f32(o[0x34])) * x * 5.0);
        }
        set_field(o, 8, f32(d(jam) + field<float>(o, 8) + n[0]));
        set_field(o, 0xc, f32(d(n[1]) + field<float>(o, 0xc)));
        set_field(o, 0x10, f32(d(n[2]) + field<float>(o, 0x10)));
        const float vz = field<float>(o, 8), vx = field<float>(o, 0xc), vy = field<float>(o, 0x10);
        const float speed = f32(std::sqrt(d(vy) * vy + d(vx) * vx + d(vz) * vz));
        if (d(speed) > 20.0) {
            set_field(o, 8, f32(d(vz) / speed * 20.0));
            set_field(o, 0xc, f32(d(vx) / speed * 20.0));
            set_field(o, 0x10, f32(d(vy) / speed * 20.0));
        }
        if (!(d(dist) < 60.0))
            continue;
        if (target >= 0 && kills_unit_group(unit_at(game, p, target)))
            set_field<int32_t>(o, 0x2c, side_damage(game, unit_at(game, p, target), field<float>(o, 0xc),
                                                    field<float>(o, 0x10), field<int32_t>(o, 0x2c)));
        const int damage = field<int32_t>(o, 0x2c), attacker = field<int32_t>(o, 0x30);
        o.clear();
        damage_and_remove(game, p, target, damage, attacker);
    }
}

// The effects (+0xd8), four steps a tick: shots (kinds 0, 4, 5, 6) hit within 40; the
// manipulator's beam (3) may take the group over: the odds are 40 times the
// shooter's members over the target's.
void update_effects(Game& game, int p)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(p);
    auto& list = ground(game, p).effects_d8;
    for (int i = 0; i < m.at<int32_t>(b + 0xe8); i++) {
        Object& o = list.at(static_cast<std::size_t>(i));
        if (o.empty())
            continue;
        const int life = field<int32_t>(o, 0x2c) - 1;
        set_field<int32_t>(o, 0x2c, life);
        if (life == 0) {
            o.clear();
            continue;
        }
        const int kind = field<int32_t>(o, 0x38);
        if (kind == 1 || kind == 2)
            engine_not_ported("GrWar_UpdateProjectiles: an air strike's bomb (effect kinds 1 and 2)");
        if (kind != 0 && kind != 3 && kind != 4 && kind != 5 && kind != 6)
            continue;
        move_object(o);
        const int target = field<int32_t>(o, 0x34);
        if (target == kNone || !(d(aim_distance(o)) < 40.0))
            continue;
        const int code = field<int32_t>(o, 0x30), attacker = field<int32_t>(o, 0x40);
        if (kind != 3) {
            int damage = code;
            if (target >= 0 && kills_unit_group(unit_at(game, p, target)))
                damage = side_damage(game, unit_at(game, p, target), field<float>(o, 0xc), field<float>(o, 0x10),
                                     code);
            o.clear();
            damage_and_remove(game, p, target, damage, attacker);
            continue;
        }
        o.clear();
        if (!(code & 1) || target < 0 || (unit_at(game, p, target).get<uint32_t>(0x188) & 0x4000000))
            continue;
        const int n = members_of(game, p, target);
        const int chance = ftol_x87(d(code / 100) * 40.0 / static_cast<double>(n));
        if (grwar_damage_target(game, p, target, 2000, attacker)) {
            grwar_remove_unit_group(game, p, target);
        } else {
            if (game.rng.draw(2, 0, 100) > chance)
                continue;
            GroundUnit& t = unit_at(game, p, target);
            t.set<uint32_t>(0x188, t.get<uint32_t>(0x188) | 0x1000000);
            t.set<int32_t>(0x194, (code % 100 - 1) / 2);
            t.set<int32_t>(0x1ec, 200);
            t.set<uint32_t>(0x188, t.get<uint32_t>(0x188) & 0xfffff6ffu);
            halt_unit(t);
        }
        grwar_forget_group_as_target(game, p, target);
    }
}

// The paralyser's shots (+0xdc): within 40 the group (not a turret) is hit for 2000
// and may be paralysed for 200 ticks: the odds are 40 times the code over 100 over the
// target's members.
void update_paralyser_shots(Game& game, int p)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(p);
    auto& list = ground(game, p).shots_dc;
    for (int i = 0; i < m.at<int32_t>(b + 0xe4); i++) {
        Object& o = list.at(static_cast<std::size_t>(i));
        if (o.empty())
            continue;
        const int life = field<int32_t>(o, 0x2c) - 1;
        set_field<int32_t>(o, 0x2c, life);
        if (life == 0) {
            o.clear();
            continue;
        }
        move_object(o);
        const int target = field<int32_t>(o, 0x30);
        if (target == kNone || !(d(aim_distance(o)) < 40.0))
            continue;
        const int code = field<int32_t>(o, 0x34);
        o.clear();
        if (code == 0 || target < 0 || (unit_at(game, p, target).get<uint32_t>(0x188) & 0x4000000))
            continue;
        const int n = members_of(game, p, target);
        const int chance = ftol_x87(d(code) * 40.0 / 100.0 / static_cast<double>(n));
        if (grwar_damage_target(game, p, target, 2000, kNone)) {
            grwar_remove_unit_group(game, p, target);
            grwar_forget_group_as_target(game, p, target);
        } else if (game.rng.draw(2, 0, 100) <= chance) {
            GroundUnit& t = unit_at(game, p, target);
            t.set<uint32_t>(0x188, t.get<uint32_t>(0x188) | 0x10000);
            t.set<int32_t>(0x1e8, 200);
        }
    }
}

// GrWar_UpdateProjectiles (0x4212a0), thiscall on the battle of the planet on screen.
void grwar_update_projectiles(Game& game, int p)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(p);
    const int mult = speed_mult(game);
    for (uint32_t k = 0; k < 18; k++) { // the air strike charges
        const uint32_t a = b + 0x7fc + k * 8;
        m.at<int32_t>(a) = std::min(m.at<int32_t>(a) + mult, 200);
        m.at<int32_t>(a + 4) = std::min(m.at<int32_t>(a + 4) + mult, 300);
    }
    const uint32_t rec = g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize;
    if (m.at<uint8_t>(rec + 0x64)) { // g_Planet_GroundWarOn
        for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
            if (!used_at(game, p, i))
                continue;
            GroundUnit& u = unit_at(game, p, i);
            if (m.at<uint8_t>(b + 0x89e + static_cast<uint32_t>(u.get<int32_t>(0x198))))
                engine_not_ported("GrWar_UpdateProjectiles: a retreat (GrWar_RetreatUnit)");
            const uint32_t f = u.get<uint32_t>(0x188);
            if (!(f & 0xa0000000u))
                continue;
            halt_unit(u);
            u.set<uint32_t>(0x278, (u.get<uint32_t>(0x278) & ~3u) | 4);
            u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & 0x5fffffffu);
        }
    }
    for (uint32_t k = 0; k < 18; k++) // g_GrWar_EmpireAway
        m.at<uint8_t>(b + 0x88d + k) = m.at<int32_t>(b + 0x18c) != m.at<int32_t>(0x77f55c + k * 4) ? 1 : 0;
    const int winner = grwar_get_winner(game, p);
    if (winner == -1)
        m.at<uint8_t>(b + 0x190) = 0;
    if (m.at<uint8_t>(b + 0x32c))
        engine_not_ported("GrWar_UpdateProjectiles: the air strike's fighters");
    for (int s = 0; s < mult; s++)
        update_missiles(game, p);
    for (int s = 0; s < mult * 4; s++)
        update_effects(game, p);
    for (int s = 0; s < mult; s++)
        update_paralyser_shots(game, p);
    if (winner == -1) { // the automatic targeting
        for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
            if (!used_at(game, p, i))
                continue;
            GroundUnit& u = unit_at(game, p, i);
            const uint32_t f = u.get<uint32_t>(0x188);
            if ((f & 2) || (f & 0x40000000) || (u.raw[0x18c] & 4))
                continue;
            const bool idle = !(f & 0x100) || u.get<int32_t>(0x23c) == kNone;
            if (!idle || ((f & 0x400) && u.get<int32_t>(0x1b8) == 0))
                continue;
            const int last = u.get<int32_t>(0x27c);
            if (last != kNone) {
                GroundUnit& t = unit_at(game, p, last);
                const float dist = cell_distance(u.get<int32_t>(0x1a0) - t.get<int32_t>(0x1a0),
                                                 u.get<int32_t>(0x1a4) - t.get<int32_t>(0x1a4));
                if (d(dist) < d(u.get<float>(0x148)) && t.get<int32_t>(0x194) != u.get<int32_t>(0x194))
                    initialize_unit_group(game, p, u, last);
                else
                    u.set<int32_t>(0x27c, kNone);
            }
            if (u.get<int32_t>(0x27c) != kNone)
                continue;
            const int t = find_closest_enemy_unit(game, p, u);
            if (t == kNone)
                continue;
            GroundUnit& e = unit_at(game, p, t);
            const float dist = cell_distance(u.get<int32_t>(0x1a0) - e.get<int32_t>(0x1a0),
                                             u.get<int32_t>(0x1a4) - e.get<int32_t>(0x1a4));
            if (d(dist) < d(u.get<float>(0x148))) {
                initialize_unit_group(game, p, u, t);
                u.set<int32_t>(0x27c, t);
            }
        }
    }
    for (int i = 0; i < m.at<int32_t>(b + 0x180); i++)
        if (used_at(game, p, i) && !(unit_at(game, p, i).get<uint32_t>(0x188) & 2))
            update_unit_group(game, p, i);
    // (the colony screen's particles, +0 .. +8: not made)
    grwar_get_winner(game, p);
    if (m.at<uint8_t>(0x99c582)) // g_IsNetworkGame
        engine_not_ported("GrWar_UpdateProjectiles: a network battle's end");
    const int countdown = m.at<int32_t>(b + 0x148);
    if (countdown != -1) {
        m.at<int32_t>(b + 0x148) = countdown - 1;
        if (countdown - 1 == -1) {
            end_colony_ground_battle(game, p, grwar_get_winner(game, p), false);
            m.at<uint8_t>(b + 0x190) = 1;
        }
    }
}
