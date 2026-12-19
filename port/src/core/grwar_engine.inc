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
// g_CurrentPlanetID - 1, not the unit's), its speed factor (+0x150, 3 + twice element 1 of the
// slope matrix +0x1c) and the turret's matrix (+0x64). Turrets: only +0x284 is cleared.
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
    u.set<float>(0x150, f32(d(s[1]) * 2.0 + 3.0)); // (0, 1, 0) times the matrix: its x (asm 0x41a400 reads [esp+0x18] before the pop)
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

// GrWar_SpawnLaserAirStrike (0x428590)(z, x, y, tz, tx, ty (ints), life, code, height):
// effect kind 1 from (z, x, y) toward the target point at 20 times a random speed
// factor ((GetRandom(0..14) / 10 + 0.5) * 3), attacker 10000. The height (+0x34) is
// the ground's at the strike's centre; the beam blows up within 100 of it.
void spawn_laser_air_strike(Game& game, int p, float z, float x, float y, int tz, int tx, int ty, int life, int code,
                            int height)
{
    const float aim[3] = {static_cast<float>(tz), static_cast<float>(tx), static_cast<float>(ty)};
    float v[3] = {f32(d(aim[0]) - z), f32(d(aim[1]) - x), f32(d(aim[2]) - y)};
    x87::vector_normalize(v);
    const int r = game.rng.draw(2, 0, 0xe);
    const float speed = f32((static_cast<double>(r) / 10.0 + 0.5) * 3.0);
    for (float& c : v)
        c = f32(d(speed) * c * 20.0);
    const float pos[3] = {z, x, y};
    new_effect(game, p, pos, v, aim, life, code, height, 1, kNone);
    if (colony_view_of(game, game.mem.at<int32_t>(grwar_battle(p) + 0x18c))) // the beam's model: rand() & 1
        game.crt.skip(1);
}

// GrWar_SpawnFighterBomb (0x428940)(z, x, y, tz, tx, ty (ints), life, code, height):
// effect kind 2, the same as the laser but at a fixed 20 per step.
void spawn_fighter_bomb(Game& game, int p, float z, float x, float y, int tz, int tx, int ty, int life, int code,
                        int height)
{
    const float aim[3] = {static_cast<float>(tz), static_cast<float>(tx), static_cast<float>(ty)};
    float v[3] = {f32(d(aim[0]) - z), f32(d(aim[1]) - x), f32(d(aim[2]) - y)};
    x87::vector_normalize(v);
    for (float& c : v)
        c = f32(d(c) * 20.0);
    const float pos[3] = {z, x, y};
    new_effect(game, p, pos, v, aim, life, code, height, 2, kNone);
}

// GrWar_SpawnFighterAirStrike (0x4297b0)(z, x, y, e, 40, height): unless a strike is
// flying (+0x32c), five fighters (+0x1f4, 0x40 bytes each: position +0, velocity +0xc,
// the velocity shown +0x18, age +0x24, ground height +0x28, bomb timer +0x34) start
// 1500 below z on a circle of 1500 * 1.35 round (x, y), each 60 lower than the last,
// flying in at 12 per step with their timers at GetRandom(0..4).
void spawn_fighter_air_strike(Game& game, int p, float z, float x, float y, float height)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(p);
    if (m.at<uint8_t>(b + 0x32c))
        return;
    m.at<uint8_t>(b + 0x32c) = 1;
    const float z0 = f32(d(z) - 1500.0);
    for (int k = 0, low = 0; low < 300; k++, low += 60) {
        const uint32_t f = b + 0x1f4 + static_cast<uint32_t>(k) * 0x40;
        const double angle = d(static_cast<float>(k)) / 5.0 * 6.283;
        const float s = f32(std::sin(angle) * 1500.0), c = f32(std::cos(angle) * 1500.0);
        m.at<float>(f) = f32(d(z0) - static_cast<float>(low));
        m.at<float>(f + 4) = f32(d(s) * 1.35 + x);
        m.at<float>(f + 8) = f32(d(c) * 1.35 + y);
        m.at<int32_t>(f + 0x34) = game.rng.draw(2, 0, 4);
        m.at<int32_t>(f + 0x24) = 0;
        m.at<float>(f + 0xc) = 12.0f;
        m.at<float>(f + 0x10) = f32(-(d(s) / 1500.0) * 9.999);
        m.at<float>(f + 0x14) = f32(-(d(c) / 1500.0) * 9.999);
        m.at<float>(f + 0x28) = height;
    }
}

// FireSpecialWeapon (0x430d30)(x, y, kind, e), thiscall on the battle: a computer
// player's air strike at a colony cell. The empire's charge (+0x7f4 + (kind + e*2)*4)
// is used up even when no group of the empire carries the weapon (+0x1d0 bit 0x20 for
// the fighters, kind 0; bit 8 for the lasers, kind 1) with a strike left (+0x288). The
// first such group spends one; the cell moves by GetRandom(-4..4) each way.
// - Lasers: 20 beams, each from 3000 above the ground and up to 1000 off the centre,
//   at a point within 200 of it, 300 above the ground (four GetRandoms each).
// - Fighters: GrWar_SpawnFighterAirStrike over the centre.
void fire_special_weapon(Game& game, int p, int x, int y, int kind, int e)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(p);
    m.at<int32_t>(b + 0x7f4 + static_cast<uint32_t>(kind + e * 2) * 4) = 0;
    const uint32_t bit = kind == 0 ? 0x20 : kind == 1 ? 8 : 0;
    int found = -1;
    for (int i = 0; i < m.at<int32_t>(b + 0x180) && found < 0; i++) {
        if (!used_at(game, p, i))
            continue;
        const GroundUnit& u = unit_at(game, p, i);
        if ((u.get<uint32_t>(0x1d0) & bit) && u.get<int32_t>(0x194) == e && u.get<int32_t>(0x288) > 0)
            found = i;
    }
    if (found < 0)
        return;
    GroundUnit& u = unit_at(game, p, found);
    u.set<int32_t>(0x288, u.get<int32_t>(0x288) - 1);
    const int cx = x + game.rng.draw(2, -4, 4);
    const int cy = y + game.rng.draw(2, -4, 4);
    float fx = f32(d(static_cast<float>(cx)) / 2.0), fy = f32(d(static_cast<float>(cy)) / 2.0);
    fx = f32(d(fx) / 99.0 * 100.0);
    fy = f32(d(fy) / 99.0 * 100.0);
    const double w = m.at<float>(0x6aea8c), h = m.at<float>(0x6aea90); // g_PlanetWidth / g_PlanetHeight
    const float px = f32(-(w * fx / 99.0 - w / 2.0));
    const float py = f32(h * fy / 99.0 - h / 2.0);
    const float gy = f32(static_cast<double>(cy) / 4.0), gx = f32(static_cast<double>(cx) / 4.0);
    float ground = 0.0f;
    if (!(gx > 200.0f) && !(gy > 200.0f))
        ground = colony_get_terrain_height(game, gx, gy, m.at<int32_t>(b + 0x18c) - 1);
    if (kind == 0) {
        spawn_fighter_air_strike(game, p, ground, px, py, ground);
        return;
    }
    const int ground_i = ftol_x87(d(ground));
    const int aim_z = ftol_x87(d(ground) + 300.0);
    const float z0 = f32(d(ground) - 3000.0);
    for (int n = 0; n < 20; n++) {
        const int ra = game.rng.draw(2, 0, 399);
        const int ty = ftol_x87(d(static_cast<float>(ra)) + py - 200.0);
        const int rb = game.rng.draw(2, 0, 399);
        const int tx = ftol_x87(d(static_cast<float>(rb)) + px - 200.0);
        const int rc = game.rng.draw(2, 0, 1999);
        const float sy = f32(d(static_cast<float>(rc)) + py - 1000.0);
        const int rd = game.rng.draw(2, 0, 1999);
        const float sx = f32(d(static_cast<float>(rd)) + px - 1000.0);
        spawn_laser_air_strike(game, p, z0, sx, sy, aim_z, tx, ty, 300, 10, ground_i);
        // (the laser sound on the colony screen)
    }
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
    if ((weapons & 0x100) && k == 4) {
        // the gun: a volley of 18 shells (CreateGunAttackEffect into g_GrWar_Projectiles,
        // which Colony_TickBattleEffects moves and drops: nothing reads them), a flash and
        // the blast sound, and the damage at once. The live member count multiplies the
        // roll twice (the original's bug: members * (members * roll)).
        const int dmg = roll();
        float tx, ty;
        target_point(game, p, target, tx, ty);
        // rand(): the sound 1, each shell 6 and 2 in CreateGunAttackEffect, the flash 1,
        // the blast sound 1
        game.crt.skip(1 + 18 * (6 + 2) + 1 + 1);
        int total = live_members(u) * (live_members(u) * dmg);
        if (target >= 0 && kills_unit_group(unit_at(game, p, target)))
            total = side_damage(game, unit_at(game, p, target), f32(d(tx) - x), f32(d(ty) - y), total);
        damage_and_remove(game, p, target, total, me);
    }
    if ((weapons & 0x800) && k == 7) {
        // the ray (Laser05): hits at once. TransformCoordinate_GridToView picks the
        // target's model on screen along the line from the shooter (z - 10) through the
        // target; any hit is on that line, so the direction used for the hit side is the
        // one to the target's point either way.
        const int roll7 = roll();
        float tx, ty;
        target_point(game, p, target, tx, ty);
        // the bolt (CombatEffect, 12 points, at the head of g_Colony_EffectObjectList):
        // CreateCombatEffect draws 6 rand() for each of its 10 inner points. Its tick
        // (CombatEffect_Update, from Colony_TickBattleEffects) draws more: not mirrored.
        game.crt.skip(60);
        int dmg = live_members(u) * roll7;
        if (target >= 0 && kills_unit_group(unit_at(game, p, target)))
            dmg = side_damage(game, unit_at(game, p, target), f32(d(tx) - x), f32(d(ty) - y), dmg);
        damage_and_remove(game, p, target, dmg, me);
    }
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

// --- the colony path maps and the path finder --------------------------------------------

// The planet's path map record (g_PathMaps, 0x24 bytes): +0 the slope buffer while
// building, +4 map 0 (the build mode's), +8..+0x14 maps 1..4, +0x18 a copy of map 1's
// pointer, +0x1c ticks unused, +0x20 built.
uint32_t path_map_record(int planet) { return 0x822d8c + static_cast<uint32_t>(planet) * 0x24; }

// PlanetGrid_FindNearestToCentre (0x4339e0)(map, value): the cell holding value on
// square rings out from the centre (99..100, then 98..101, ... 1..198), each ring's
// sides in turn (column lo, column hi, row lo, row hi); g_PlanetGrid_FoundRow/Col
// (0x824c10/14) are written as it goes, 100/100 when none.
void grid_find_nearest_to_centre(Game& game, const uint16_t* map, int value)
{
    auto& m = game.mem;
    int& row = m.at<int32_t>(0x824c10);
    int& col = m.at<int32_t>(0x824c14);
    for (int lo = 99, hi = 100; lo >= 1; lo--, hi++) {
        col = lo;
        for (row = lo; row <= hi; row++)
            if (map[row * 200 + lo] == value)
                return;
        col = hi;
        for (row = lo; row <= hi; row++)
            if (map[row * 200 + hi] == value)
                return;
        row = lo;
        for (col = lo; col <= hi; col++)
            if (map[lo * 200 + col] == value)
                return;
        row = hi;
        for (col = lo; col <= hi; col++)
            if (map[hi * 200 + col] == value)
                return;
    }
    row = 100;
    col = 100;
}

// PlanetGrid_FloodFill (0x433b20)(map, slopes, value, row, col, limit): the cells
// joined to (row, col) through the 4 neighbours holding its old value, each step's
// slope byte (|byte| as a float <= limit) allowing it, become value. Sweeps forward
// and backward over the map until a sweep changes nothing; returns the cells filled.
int grid_flood_fill(uint16_t* map, const int8_t* slopes, int value, int row, int col, float limit)
{
    const int old = map[row * 200 + col];
    int mark = old + 1;
    if (mark == value)
        mark++;
    map[row * 200 + col] = static_cast<uint16_t>(mark);
    int count = 0;
    const auto ok = [&](int cell, int k) {
        const int s = slopes[cell * 8 + k];
        return d(f32(s < 0 ? -s : s)) <= d(limit);
    };
    const auto at = [&](int cell) -> uint16_t& {
        if (cell < 0 || cell >= 40000)
            engine_not_ported("PlanetGrid_FloodFill reaching past the map");
        return map[cell];
    };
    const auto visit = [&](int cell) {
        count++;
        if (at(cell - 1) == old && ok(cell, 1))
            at(cell - 1) = static_cast<uint16_t>(mark);
        if (at(cell - 200) == old && ok(cell, 3))
            at(cell - 200) = static_cast<uint16_t>(mark);
        if (at(cell + 200) == old && ok(cell, 4))
            at(cell + 200) = static_cast<uint16_t>(mark);
        if (at(cell + 1) == old && ok(cell, 6))
            at(cell + 1) = static_cast<uint16_t>(mark);
        map[cell] = static_cast<uint16_t>(value);
    };
    for (bool changed = true; changed;) {
        changed = false;
        for (int cell = 0; cell < 40000; cell++)
            if (map[cell] == mark) {
                visit(cell);
                changed = true;
            }
        for (int cell = 39999; cell >= 0; cell--)
            if (map[cell] == mark) {
                visit(cell);
                changed = true;
            }
    }
    return count;
}

// PathMap_Build (0x433f40)(planet - 1, build 0), thiscall on the record: maps 1..4.
// Heights at each cell's centre; each inner cell's 8 slopes, f32(difference * 0.0488)
// held to +-2.9, times 10 truncated. A map k cell is passable (1) with more than 2 of
// its 4 neighbour slopes within g_GrWar_PathSlopeLimits[k] (0x6acec4), or exactly 2
// that are not opposite; map 3 all inner cells. Map 1 keeps the first region from the
// centre outward with 7000 cells or more; maps 2..4 flood once from the cell map 1
// ended on. The region becomes 0xfde8, the rest 0xfde9, then the surface's blocked
// 4 x 4 squares (+0x330, 13 bytes per 4 columns, 2 bits per 4 rows) 0xfde9.
void path_map_build(Game& game, int planet)
{
    auto& m = game.mem;
    const uint32_t rec = path_map_record(planet);
    game.heap_pointer(rec, true);
    for (uint32_t o = 8; o <= 0x14; o += 4)
        game.heap_pointer(rec + o, true);
    std::vector<float> h(40000);
    for (int i = 0; i < 200; i++) {
        const float a = f32((static_cast<double>(i) + 0.5) / 4.0);
        for (int j = 0; j < 200; j++) {
            const float b = f32((static_cast<double>(j) + 0.5) / 4.0);
            h[static_cast<std::size_t>(i * 200 + j)] =
                d(a) <= 200.0 && d(b) <= 200.0 ? colony_get_terrain_height(game, a, b, planet - 1) : 0.0f;
        }
    }
    std::vector<int8_t> slopes(320000);
    static constexpr int kNear[8] = {-201, -1, 199, -200, 200, -199, 1, 201};
    for (int i = 1; i < 199; i++)
        for (int j = 1; j < 199; j++) {
            const int cell = i * 200 + j;
            const float c = h[static_cast<std::size_t>(cell)];
            for (int k = 0; k < 8; k++) {
                float v = f32(d(f32(d(h[static_cast<std::size_t>(cell + kNear[k])]) - c)) * 0.0488);
                if (d(v) < -2.9)
                    v = -2.9f;
                if (d(v) > 2.9)
                    v = 2.9f;
                slopes[static_cast<std::size_t>(cell * 8 + k)] = static_cast<int8_t>(ftol_x87(d(v) * 10.0f));
            }
        }
    auto& maps = game.path_maps.at(static_cast<std::size_t>(planet));
    maps.assign(4 * 40000, 0);
    const auto& surf = game.colony_surfaces.at(g::Planet_ColonyMapID(m, planet));
    for (int k = 1; k <= 4; k++) {
        uint16_t* map = maps.data() + (k - 1) * 40000;
        std::fill(map, map + 40000, uint16_t{0xfde9});
        const float limit = m.at<float>(0x6acec4 + static_cast<uint32_t>(k) * 4);
        for (int i = 1; i < 199; i++)
            for (int j = 1; j < 199; j++) {
                const int cell = i * 200 + j;
                bool pass = k == 3;
                if (!pass) {
                    const auto in = [&](int s) {
                        const int v = slopes[static_cast<std::size_t>(cell * 8 + s)];
                        return d(f32(v < 0 ? -v : v)) <= d(limit);
                    };
                    const bool a = in(1), b = in(3), c = in(4), e = in(6);
                    const int n = a + b + c + e;
                    pass = n > 2 || (n == 2 && !(a && e) && !(b && c));
                }
                if (pass)
                    map[cell] = 1;
            }
        int filled;
        do {
            for (int c = 0; c < 40000; c++)
                if (map[c] == 0xfde8)
                    map[c] = 0x14;
            if (k == 1)
                grid_find_nearest_to_centre(game, map, 1);
            filled = grid_flood_fill(map, slopes.data(), 0xfde8, m.at<int32_t>(0x824c10), m.at<int32_t>(0x824c14),
                                     limit);
        } while (filled < 7000 && k == 1);
        for (int c = 0; c < 40000; c++)
            if (map[c] == 1)
                map[c] = 0xfde9;
        for (int c = 0; c < 40000; c++)
            if (map[c] == 0x14)
                map[c] = 0xfde9;
        const auto block = [&](int row, int col) {
            for (int r = 0; r < 4; r++)
                for (int q = 0; q < 4; q++)
                    map[(row + r) * 200 + col + q] = 0xfde9;
        };
        for (int j = 0; j < 50; j++) {
            for (int i = 0; i < 12; i++) {
                const uint8_t bits = surf.raw[0x330 + static_cast<std::size_t>(13 * j + i)];
                for (int q = 0; q < 4; q++)
                    if (bits >> (2 * q) & 3)
                        block(16 * i + 4 * q, 4 * j);
            }
            const uint8_t bits = surf.raw[0x330 + static_cast<std::size_t>(13 * j + 12)];
            for (int q = 0; q < 2; q++)
                if (bits >> (2 * q) & 3)
                    block(192 + 4 * q, 4 * j);
        }
    }
    game.heap_pointer(rec + 0x18, true);
    game.heap_pointer(rec, false);
    // +0x760804 (the build's clock() time) is not kept.
}

// The planet's map k (1..4): PathMap_EnsureBuilt (0x433ee0) builds them first.
uint16_t* path_map(Game& game, int planet, int k)
{
    auto& maps = game.path_maps.at(static_cast<std::size_t>(planet));
    if (maps.empty()) {
        // also when a loaded game says built: the build reads only terrain and surface,
        // but it leaves g_PlanetGrid_FoundRow/Col, which the original did not then
        auto& m = game.mem;
        const int row = m.at<int32_t>(0x824c10), col = m.at<int32_t>(0x824c14);
        const bool built = m.at<uint8_t>(path_map_record(planet) + 0x20) != 0;
        path_map_build(game, planet);
        if (built) {
            m.at<int32_t>(0x824c10) = row;
            m.at<int32_t>(0x824c14) = col;
        }
    }
    if (k < 1 || k > 4)
        engine_not_ported("a path map other than 1..4");
    return maps.data() + (k - 1) * 40000;
}

void path_map_ensure_built(Game& game, int planet)
{
    auto& m = game.mem;
    const uint32_t rec = path_map_record(planet);
    if (!m.at<uint8_t>(rec + 0x20)) {
        game.path_maps.at(static_cast<std::size_t>(planet)).clear();
        path_map(game, planet, 1);
        m.at<uint8_t>(rec + 0x20) = 1;
    }
    m.at<int32_t>(rec + 0x1c) = 0;
}

// Colony_TickBattleEffects' free of maps unused for 600 ticks: +0 and +8..+0x14 go
// (+4 and the copy at +0x18 stay).
void path_map_free(Game& game, int planet)
{
    const uint32_t rec = path_map_record(planet);
    game.heap_pointer(rec, false);
    for (uint32_t o = 8; o <= 0x14; o += 4)
        game.heap_pointer(rec + o, false);
    game.mem.at<uint8_t>(rec + 0x20) = 0;
    game.mem.at<int32_t>(rec + 0x1c) = 0;
    game.path_maps.at(static_cast<std::size_t>(planet)).clear();
}

// The search's globals (g_GrWarPath_*), in the image.
struct PathGlobals {
    Memory& m;
    uint16_t* cost; // g_GrWarPath_Cost (0xc0dab4), 200 x 200
    explicit PathGlobals(Memory& mem) : m(mem), cost(reinterpret_cast<uint16_t*>(mem.ptr(0xc0dab4, 80000))) {}
    int32_t& goal_x() { return m.at<int32_t>(0xc21340); }
    int32_t& goal_y() { return m.at<int32_t>(0xc21344); }
    int32_t& target_x() { return m.at<int32_t>(0xc24254); }
    int32_t& target_y() { return m.at<int32_t>(0xc24258); }
    int32_t& best() { return m.at<int32_t>(0xc0daa4); }
    uint8_t& done() { return m.at<uint8_t>(0xc0daa8); }
    uint8_t& grown() { return m.at<uint8_t>(0xc2134c); }
    uint8_t& use_limits() { return m.at<uint8_t>(0xc2426c); }
    int32_t& cost_limit() { return m.at<int32_t>(0xc2133c); }
    int32_t& estimate_limit() { return m.at<int32_t>(0xc21348); }
    int32_t& open_count() { return m.at<int32_t>(0xc22ad0); }
    uint16_t& open_x(int i) { return m.at<uint16_t>(0xc22ad4 + static_cast<uint32_t>(i) * 6); }
    uint16_t& open_y(int i) { return m.at<uint16_t>(0xc22ad6 + static_cast<uint32_t>(i) * 6); }
    uint16_t& open_pri(int i) { return m.at<uint16_t>(0xc22ad8 + static_cast<uint32_t>(i) * 6); }
    int32_t& arrived() { return m.at<int32_t>(0xc0daac); }
    int32_t& no_move() { return m.at<int32_t>(0xc0dab0); }
    int32_t& range() { return m.at<int32_t>(0xc0da98); }
    int32_t& goal_has_unit() { return m.at<int32_t>(0xc2424c); }
    int32_t& counter() { return m.at<int32_t>(0xc24260); }
};

int estimate(PathGlobals& g, int x, int y)
{
    const int dx = std::abs(x - g.goal_x()), dy = std::abs(y - g.goal_y());
    return std::max(dx, dy) * 7 + std::min(dx, dy) * 2;
}

// GrWarPath_VisitCell (0x657a10)(x, y, cost, step): a cell of the goal area (0) ends
// the search there (the best scored one, or the first while nothing is done and the
// area did not grow); a cheaper way to a passable cell within the limits is kept and
// the cell put on the open heap (in place when there, no sift; at most 1000).
void path_visit(PathGlobals& g, uint16_t x, uint16_t y, uint32_t base, uint32_t step)
{
    if (x == 0 || y == 0 || x > 198 || y > 198)
        return;
    const uint32_t c = base + step;
    const int cell = y + x * 200;
    const uint16_t cur = g.cost[cell];
    if (cur == 0) {
        const int score = estimate(g, x, y) * 5 + static_cast<int>(c & 0xffff) * 2;
        if (score < g.best() || (!g.done() && !g.grown())) {
            g.best() = score;
            g.target_x() = x;
            g.target_y() = y;
        }
        g.done() = 1;
        return;
    }
    if (g.done() || cur <= static_cast<uint16_t>(c) || cur > 65000)
        return;
    const int e = estimate(g, x, y);
    if (g.cost_limit() < static_cast<int>((e + c) & 0xffff) && g.use_limits())
        return;
    if (g.estimate_limit() < e && g.use_limits())
        return;
    if (e * 2 + 0x23 <= g.estimate_limit())
        g.estimate_limit() = e * 2 + 0x23;
    if (g.estimate_limit() < 0x8d)
        g.estimate_limit() = 0x8c;
    const int score = e * 5 + static_cast<int>(c & 0xffff) * 2;
    if (score < g.best()) {
        g.best() = score;
        g.target_x() = x;
        g.target_y() = y;
    }
    const uint16_t pri = static_cast<uint16_t>(e + c);
    int i = g.open_count() + 1;
    if (cur < 65000)
        for (int k = 1; k <= g.open_count(); k++)
            if (g.open_x(k) == x && g.open_y(k) == y) {
                i = k;
                break;
            }
    if (i > g.open_count()) {
        if (g.open_count() > 999)
            g.open_count()--;
        i = ++g.open_count();
        while (i > 1) {
            const int parent = i >> 1;
            if (g.open_pri(parent) <= pri)
                break;
            g.open_x(i) = g.open_x(parent);
            g.open_y(i) = g.open_y(parent);
            g.open_pri(i) = g.open_pri(parent);
            i = parent;
        }
    }
    g.open_x(i) = x;
    g.open_y(i) = y;
    g.open_pri(i) = pri;
    g.cost[cell] = static_cast<uint16_t>(c);
}

// GrWarPath_ExpandNext (0x657cd0): the open heap's first cell is taken (the last put
// in its place and sifted down, through g_GrWarPath_SwapXY/SwapPriority) and its 8
// neighbours visited (5 straight, 6 diagonal); an empty heap ends the search.
void path_expand_next(PathGlobals& g)
{
    auto& m = g.m;
    if (g.open_count() <= 0) {
        g.done() = 1;
        return;
    }
    if (g.done())
        return;
    const uint16_t x = g.open_x(1), y = g.open_y(1);
    m.at<int32_t>(0xc0da90) = y; // g_GrWarPath_LastY
    m.at<int32_t>(0xc0da94) = x; // g_GrWarPath_LastX
    const uint16_t base = g.cost[y + x * 200];
    const int n = g.open_count();
    g.open_x(1) = g.open_x(n);
    g.open_y(1) = g.open_y(n);
    g.open_pri(1) = g.open_pri(n);
    g.open_count() = n - 1;
    for (int i = 1;;) {
        int s = i;
        if (2 * i <= n - 1 && g.open_pri(2 * i) < g.open_pri(i))
            s = 2 * i;
        if (2 * i + 1 <= n - 1 && g.open_pri(2 * i + 1) < g.open_pri(s))
            s = 2 * i + 1;
        if (s == i)
            break;
        const uint16_t sx = g.open_x(i), sy = g.open_y(i), sp = g.open_pri(i);
        m.at<uint16_t>(0xc0da9c) = sx; // g_GrWarPath_SwapXY
        m.at<uint16_t>(0xc0da9e) = sy;
        m.at<uint16_t>(0xc0daa0) = sp; // g_GrWarPath_SwapPriority
        g.open_x(i) = g.open_x(s);
        g.open_y(i) = g.open_y(s);
        g.open_pri(i) = g.open_pri(s);
        g.open_x(s) = sx;
        g.open_y(s) = sy;
        g.open_pri(s) = sp;
        i = s;
    }
    const auto u = [](int v) { return static_cast<uint16_t>(v); };
    path_visit(g, u(x - 1), u(y - 1), base, 6);
    path_visit(g, x, u(y - 1), base, 5);
    path_visit(g, u(x + 1), u(y - 1), base, 6);
    path_visit(g, u(x - 1), y, base, 5);
    path_visit(g, u(x + 1), y, base, 5);
    path_visit(g, u(x - 1), u(y + 1), base, 6);
    path_visit(g, x, u(y + 1), base, 5);
    path_visit(g, u(x + 1), u(y + 1), base, 6);
}

// IsUnitReadyForCombat (0x40f4d0): used, not dead (2, 0x40000000), placed.
bool unit_ready(Game& game, int p, int i)
{
    if (!used_at(game, p, i))
        return false;
    const GroundUnit& u = unit_at(game, p, i);
    const uint32_t f = u.get<uint32_t>(0x188);
    return !(f & 2) && !(f & 0x40000000) && !(u.raw[0x18c] & 4);
}

// The 3 x 3 cells around a cell as taken by a unit (0xfdea).
void block_around(PathGlobals& g, int x, int y)
{
    const int c = y + x * 200;
    for (int dx = -200; dx <= 200; dx += 200)
        for (int dy = -1; dy <= 1; dy++)
            g.cost[c + dx + dy] = 0xfdea;
}

// ftol(f32(to - from) / f32(m + 0.01) + f32(from) + 0.5): a cell one step along.
int step_toward(int from, int to, float m)
{
    return ftol_x87(d(f32(to - from)) / d(m) + d(f32(from)) + 0.5);
}

struct PathStep {
    int x, y;
    bool arrived;
};

// GrWar_FindPath (0x658220)(x, y, goal x, goal y, range, unit, planet): the next cell
// toward the goal (g_TargetGridCoord_X/Y) and whether the unit is there
// (g_GrWarPath_Arrived). The unit's +0x1b8 counts its searches: a search runs at 1..10
// (10 jumps to 470), then every 20th, and at 500 without the cost limits; others
// return at once (no move).
PathStep find_path(Game& game, int x0, int y0, int gx, int gy, int range, int self, int planet)
{
    auto& m = game.mem;
    PathGlobals g(m);
    m.at<int32_t>(0xc24268) = planet; // g_GrWarPath_Planet
    path_map_ensure_built(game, planet);
    g.goal_x() = gx;
    g.goal_y() = gy;
    if (range < 1)
        range = 1;
    g.target_x() = x0;
    g.target_y() = y0;
    g.best() = 50000;
    GroundUnit& u = unit_at(game, planet, self);
    int map_index = design_field(game, u.get<int32_t>(0x198), u.get<int32_t>(0x15c), 0x44) - 0x12;
    if (u.get<uint32_t>(0x188) & 0x200000)
        map_index = 3;
    m.at<int32_t>(0xc24264) = map_index; // g_GrWarPath_MapIndex
    u.set<int32_t>(0x1b8, u.get<int32_t>(0x1b8) + 1);
    if (u.get<int32_t>(0x1b8) == 10)
        u.set<int32_t>(0x1b8, 0x1d6);
    const int counter = u.get<int32_t>(0x1b8);
    g.counter() = counter;
    if (counter > 10 && counter % 20 != 0 && counter != 500 && counter != 501) {
        g.arrived() = 0;
        g.no_move() = 1;
        return {g.target_x(), g.target_y(), false};
    }
    m.at<int32_t>(0xc2425c)++; // g_GrWarPath_SearchCount
    if ((gy - y0) * (gy - y0) + (gx - x0) * (gx - x0) < range * range) {
        g.arrived() = 1;
        g.no_move() = 1;
        return {g.target_x(), g.target_y(), true};
    }
    g.open_x(1) = static_cast<uint16_t>(x0);
    g.open_y(1) = static_cast<uint16_t>(y0);
    g.open_pri(1) = 50000;
    g.open_count() = 1;
    const int goal = gy + gx * 200, start = y0 + x0 * 200;
    g.cost[goal] = 0;
    g.cost[start] = 1;
    if (g.cost[goal] == 1) {
        g.arrived() = 1;
        g.no_move() = 1;
        return {g.target_x(), g.target_y(), true};
    }
    g.use_limits() = counter != 500;
    {
        const int dx = std::abs(x0 - gx), dy = std::abs(y0 - gy);
        const int e = std::max(dx, dy) * 7 + std::min(dx, dy) * 2;
        g.cost_limit() = std::max(e * 3 + 0x46, 0x118);
        g.estimate_limit() = std::max(e * 2 + 0x23, 0x8c);
        g.best() = e * 5 + 2;
    }
    std::memcpy(g.cost, path_map(game, planet, map_index), 80000);
    const int count = m.at<int32_t>(grwar_battle(planet) + 0x180);
    // the cells of the other units (and the cells they go to) that do not head for the
    // same place, or have searched more than 5 times
    int tx = -1, ty = -1;
    {
        const uint32_t f = u.get<uint32_t>(0x188);
        if (f & 0x400) {
            tx = u.get<int32_t>(0x1b0);
            ty = u.get<int32_t>(0x1b4);
        }
        if (f & 0x100)
            target_cell(game, planet, u.get<int32_t>(0x23c), tx, ty);
    }
    const auto inner = [](int x, int y) { return x > 0 && x < 199 && y > 0 && y < 199; };
    for (int j = 0; j < count; j++) {
        if (j == self || !unit_ready(game, planet, j))
            continue;
        GroundUnit& o = unit_at(game, planet, j);
        const uint32_t f = o.get<uint32_t>(0x188);
        if (f & 0x4020000)
            continue;
        int ox = -1, oy = -1;
        if (f & 0x400) {
            ox = o.get<int32_t>(0x1b0);
            oy = o.get<int32_t>(0x1b4);
        }
        if ((f & 0x800) && (f & 0x100))
            target_cell(game, planet, o.get<int32_t>(0x23c), ox, oy);
        if (ox == tx && oy == ty && o.get<int32_t>(0x1b8) <= 5)
            continue;
        for (const std::size_t at : {std::size_t{0x1a0}, std::size_t{0x1a8}}) {
            const int cx = o.get<int32_t>(at), cy = o.get<int32_t>(at + 4);
            if ((cx != x0 || cy != y0) && inner(cx, cy))
                block_around(g, cx, cy);
        }
    }
    // the buildings' footprints (0xfdeb): x from cx - w/2 to cx + w/2 + w%2, y from
    // cy - h/2 - h%2 to cy + h/2
    const int slots = m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(planet) * 4); // g_Planet_BuildingSlotsUsed
    for (int s = 1; s <= slots; s++) {
        const BuildingRecord& r = building_at(game, planet, s);
        const int type = r.type();
        if (type == 0)
            continue;
        const int cx = ftol_x87(r.get<float>(0xc)), cy = ftol_x87(r.get<float>(0x10));
        const int w = g::BuildingModel_CellsX(m, type), hh = g::BuildingModel_CellsY(m, type);
        const int x1 = cx - w / 2, x2 = w / 2 + w % 2 + cx;
        const int y1 = cy - hh / 2 - hh % 2, y2 = hh / 2 + cy;
        for (int x = x1; x < x2; x++)
            for (int y = y1; y < y2; y++) {
                if (x * 200 + y < 0 || x * 200 + y >= 40000)
                    engine_not_ported("GrWar_FindPath: a building's footprint past the map");
                g.cost[x * 200 + y] = 0xfdeb;
            }
    }
    if (g.cost[goal] == 0xfde8)
        g.cost[goal] = 0;
    g.goal_has_unit() = 0;
    g.cost[start] = 1;
    g.arrived() = 0;
    g.no_move() = 0;
    g.grown() = 0;
    g.range() = range;
    int kept = -1; // the range a cell taken by a unit was first seen at
    if (u.get<int32_t>(0x1bc) >= 0) {
        g.range() = u.get<int32_t>(0x1bc);
        if (g.range() > range)
            g.grown() = 1;
    }
    // the goal area: passable cells (0xfde8) within the range become 0, the range
    // growing by 1 until there is one; the start inside it ends the search
    int lo_y = gy - g.range(), hi_y = g.range() + gy;
    const int x_of = gx - gy;
    for (;;) {
        int n = g.cost[goal] == 0 ? 1 : 0;
        uint8_t unit_seen = 0;
        const int xs = std::max(x_of + lo_y, 1), xe = std::min(x_of + hi_y, 0xc6);
        const int ys = std::max(lo_y, 1), ye = std::min(hi_y, 0xc6);
        for (int x = xs; x < xe; x++)
            for (int y = ys; y < ye; y++) {
                uint16_t& c = g.cost[x * 200 + y];
                if (c == 0xfde9)
                    continue;
                const int ddx = g.goal_x() - x, ddy = g.goal_y() - y;
                if (ddx * ddx + ddy * ddy >= g.range() * g.range())
                    continue;
                if (c == 1) {
                    if (g.range() == range || !g.goal_has_unit() || g.counter() > 500)
                        g.arrived() = 1;
                    else
                        g.arrived() = 0;
                    g.no_move() = 1;
                    u.set<int32_t>(0x1bc, kept >= 0 ? kept : g.range());
                    return {g.target_x(), g.target_y(), g.arrived() != 0};
                }
                if (c == 0xfde8) {
                    c = 0;
                    n++;
                } else if (c == 0xfdea) {
                    unit_seen = 1;
                    if (kept < 0)
                        kept = g.range();
                }
            }
        if (n == 0) {
            g.grown() = 1;
            g.range()++;
            lo_y--;
            hi_y++;
        }
        g.goal_has_unit() |= unit_seen;
        if (n != 0)
            break;
    }
    u.set<int32_t>(0x1bc, kept >= 0 ? kept : g.range());
    g.done() = 0;
    do
        path_expand_next(g);
    while (!g.done());
    if (g.target_x() == x0 && g.target_y() == y0) {
        bool skip = false;
        if (g.goal_has_unit()) {
            if (g.counter() > 500)
                u.set<int32_t>(0x1b8, 0xb);
            skip = g.counter() <= 0x2bc;
        }
        if (!skip)
            g.arrived() = g.counter() > 500 ? 1 : 0;
    } else if (u.get<int32_t>(0x1b8) == 500) {
        u.set<int32_t>(0x1b8, 499);
    }
    // the way back from the best cell: each step to the cheapest non-zero neighbour
    // (a 0 cell counts as 64000) until the start (1)
    int steps = 0, moves = 0;
    {
        int cx = g.target_x(), cy = g.target_y();
        static constexpr int kDx[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
        static constexpr int kDy[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
        for (;;) {
            steps++;
            if (steps > 1001)
                engine_not_ported("GrWar_FindPath: a path of more than 1001 steps");
            m.at<int16_t>(0xc21354 + static_cast<uint32_t>(steps) * 2) = static_cast<int16_t>(cx); // g_GrWarPath_StepX
            m.at<int16_t>(0xc21b28 + static_cast<uint32_t>(steps) * 2) = static_cast<int16_t>(cy); // g_GrWarPath_StepY
            const int cell = cx * 200 + cy;
            uint32_t best = g.cost[cell];
            if (best == 0)
                best = 64000;
            int nx = cx, ny = cy;
            for (int k = 0; k < 8; k++) {
                const uint32_t v = g.cost[cell + kDx[k] * 200 + kDy[k]];
                if (k == 7)
                    m.at<uint32_t>(0xc24250) = v; // g_GrWarPath_CostSpill_Unused
                if (v < best && v != 0) {
                    best = v;
                    nx = cx + kDx[k];
                    ny = cy + kDy[k];
                }
            }
            if (nx != cx || ny != cy)
                moves++;
            if (best == 1 || (nx == cx && ny == cy)) {
                g.target_x() = cx;
                g.target_y() = cy;
                break;
            }
            g.target_x() = nx;
            cx = nx;
            cy = ny;
        }
    }
    m.at<int32_t>(0xc21350) = moves == 1 ? 1 : 0; // g_GrWarPath_OneStep_Unused
    g.no_move() = moves == 0 ? 1 : 0;
    m.at<uint8_t>(0xc21338) = 1; // g_GrWarPath_TraceDone_Unused
    // the farthest step seen in a straight line from the start
    int bx = 0, by = 0;
    for (int i = steps; i >= 1; i--) {
        const int sx = m.at<uint16_t>(0xc21354 + static_cast<uint32_t>(i) * 2);
        const int sy = m.at<uint16_t>(0xc21b28 + static_cast<uint32_t>(i) * 2);
        const int mm = std::max(std::abs(x0 - sx), std::abs(y0 - sy));
        const float step = f32(1.0 / d(f32(static_cast<double>(mm) + 0.01)));
        bool clear = true;
        if (d(step) <= 1.001) {
            const float dx = f32(sx - x0), fx = f32(x0), dy = f32(sy - y0), fy = f32(y0);
            for (float t = step; d(t) <= 1.001; t = f32(d(t) + step)) {
                const int px = ftol_x87(d(t) * dx + fx + 0.5);
                const int py = ftol_x87(d(t) * dy + fy + 0.5);
                const uint16_t v = g.cost[px * 200 + py];
                if (v >= 0xfde9 && v <= 0xfdeb) {
                    clear = false;
                    break;
                }
            }
        }
        if (clear) {
            bx = sx;
            by = sy;
        }
    }
    if (bx > 0) {
        g.target_x() = bx;
        g.target_y() = by;
    }
    // the cell one step toward it; the other units' next cells are taken again
    const float mm = f32(static_cast<double>(std::max(std::abs(x0 - g.target_x()), std::abs(y0 - g.target_y()))) + 0.01);
    const int fx = step_toward(x0, g.target_x(), mm);
    const int fy = step_toward(y0, g.target_y(), mm);
    for (int j = 0; j < count; j++) {
        if (j == self || !unit_ready(game, planet, j))
            continue;
        GroundUnit& o = unit_at(game, planet, j);
        if (o.get<uint32_t>(0x188) & 0x4020000)
            continue;
        const int cx = o.get<int32_t>(0x1a0), cy = o.get<int32_t>(0x1a4);
        const int nx = o.get<int32_t>(0x1a8), ny = o.get<int32_t>(0x1ac);
        const float om = f32(static_cast<double>(std::max(std::abs(cx - nx), std::abs(cy - ny))) + 0.01);
        const int ux = step_toward(cx, nx, om), uy = step_toward(cy, ny, om);
        if (ux == x0 && uy == y0 && j >= self)
            continue;
        if (!inner(ux, uy))
            continue;
        if (std::abs(ux - x0) <= 1 && std::abs(uy - y0) <= 1 && j >= self)
            g.cost[ux * 200 + uy] = 0xfdea;
        else
            block_around(g, ux, uy);
    }
    const auto blocked = [&](int x, int y) {
        const uint16_t v = g.cost[x * 200 + y];
        return v >= 0xfde9 && v <= 0xfdeb;
    };
    if ((fx != x0 || fy != y0) && blocked(fx, fy)) {
        // the step is taken: the free neighbour of the start nearest the target
        float best = 1e10f;
        for (int k = 0; k < 9; k++) {
            if (k == 4)
                continue;
            const int nx = k / 3 - 1 + x0, ny = k % 3 - 1 + y0;
            const int ddx = g.target_x() - nx, ddy = g.target_y() - ny;
            const float dist = f32(std::sqrt(static_cast<double>(ddy * ddy + ddx * ddx)));
            if ((nx != fx || ny != fy) && d(dist) < d(best)) {
                best = dist;
                bx = nx;
                by = ny;
            }
        }
        if (blocked(bx, by)) {
            g.target_x() = x0;
            g.target_y() = y0;
            g.no_move() = 1;
        } else {
            g.target_x() = bx;
            g.target_y() = by;
        }
    }
    if (g.target_x() == x0 && g.target_y() == y0)
        g.no_move() = 1;
    if (g.use_limits() && !g.no_move())
        u.set<int32_t>(0x1b8, 0);
    g.counter() = u.get<int32_t>(0x1b8);
    return {g.target_x(), g.target_y(), g.arrived() != 0};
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

// StoryCheckSpyCaught (0x5dcc1a)(unit): a player's group that would not fight (flag 4,
// story 854's police): when idle (no 0x400 or 0x100), 3 in 100 it targets the nearest
// enemy (FindClosestEnemyUnit), else 1 in 100 a built building of the planet: the
// nearest by grid cell, or one within 6 cells by the reservoir draw Random_Range(5,
// 1, k) <= 1; otherwise (or busy) 5 in 100 it stops (flags 0x900 cleared).
void story_check_spy_caught(Game& game, int p, int self)
{
    auto& m = game.mem;
    GroundUnit& u = unit_at(game, p, self);
    if (u.get<int32_t>(0x194) != m.at<int32_t>(0x6d2c68))
        return;
    const int planet = u.get<int32_t>(0x280);
    const auto busy = [&] { return (u.get<uint32_t>(0x188) & 0x400) || (u.get<uint32_t>(0x188) & 0x100); };
    if (!busy() && game.rng.draw(5, 0, 99) < 3) { // (line 0x133a)
        const int t = find_closest_enemy_unit(game, planet, u);
        if (t != kNone)
            set_tank_target(game, planet, self, t);
        return;
    }
    if (!busy() && game.rng.draw(5, 0, 99) == 0) { // (line 0x133f)
        int best = 0, best_dist = 0, near = 0;
        for (int b = 1; b <= m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(planet) * 4); b++) {
            const BuildingRecord& r = game.buildings.at(static_cast<std::size_t>(planet)).at(static_cast<std::size_t>(b));
            if (r.type() == 0 || r.get<uint16_t>(8) != 0)
                continue;
            const int by = static_cast<int32_t>(r.get<float>(0x10));
            const int bx = static_cast<int32_t>(r.get<float>(0xc));
            const int dx = u.get<int32_t>(0x1a0) - bx, dy = u.get<int32_t>(0x1a4) - by;
            const int dist = static_cast<int32_t>(std::sqrt(static_cast<double>(static_cast<float>(dy * dy + dx * dx))));
            if (best == 0 || (dist < 7 && game.rng.draw(5, 1, ++near) <= 1)) {
                best_dist = dist;
                best = b;
            } else if (dist < best_dist) {
                best_dist = dist;
                best = b;
            }
        }
        if (best != 0)
            set_tank_target(game, planet, self, -best);
        return;
    }
    if (game.rng.draw(5, 0, 99) < 5) // (line 0x1351) ClearUnitScriptFlag
        u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) & 0xfffff6ffu);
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
        if (u.get<int32_t>(0x120) > 0) { // mines left
            const bool turret = (u.get<uint32_t>(0x188) & 0x4000000) != 0;
            const uint32_t w = (turret ? 0x6acda8 : 0x6accc8) + 2 * 16; // weapon 2
            // the roll, times the live members: passed to GrWar_PlaceMine, which ignores it
            if (!(u.get<uint32_t>(0x188) & 0x8000)) {
                game.rng.draw(2, m.at<int32_t>(w), m.at<int32_t>(w + 4));
                live_members(u);
            }
            const uint32_t kinds = u.get<uint32_t>(0x1d0);
            const int cx = u.get<int32_t>(0x1a0), cy = u.get<int32_t>(0x1a4), owner = u.get<int32_t>(0x194);
            if (kinds & 0x4000)
                place_mine(game, p, cx, cy, owner, 3000, 0x4000);
            if (kinds & 0x8000)
                place_mine(game, p, cx, cy, owner, 5000, 0x8000);
            if (kinds & 0x10000)
                place_mine(game, p, cx, cy, owner, 10000, 0x100);
            if (kinds & 0x20000)
                place_mine(game, p, cx, cy, owner, 20000, 2);
            // (the mine-laying sound when the colony view of the planet is up)
            u.set<int32_t>(0x120, u.get<int32_t>(0x120) - 1);
        }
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
        const int next = u.get<int32_t>(0x230);
        if (u.get<int32_t>(0x22c) == next) {
            u.set<int32_t>(0x230, 0);
            u.set<int32_t>(0x22c, 0);
            u.waypoints.clear(); // free
            u.set<int32_t>(0x234, 0);
        } else {
            // the next waypoint; a move order to it unless the group is out (bit 31)
            if (next < 0 || static_cast<std::size_t>(next) >= u.waypoints.size())
                engine_not_ported("GrWar_UpdateUnitGroup: a waypoint list the port does not hold (a loaded state)");
            const auto wp = u.waypoints[static_cast<std::size_t>(next)];
            u.set<int32_t>(0x230, next + 1);
            if (!(u.get<uint32_t>(0x188) & 0x80000000u))
                update_tank_position(u, wp[0], wp[1]);
        }
    }
    if ((u.get<uint32_t>(0x188) & 4) && !(u.get<uint32_t>(0x188) & 0x1000000))
        story_check_spy_caught(game, p, self);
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

// ApplyAreaDamageToUnits (0x408710)(planet, z, x, y, mult): every building whose
// centre (from its unrounded grid position, unlike the shots' aim) is within
// sqrt(5000) takes mult * 900 from attacker 10000; one destroyed is forgotten as a
// target (GrWar_ForgetGroupAsTarget only).
void apply_area_damage_to_units(Game& game, int planet, float z, float x, float y, int mult)
{
    auto& m = game.mem;
    const double w = m.at<float>(0x6aea8c), h = m.at<float>(0x6aea90); // g_PlanetWidth / g_PlanetHeight
    for (int k = 1; k <= g::Planet_BuildingSlotsUsed(m, planet); k++) {
        const BuildingRecord& r = building_at(game, planet, k);
        if (!r.raw[0])
            continue;
        float a = f32(d(r.get<float>(0xc)) / 2.0), c = f32(d(r.get<float>(0x10)) / 2.0);
        a = f32(d(a) / 99.0 * 100.0);
        c = f32(d(c) / 99.0 * 100.0);
        const float bx = f32(-(w * a / 99.0 - w / 2.0));
        const float by = f32(h * c / 99.0 - h / 2.0);
        const float dz = f32(d(z) - r.get<float>(0x14)), dx = f32(d(x) - bx), dy = f32(d(y) - by);
        if (!(f32(d(dy) * dy + d(dx) * dx + d(dz) * dz) < 5000.0f))
            continue;
        if (grwar_damage_target(game, planet, -k, mult * 900, kNone))
            grwar_forget_group_as_target(game, planet, -k);
    }
}

// An air strike's effect in GrWar_UpdateProjectiles' effect loop: a laser beam
// (kind 1) or a fighter's bomb (kind 2). It moves (three rand() for its trail, the
// screen's). Near the ground height it was given (+0x34; within 100 for a beam,
// truncated within 40 for a bomb) it blows up: every group (not a turret, not in its
// pod) within 60 (bomb: 50) on the map takes code * 20 (bomb: ftol(code * 1.5)) from
// the effect's attacker, and the buildings round it the area damage (bomb: code / 1500
// in three truncated steps). It is deleted within 40 of its aim point, so a beam can
// blow up on several steps on its way down.
void update_strike_effect(Game& game, int p, int idx)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(p);
    auto& list = ground(game, p).effects_d8;
    Object* o = &list.at(static_cast<std::size_t>(idx));
    const int kind = field<int32_t>(*o, 0x38);
    game.crt.skip(3);
    move_object(*o);
    const float z = field<float>(*o, 0x14), x = field<float>(*o, 0x18), y = field<float>(*o, 0x1c);
    const float dist = aim_distance(*o);
    const double below = d(static_cast<float>(field<int32_t>(*o, 0x34)));
    bool blast;
    if (kind == 1) {
        blast = std::fabs(d(z) - below) < 100.0;
    } else {
        const int32_t v = ftol_x87(d(z) - below);
        blast = static_cast<int32_t>(static_cast<uint32_t>(v ^ (v >> 31)) - static_cast<uint32_t>(v >> 31)) < 40;
    }
    if (blast) {
        game.crt.skip(kind == 1 ? 15 : 5); // the blast's three (bomb: one) effects
        for (int i = 0; i < m.at<int32_t>(b + 0x180); i++) {
            if (!used_at(game, p, i))
                continue;
            GroundUnit& u = unit_at(game, p, i);
            const uint32_t f = u.get<uint32_t>(0x188);
            if ((f & 2) || (f & 0x4000000))
                continue;
            const float dy = f32(d(u.get<float>(0x1d8)) - y), dx = f32(d(u.get<float>(0x1d4)) - x);
            if (!(f32(d(dx) * dx + d(dy) * dy) < (kind == 1 ? 3600.0f : 2500.0f)))
                continue;
            game.crt.skip(2); // the hit's effect and its sound, one of six
            o = &list.at(static_cast<std::size_t>(idx));
            const int code = field<int32_t>(*o, 0x30), attacker = field<int32_t>(*o, 0x40);
            const int damage = kind == 1 ? code * 20 : ftol_x87(static_cast<double>(code) * 1.5);
            if (grwar_damage_target(game, p, i, damage, attacker)) {
                grwar_remove_unit_group(game, p, i);
                grwar_forget_group_as_target(game, p, i);
            }
        }
        o = &list.at(static_cast<std::size_t>(idx));
        const int code = field<int32_t>(*o, 0x30);
        apply_area_damage_to_units(game, m.at<int32_t>(b + 0x18c), z, x, y, kind == 1 ? code : code / 30 / 10 / 5);
    }
    if (dist < 40.0f)
        list.at(static_cast<std::size_t>(idx)).clear();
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
        if (kind == 1 || kind == 2) {
            update_strike_effect(game, p, i);
            continue;
        }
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

// GrWar_RetreatUnit (0x420110), fastcall on the group: a group of a retreating side.
// On a cell away from the buildings (proximity grid 0, read one row up as the grid is
// built) it stops there and its pod takes off (+0x278: bits 0x1d cleared, 0x42 set;
// the code first writes 2 and then overwrites it). Near the buildings it is sent to
// the nearest free cell outside their 12 rings (Colony_FindTankSpot) and marked
// 0x80000000, once (again only after it has stopped moving: flag 0x400 clear).
void retreat_unit(Game& game, GroundUnit& u)
{
    auto& m = game.mem;
    if (u.get<uint32_t>(0x188) & 0x40000000)
        return;
    const int planet = u.get<int32_t>(0x280);
    if (!m.at<uint8_t>(0x76cac0 + static_cast<uint32_t>(planet) * 0xc0 + 0xb8)) // g_ColonyGround_ProximityGridAllocated
        colony_build_proximity_map(game, planet);
    const int x = u.get<int32_t>(0x1a0), y = u.get<int32_t>(0x1a4);
    const uint32_t f = u.get<uint32_t>(0x188);
    const auto& grid = game.proximity_grids.at(static_cast<std::size_t>(planet));
    const int k = y * 200 - 200 + x;
    if (k < 0)
        throw std::logic_error("GrWar_RetreatUnit: the proximity grid read before its start (row 0)");
    if (grid.at(static_cast<std::size_t>(k)) == 0) {
        if (f & 0x60000000)
            return;
        if (m.at<uint8_t>(0x99c582)) // g_IsNetworkGame
            throw std::logic_error("GrWar_RetreatUnit: a network game's retreat (the group changes owner): not ported");
        const uint32_t pod = u.get<uint32_t>(0x278);
        u.set<int32_t>(0x1b4, y);
        u.set<int32_t>(0x1b0, x);
        u.set<int32_t>(0x1b8, 0);
        u.set<int32_t>(0x1bc, -1);
        u.set<int32_t>(0x23c, kNone);
        u.set<uint32_t>(0x188, f & 0xfffff27du);
        u.set<uint32_t>(0x278, (pod & 0xffffffe2u) | 0x42);
        return;
    }
    if ((f & 0x80000000u) && (f & 0x400))
        return;
    int tx = 0, ty = 0;
    if (!colony_find_tank_spot(game, planet, tx, ty, x, y))
        throw std::logic_error("GrWar_RetreatUnit: no spot found (the original asserts and moves to stale stack words)");
    update_tank_position(u, tx, ty);
    u.set<uint32_t>(0x188, u.get<uint32_t>(0x188) | 0x80000000u);
}

// The five fighters of an air strike (+0x1f4), one step (in GrWar_UpdateProjectiles):
// each counts its bomb timer up and leaves a trail (three rand()). Up to age 95 it
// flies in, dropping a bomb (GrWar_SpawnFighterBomb, life 300, code 4000) every tenth
// step at the ground below where it will be: t = (height - z) / 2 / 3.333 steps ahead.
// Then it slows its climb (95..104), glides (105..144), turns back (145..154) and
// leaves at twice its climb (155..199). At age 200 the strike is over (+0x32c).
void update_strike_fighters(Game& game, int p)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(p);
    for (uint32_t k = 0; k < 5; k++) {
        const uint32_t f = b + 0x1f4 + k * 0x40;
        m.at<int32_t>(f + 0x34)++;
        game.crt.skip(3);
        float& z = m.at<float>(f);
        float& x = m.at<float>(f + 4);
        float& y = m.at<float>(f + 8);
        const float vz = m.at<float>(f + 0xc), vx = m.at<float>(f + 0x10), vy = m.at<float>(f + 0x14);
        int32_t& age = m.at<int32_t>(f + 0x24);
        const int a = age;
        float shown = vz;
        if (a < 95) {
            const float ahead = f32((d(m.at<float>(f + 0x28)) - z) / 2.0 / 3.333);
            if (m.at<int32_t>(f + 0x34) >= 10) {
                const int ground = ftol_x87(d(m.at<float>(f + 0x28)));
                const int ty = ftol_x87(d(ahead) * vy + y);
                const int tx = ftol_x87(d(ahead) * vx + x);
                spawn_fighter_bomb(game, p, z, x, y, ground, tx, ty, 300, 4000, ground);
                // (the bomb sound on the colony screen)
                m.at<int32_t>(f + 0x34) = 0;
            }
            age = a + 1;
            z = f32(d(vz) + z);
            x = f32(d(vx) + x);
            y = f32(d(y) + vy);
        } else if (a < 105) {
            age = a + 1;
            const float s = f32(1.0 - (d(static_cast<float>(a)) - 95.0) / 10.0);
            z = f32(d(s) * vz + z);
            x = f32(d(vx) + x);
            y = f32(d(y) + vy);
            shown = f32(d(s) * vz);
        } else if (a < 145) {
            age = a + 1;
            x = f32(d(vx) + x);
            y = f32(d(y) + vy);
            shown = 0.0f;
        } else if (a < 155) {
            age = a + 1;
            const float s = f32((d(static_cast<float>(a)) - 145.0) / 10.0);
            z = f32(d(z) - (d(vz) + vz) * s);
            x = f32(d(vx) + x);
            y = f32(d(y) + vy);
            shown = f32(-((d(vz) + vz) * s));
        } else if (a < 200) {
            age = a + 1;
            z = f32(d(z) - (d(vz) + vz));
            x = f32(d(vx) + x);
            y = f32(d(y) + vy);
            shown = f32(d(vz) * -2.0);
        }
        if (a < 200) {
            m.at<float>(f + 0x18) = shown;
            m.at<float>(f + 0x1c) = vx;
            m.at<float>(f + 0x20) = vy;
        }
        if (age >= 200)
            m.at<uint8_t>(b + 0x32c) = 0;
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
            if (m.at<uint8_t>(b + 0x89e + static_cast<uint32_t>(u.get<int32_t>(0x198)))) {
                retreat_unit(game, u); // its first owner's side retreats
                continue;
            }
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
    // the air strike's fighters, two steps per speed step
    for (int s = 0; m.at<uint8_t>(b + 0x32c) && s < mult * 2; s++)
        update_strike_fighters(game, p);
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
