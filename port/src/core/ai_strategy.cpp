// AI_UpdateEmpireStrategy (0x4ddd60) and its helpers. See ai_daily.h.
#include "core/ai.h"
#include "core/ai_daily.h"
#include "core/fleets.h"
#include "core/game.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace ig2 {

namespace {

template <class T> T& field(uint8_t* rec, int off) { return *reinterpret_cast<T*>(rec + off); }

uint32_t fbits(float f)
{
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}

int ftol(double v) { return static_cast<int>(v); } // the x87 value truncated toward zero

// Image addresses (per empire e unless said otherwise).
constexpr uint32_t kRelation = 0x9fc175;       // g_DiplomacyMatrix_RelationType: byte [(e*19 + other)*38] (1 war)
constexpr uint32_t kMainFleet = 0xa01590;      // g_AI_MainFleet: int [e]
constexpr uint32_t kMainPlanet = 0x9ff794;     // g_AI_MainPlanet: int [e]
constexpr uint32_t kHomeX = 0x9ff6e8, kHomeY = 0x9ff734; // g_AI_HomeX/Y: int [e]
constexpr uint32_t kMilitary = 0xa01628;       // g_AI_MilitaryStrategy: int [e], a countdown
constexpr uint32_t kEconomic = 0x9fbf74;       // g_AI_EconomicStrategy: int [e], a countdown
constexpr uint32_t kRedesign = 0xa01544;       // g_AI_RedesignTimer: int [e]
constexpr uint32_t kPlanetCount = 0x99c5d4;    // g_EmpirePlanetCount: int [e]
constexpr uint32_t kFortress = 0x99c10c;       // g_Planet_FortressStrength: int [p]
constexpr uint32_t kSectorGrid = 0xa01a2c;     // g_AI_SectorGrid: byte [(e*21 + x)*21 + y], 1 near, 2 known
constexpr uint32_t kCanFight = 0x6e12d0;       // g_AI_CanFightWars: byte [e]

struct Strategy {
    Game& game;
    Memory& m;
    explicit Strategy(Game& g) : game(g), m(g.mem) {}

    int empires() { return m.at<int32_t>(0x6d2cfc); }
    int majors() { return m.at<int32_t>(0x6d2cf8); }
    int max_planets() { return m.at<int32_t>(0x6d2cf4); }
    int fleet_count() { return m.at<int32_t>(0x993a58); }
    int stack_count() { return m.at<int32_t>(0x96df60); }
    int difficulty() { return m.at<int32_t>(0x712668); }
    bool network() { return m.at<uint8_t>(0x99c582) != 0; }
    bool active(int e) { return m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e)) != 0; }
    uint8_t controller(int e) { return m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(e)); }
    int32_t& E(uint32_t base, int e) { return m.at<int32_t>(base + static_cast<uint32_t>(e) * 4); }
    int main_fleet(int e) { return E(kMainFleet, e); }
    int planet_count(int e) { return E(kPlanetCount, e); }
    uint8_t& relation(int a, int b) { return m.at<uint8_t>(kRelation + static_cast<uint32_t>((a * 19 + b) * 38)); }

    uint32_t R(int p) { return 0x96f520 + static_cast<uint32_t>(p) * 0x188; }
    uint8_t owner(int p) { return m.at<uint8_t>(R(p) + 0x20); }
    float px(int p) { return m.at<float>(R(p) + 0x18); }
    float py(int p) { return m.at<float>(R(p) + 0x1c); }
    int32_t tank_strength(int p) { return m.at<int32_t>(R(p) + 0x5c); }
    int32_t fortress(int p) { return m.at<int32_t>(kFortress + static_cast<uint32_t>(p) * 4); }
    // Planet_CanChangeOwner (0x4b3220): owner <= 8 and the record's byte +0x187 clear.
    bool can_change_owner(int p) { return owner(p) <= 8 && m.at<uint8_t>(R(p) + 0x187) == 0; }
    uint8_t& grid(int e, int x, int y) { return m.at<uint8_t>(kSectorGrid + static_cast<uint32_t>((e * 21 + x) * 21 + y)); }

    uint8_t* F(int i) { return game.fleet(i); }
    float fx(int i) { return field<float>(F(i), 0x30); }
    float fy(int i) { return field<float>(F(i), 0x34); }
    int design_value(int e, int d) { return field<int32_t>(game.design(e, d), 0x44) - 0x12; }
    uint32_t stack(int s) { return 0x999fa0 + static_cast<uint32_t>(s) * 8; } // +0 holder short, +2 design short, +4 count

    void set_order_if_not_scripted(int fleet, int order, int kind, uint32_t t, uint32_t t2);
    int check_nearby_enemies(int fleet, float x, float y, float radius, float& dist, int& found);
    int pick_war_target(int e);
    float angle_between(int fleet, float ax, float ay, float bx, float by);
    float sensor_score(int own, int enemy, float x, float y);
    int evade_or_regroup(int fleet, int kind, int target);
    void transfer_units(int from, int to, int design, int count);
    void update(int e);
};

// Fleet_SetOrderIfNotScripted (0x51df30): Fleet_SetOrder unless the fleet has a story id.
void Strategy::set_order_if_not_scripted(int fleet, int order, int kind, uint32_t t, uint32_t t2)
{
    if (field<int16_t>(F(fleet), 0x16) == 0)
        fleet_set_order(game, fleet, order, kind, t, t2);
}

// CheckForNearbyEnemyFleets (0x4dc530)(fleet, x, y, radius, unused, &dist, &found).
int Strategy::check_nearby_enemies(int fleet, float x, float y, float radius, float& dist, int& found)
{
    static constexpr float kBySpeed[11] = {1.8f, 1.7f, 1.5f, 1.3f, 1.2f, 1.0f, 0.7f, 0.6f, 0.5f, 0.4f, 0.3f};
    const float factor = difficulty() >= 3 ? 0.9f : 0.7f;
    uint8_t* f = F(fleet);
    const int own = field<uint8_t>(f, 0x15);
    const float speed = field<float>(f, 0x38);
    const float hull = static_cast<float>(field<int32_t>(f, 0x6c)), fire = static_cast<float>(field<int32_t>(f, 0x60));
    const float power = static_cast<float>(static_cast<double>(hull) * fire);
    auto squared = [](double v) {
        const int i = ftol(v);
        return static_cast<float>(i * i);
    };
    float best = 0.0f;
    bool close = false;
    for (int i = 1; i <= fleet_count(); i++) {
        uint8_t* g = F(i);
        const uint8_t o = field<uint8_t>(g, 0x15);
        if (!field<uint8_t>(g, 0x19 + own) || o == 0xff || o == own || field<int16_t>(g, 0x16) != 0 || (field<uint8_t>(g, 0x52) & 1))
            continue;
        int k = ftol((static_cast<double>(speed) - field<float>(g, 0x38)) * 50.0 + 5.0 + 0.5);
        k = std::clamp(k, 0, 10);
        const float r = static_cast<float>(static_cast<double>(radius) * kBySpeed[k]);
        const int dx = ftol(static_cast<double>(field<float>(g, 0x30)) - x);
        const int dy = ftol(static_cast<double>(field<float>(g, 0x34)) - y);
        const float d2 = static_cast<float>(dy * dy + dx * dx);
        if (!(d2 < squared(r)))
            continue;
        const uint8_t rel = relation(own, o);
        if (rel > 3 || (rel != 1 && !(d2 < squared(static_cast<double>(r) / 2.0))))
            continue;
        const float enemy = static_cast<float>(static_cast<double>(static_cast<float>(field<int32_t>(g, 0x6c))) *
                                               static_cast<float>(field<int32_t>(g, 0x60)));
        if (!(enemy > best))
            continue;
        best = static_cast<float>(static_cast<double>(enemy) * factor);
        dist = static_cast<float>(std::sqrt(static_cast<double>(d2)));
        found = i;
        // Close: inside a quarter of the range, or nearer with the speed advantage small.
        const double ds = static_cast<double>(speed) - field<float>(g, 0x38);
        close = d2 < squared(r * 0.25) || (d2 < squared(r * 0.33) && ds <= 0.02) || (d2 < squared(r * 0.5) && ds <= 0.0) ||
                (d2 < squared(r * 0.6) && ds <= -0.02) || (d2 < squared(r * 0.7) && ds <= -0.04);
    }
    const int pc = planet_count(own);
    if (pc == 0)
        best = 0.0f;
    if (pc <= 1 && find_nearest_planet_to_fleet(game, fleet, 20.0f, true, false) <= 0)
        best = 0.0f;
    if (power < best)
        return close ? 3 : 2;
    return 0;
}

// AI_PickWarTarget (0x4dda10): with no war going on, the discovered major empire
// (active, able to fight) with the lowest attitude score whose main fleet the
// empire's main fleet outguns 4:1 and one of whose known planets it could take.
int Strategy::pick_war_target(int e)
{
    const float factor = difficulty() >= 3 ? 1.2f : 1.0f;
    float best = 1e8f;
    int result = 0;
    if (!m.at<uint8_t>(kCanFight + static_cast<uint32_t>(e)))
        return 0;
    auto wars_of = [&](int a) {
        int n = 0;
        for (int c = 1; c <= empires(); c++)
            if (c != a && relation(a, c) == 1)
                n++;
        return n;
    };
    if (wars_of(e) != 0)
        return 0;
    for (int t = 1; t <= majors(); t++) {
        if (t == e || !active(t) || !m.at<uint8_t>(kCanFight + static_cast<uint32_t>(t)) ||
            !m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(e * 19 + t))) // g_EmpireDiscoveryMatrix
            continue;
        if (!network() && t == m.at<int32_t>(0x6d2c68) && E(0xba1468, e) != 0) // g_Story_AvoidPlayerTargetCount
            continue;
        if (difficulty() <= 1 && controller(t) == 1 && wars_of(t) != 0)
            continue;
        const uint32_t rec = 0x9fc140 + static_cast<uint32_t>((e * 19 + t) * 38); // the diplomacy record of (e, t)
        int score = m.at<int16_t>(rec + 0x32) - m.at<int16_t>(rec + 0x1a) / 3; // attitude - grudge / 3
        const uint8_t rel = m.at<uint8_t>(rec + 0x35);
        if (rel == 2)
            score -= 500;
        if (rel == 4)
            score += 3000;
        if (rel == 5)
            score += 6000;
        if (controller(t) == 1 && wars_of(t) > 0)
            score += (3 - difficulty()) * 500;
        bool reachable = false;
        for (int p = 1; p <= max_planets(); p++) {
            if (owner(p) != t || m.at<int16_t>(R(p) + 0xd8 + static_cast<uint32_t>(e) * 2) <= 0)
                continue;
            const int str = ftol(static_cast<double>(static_cast<float>(tank_strength(p) + fortress(p))) * factor);
            if (field<int32_t>(F(main_fleet(e)), 0x68) >= str || planet_count(e) == 0)
                reachable = true;
        }
        if (static_cast<float>(score) < best && reachable &&
            field<int32_t>(F(main_fleet(e)), 0x60) > field<int32_t>(F(main_fleet(t)), 0x60) / 4) {
            result = t;
            best = static_cast<float>(score);
        }
    }
    return result;
}

// CalculateAngleBetweenVectors (0x4dca10)(fleet, a, b): the angle in degrees at
// the fleet between the points a and b (cosine clamped to +-0.99, pi as 3.1415);
// 0 when either point is within 0.001.
float Strategy::angle_between(int fleet, float ax, float ay, float bx, float by)
{
    const double x = fx(fleet), y = fy(fleet);
    const float v1x = static_cast<float>(ax - x), v1y = static_cast<float>(ay - y);
    const float v2x = static_cast<float>(bx - x), v2y = static_cast<float>(by - y);
    const float l1 = static_cast<float>(std::sqrt(static_cast<double>(v1y) * v1y + static_cast<double>(v1x) * v1x));
    const float l2 = static_cast<float>(std::sqrt(static_cast<double>(v2y) * v2y + static_cast<double>(v2x) * v2x));
    if (!(l1 > 0.001) || !(l2 > 0.001))
        return 0.0f;
    float c = static_cast<float>((static_cast<double>(v2y) * v1y + static_cast<double>(v2x) * v1x) / (static_cast<double>(l2) * l1));
    if (c < -0.99)
        c = -0.99f;
    if (c > 0.99)
        c = 0.99f;
    return static_cast<float>(std::acos(static_cast<double>(c)) * 180.0 / 3.1415);
}

// CalculateSensorScoreForPosition (0x4dcb60)(fleet, own, enemy, x, y): 10000 near
// the own planets (within a third of the own radar range), less farther out; plus
// a bonus growing with the distance to the enemy's nearest planet.
float Strategy::sensor_score(int own, int enemy, float x, float y)
{
    auto radar = [&](int e) {
        return static_cast<float>(static_cast<double>(m.at<float>(0x96f294 + static_cast<uint32_t>(e) * 32)) * // g_Empire_RadarRange
                                  m.at<float>(0x990a64 + static_cast<uint32_t>(e) * 4));                     // g_Empire_RadarFactor
    };
    auto nearest = [&](int e) {
        float best = 1e10f;
        for (int p = 1; p <= max_planets(); p++) {
            if (owner(p) != e)
                continue;
            const float dx = static_cast<float>(static_cast<double>(px(p)) - x);
            const float dy = static_cast<float>(static_cast<double>(py(p)) - y);
            const double d2 = static_cast<double>(dy) * dy + static_cast<double>(dx) * dx;
            if (!(d2 > best))
                best = static_cast<float>(d2);
        }
        return static_cast<float>(std::sqrt(static_cast<double>(best)));
    };
    const float own_r = radar(own), enemy_r = radar(enemy);
    const float d_own = nearest(own);
    const float third = static_cast<float>(static_cast<double>(own_r) / 3.0);
    float score = 10000.0f;
    if (!(d_own < third)) {
        if (d_own < own_r)
            score = static_cast<float>(10000.0 - (static_cast<double>(d_own) - third) * 6.0);
        else
            score = static_cast<float>(10000.0 - ((static_cast<double>(d_own) - own_r) * 10.0 + static_cast<double>(own_r) * 4.0));
    }
    const float d_enemy = nearest(enemy);
    const float t1 = static_cast<float>(static_cast<double>(enemy_r) * 5.0 / 4.0);
    if (d_enemy < t1)
        return static_cast<float>(static_cast<double>(d_enemy) * 16.0 + score);
    const float t2 = static_cast<float>(static_cast<double>(enemy_r) * 13.0 / 4.0);
    if (d_enemy < t2)
        return static_cast<float>((static_cast<double>(d_enemy) - t1) * 4.0 + static_cast<double>(enemy_r) * 20.0 + score);
    return static_cast<float>((static_cast<double>(d_enemy) - t2) * 0.5 + static_cast<double>(enemy_r) * 28.0 + score);
}

// AI_EvadeOrRegroupFleet (0x4dce10)(fleet, target kind, target): a fleet with a
// stronger enemy near (CheckForNearbyEnemyFleets within 20; 0 for a fleet within 20
// of its main fleet) moves away: the best of 16 points at distance 10, the own
// fleets near it (joining them), or its target. Without an enemy and with no target
// it joins the nearest own armed fleet within 20. Returns the threat (0, 2, 3; 1
// when it joined a fleet).
int Strategy::evade_or_regroup(int fleet, int kind, int target)
{
    uint8_t* f = F(fleet);
    if (field<int16_t>(f, 0x16) != 0)
        return 0;
    const int own = field<uint8_t>(f, 0x15);
    const uint8_t bit5 = (field<uint8_t>(f, 0x52) >> 5) & 1;
    float tx = 0.0f, ty = 0.0f;
    if (kind == 1) {
        tx = px(target);
        ty = py(target);
    } else if (kind == 2) {
        tx = fx(target);
        ty = fy(target);
    }
    float edist = 0.0f;
    int enemy = 0;
    int threat = check_nearby_enemies(fleet, fx(fleet), fy(fleet), 20.0f, edist, enemy);
    if (fleet != main_fleet(own)) {
        const int mf = main_fleet(own);
        const int dx = ftol(static_cast<double>(fx(fleet)) - fx(mf)), dy = ftol(static_cast<double>(fy(fleet)) - fy(mf));
        if (dy * dy + dx * dx < 400)
            threat = 0;
    }
    bool chased = false, idle = false;
    if (threat != 0) {
        uint8_t* en = F(enemy);
        const int16_t order = field<int16_t>(en, 0x40);
        chased = order == 2 && field<int16_t>(en, 0x42) == 2 && field<float>(en, 0x44) == static_cast<float>(fleet);
        idle = order == 0;
        if (kind == 1) {
            int dx = ftol(static_cast<double>(fx(fleet)) - tx), dy = ftol(static_cast<double>(fy(fleet)) - ty);
            const float a = static_cast<float>(std::sqrt(static_cast<double>(dy * dy + dx * dx)));
            dx = ftol(static_cast<double>(fx(enemy)) - tx);
            dy = ftol(static_cast<double>(fy(enemy)) - ty);
            const float b = static_cast<float>(std::sqrt(static_cast<double>(dy * dy + dx * dx)));
            if (!(a + 5.0 > b))
                return 0;
            if (!(a + 1.0 > b) && idle)
                return 0;
        }
    }
    if (threat == 3) {
        if (idle)
            threat = 2;
    } else if (threat == 0) {
        goto regroup;
    }
    {
        const float sx = fx(fleet), sy = fy(fleet);
        const float ex = fx(enemy), ey = fy(enemy);
        const int enemy_owner = field<uint8_t>(F(enemy), 0x15);
        // An escape direction: away from the enemy (at least 80 degrees; 90 only for
        // an idle enemy and a target; 100 when the enemy chases this fleet).
        auto allowed = [&](float a) {
            if (a < 80.0f)
                return false;
            if (a < 90.0f && (!idle || target <= 0))
                return false;
            if (a < 100.0f && chased)
                return false;
            return true;
        };
        // The point's score: towards the target (10000 - the angle to it) for a weak
        // escape, else the sensor score; false when the point does not count.
        auto score = [&](float a, float qx, float qy, float& s) {
            bool via_target;
            if (a < 140.0f) {
                if (threat != 2)
                    return false;
                via_target = true;
            } else {
                via_target = threat == 2;
            }
            if (via_target && kind > 0)
                s = static_cast<float>(10000.0 - angle_between(fleet, tx, ty, qx, qy));
            else
                s = sensor_score(own, enemy_owner, qx, qy);
            return true;
        };
        const double div = threat == 2 ? 8.0 : 4.0;
        float best = -1e6f, bestx = 0.0f, besty = 0.0f;
        float ang = 0.0f;
        double angd = 0.0;
        do {
            const float qx = static_cast<float>(std::cos(angd) * 10.0 + sx);
            const float qy = static_cast<float>(std::sin(angd) * 10.0 + sy);
            const float a = angle_between(fleet, ex, ey, qx, qy);
            float s;
            if (allowed(a) && score(a, qx, qy, s)) {
                const float t = static_cast<float>(static_cast<double>(a) / div + s);
                if (t > best) {
                    best = t;
                    bestx = qx;
                    besty = qy;
                }
            }
            ang = static_cast<float>(static_cast<double>(ang) + 0.3926875);
            angd = ang;
        } while (angd < 6.283);
        // Own fleets near (within 5, or 50 for the main fleet; 3 when weak with a target).
        int best_fleet = 0;
        const float quarter = static_cast<float>(static_cast<double>(static_cast<float>(field<int32_t>(f, 0x6c))) *
                                                 static_cast<float>(field<int32_t>(f, 0x60)) / 4.0);
        for (int i = 1; i <= fleet_count(); i++) {
            uint8_t* g = F(i);
            if (field<uint8_t>(g, 0x15) != own || ((field<uint8_t>(g, 0x52) & 1) && !network()))
                continue;
            const int mf = main_fleet(own);
            if (i == mf || (field<uint8_t>(g, 0x52) & 8) || field<int16_t>(g, 0x16) != 0)
                continue;
            const float gx = field<float>(g, 0x30), gy = field<float>(g, 0x34);
            const int dx = ftol(static_cast<double>(fx(fleet)) - gx), dy = ftol(static_cast<double>(fy(fleet)) - gy);
            const float d2 = static_cast<float>(dy * dy + dx * dx);
            if (fleet != mf && !(d2 < 25.0f))
                continue;
            if (!(d2 < 2500.0f) || (threat == 2 && kind != 0 && !(d2 < 9.0f)))
                continue;
            const float a = angle_between(fleet, ex, ey, gx, gy);
            float s;
            if (!allowed(a) || !score(a, gx, gy, s))
                continue;
            s = static_cast<float>(static_cast<double>(s) + 5.0);
            if (d2 < 225.0f)
                s = static_cast<float>(static_cast<double>(s) + 5.0);
            if (d2 < 64.0f)
                s = static_cast<float>(static_cast<double>(s) + 5.0);
            g = F(i);
            const double pw = static_cast<double>(static_cast<float>(field<int32_t>(g, 0x6c))) * static_cast<float>(field<int32_t>(g, 0x60));
            if (!(pw < quarter))
                s = static_cast<float>(static_cast<double>(s) + 10.0);
            const float t = static_cast<float>(static_cast<double>(a) / div + s);
            if (t > best) {
                best_fleet = i;
                best = t;
                bestx = gx;
                besty = gy;
            }
        }
        // The target itself (1000 more).
        bool to_target = false;
        if (kind > 0) {
            const float a = angle_between(fleet, ex, ey, tx, ty);
            float s;
            if (allowed(a) && score(a, tx, ty, s)) {
                float t = static_cast<float>(static_cast<double>(a) / div + s);
                t = static_cast<float>(static_cast<double>(t) + 1000.0);
                if (t > best) {
                    to_target = true;
                    bestx = tx;
                    besty = ty;
                }
            }
        }
        f = F(fleet);
        if ((field<uint8_t>(f, 0x52) & 8) && field<int16_t>(f, 0x40) == 1 && field<int16_t>(f, 0x42) == 1)
            E(0xa015dc, own) = ftol(field<float>(f, 0x44)); // g_AI_ColonizeSkipPlanet
        if (difficulty() <= 3 && m.at<int32_t>(0x993a14) % (difficulty() * 9) == 0) { // g_Game_Clock
            set_order_if_not_scripted(fleet, 0, 0, 0, 0);
            return 0;
        }
        if (to_target)
            return 0;
        if (best_fleet > 0) {
            set_order_if_not_scripted(fleet, 1, 2, fbits(static_cast<float>(best_fleet)), 0);
            set_order_if_not_scripted(best_fleet, 1, 2, fbits(static_cast<float>(fleet)), 0);
            field<uint8_t>(F(best_fleet), 0x52) |= 0x20;
        } else {
            set_order_if_not_scripted(fleet, 1, 0, fbits(bestx), fbits(besty));
        }
        f = F(fleet);
        const uint8_t v = static_cast<uint8_t>((field<uint8_t>(f, 0x52) & 0xdf) | (bit5 << 5));
        field<uint8_t>(f, 0x52) = v;
        if (field<int16_t>(f, 0x4e) + field<int16_t>(f, 0x4c) == field<int32_t>(f, 0x54))
            field<uint8_t>(f, 0x52) = v & 0xdf;
        uint8_t* b = F(best_fleet); // fleet record 0 when none
        if (field<int16_t>(b, 0x4e) + field<int16_t>(b, 0x4c) == field<int32_t>(b, 0x54))
            field<uint8_t>(b, 0x52) &= 0xdf;
        if (threat != 0)
            return threat;
    }
regroup:
    f = F(fleet);
    if (kind != 0 || (field<uint8_t>(f, 0x52) & 8))
        return threat;
    {
        int best = 0;
        float best_d = 400.0f;
        for (int i = 1; i <= fleet_count(); i++) {
            uint8_t* g = F(i);
            if (field<uint8_t>(g, 0x15) != own || i == fleet || field<int32_t>(g, 0x60) <= 0 || field<int16_t>(g, 0x16) != 0 ||
                (field<uint8_t>(g, 0x52) & 8) || i == main_fleet(own))
                continue;
            const int dx = ftol(static_cast<double>(field<float>(g, 0x30)) - fx(fleet));
            const int dy = ftol(static_cast<double>(field<float>(g, 0x34)) - fy(fleet));
            const float d2 = static_cast<float>(dy * dy + dx * dx);
            if (d2 < best_d) {
                best = i;
                best_d = d2;
            }
        }
        if (best > 0) {
            set_order_if_not_scripted(fleet, 1, 2, fbits(static_cast<float>(best)), 0);
            set_order_if_not_scripted(best, 1, 2, fbits(static_cast<float>(fleet)), 0);
            f = F(fleet);
            field<uint8_t>(f, 0x52) = static_cast<uint8_t>((field<uint8_t>(f, 0x52) & 0xdf) | (bit5 << 5));
            uint8_t* b = F(best);
            field<uint8_t>(b, 0x52) |= 0x20;
            if (field<int16_t>(b, 0x4e) + field<int16_t>(b, 0x4c) == field<int32_t>(b, 0x54))
                field<uint8_t>(b, 0x52) &= 0xdf;
            return 1;
        }
    }
    return threat;
}

// TransferUnitsBetweenFleets (0x51ea20)(from, to, design, count): tanks between
// fleets and planets (planet p as -p).
void Strategy::transfer_units(int from, int to, int design, int count)
{
    (void)design;
    (void)count;
    if (from < 0 || to < 0)
        throw std::logic_error("TransferUnitsBetweenFleets: tanks to or from a planet are not ported yet");
    throw std::logic_error("TransferUnitsBetweenFleets: not ported yet");
}

// AI_UpdateEmpireStrategy (0x4ddd60)(e).
void Strategy::update(int e)
{
    std::array<int32_t, 201> best_value{}, best_design{}, best_count{}; // per planet: the strongest tank stack
    int max_value = 0, weakest = 1000, weakest_design = 0, weakest_count = 0, own_tanks = 0;

    // The two strongest major empires; the campaign may protect the Solarians (1)
    // and the Krahen (5) unless they are among them or played by a human.
    int s1 = 0, s2 = 0;
    auto strength = [&](int c) { return m.at<float>(0x99c588 + static_cast<uint32_t>(c) * 4); }; // g_EmpireMilitaryStrength
    for (int c = 1; c <= majors(); c++)
        if (active(c) && (s1 == 0 || !(strength(c) <= strength(s1))))
            s1 = c;
    for (int c = 1; c <= majors(); c++)
        if (active(c) && c != s1 && (s2 == 0 || !(strength(c) <= strength(s2))))
            s2 = c;
    bool protect_sol = false, protect_kra = false;
    if (!network()) {
        const bool sol = m.at<int32_t>(0xba1450) != 0, kra = m.at<int32_t>(0xba1454) != 0; // g_Campaign_ProtectSolarians/Krahen
        if (sol && kra) {
            protect_sol = s1 != 1 && s2 != 1 && controller(1) != 1;
            protect_kra = s1 != 5 && s2 != 5 && controller(5) != 1;
        } else if (sol) {
            protect_sol = s1 != 1 && controller(1) != 1;
        } else if (kra) {
            protect_kra = s1 != 5 && controller(5) != 1;
        }
    }

    int32_t& military = E(kMilitary, e);
    if (military > 0)
        military--;
    if (E(kEconomic, e) > 0)
        E(kEconomic, e)--;
    if (E(kRedesign, e) > 0 && --E(kRedesign, e) == 0)
        process_ai_agents(game, e, true);

    if (military <= 0) {
        // The tank stacks: per own planet the strongest design (value +0x44 - 18), and
        // the main fleet's weakest one.
        for (int s = 1; s <= stack_count(); s++) {
            const int16_t d = m.at<int16_t>(stack(s) + 2);
            const int32_t n = m.at<int32_t>(stack(s) + 4);
            if (d == 0x7fff || n <= 0)
                continue;
            const int16_t holder = m.at<int16_t>(stack(s));
            if (holder < 0) {
                const int p = -holder;
                if (owner(p) == e) {
                    const int v = design_value(e, d);
                    if (v > best_value[static_cast<std::size_t>(p)]) {
                        best_design[static_cast<std::size_t>(p)] = d;
                        best_value[static_cast<std::size_t>(p)] = v;
                        best_count[static_cast<std::size_t>(p)] = n;
                        max_value = std::max(max_value, v);
                    }
                    own_tanks += n;
                }
            }
            if (holder == main_fleet(e)) {
                const int v = design_value(e, d);
                if (v > 0 && v < weakest) {
                    weakest = v;
                    weakest_design = d;
                    weakest_count = n;
                }
            }
        }
        // The main fleet takes the best tanks of the nearest own planet (within 20),
        // leaving its weakest ones there when it is full.
        const int mf = main_fleet(e);
        uint8_t* M = F(mf);
        if (field<int32_t>(M, 0x78) > field<int32_t>(M, 0x5c) || max_value > weakest) {
            const int p = find_nearest_planet_to_fleet(game, mf, 20.0f, true, true);
            M = F(main_fleet(e));
            const auto P = static_cast<std::size_t>(p);
            if ((field<int32_t>(M, 0x78) > field<int32_t>(M, 0x5c) || best_value[P] > weakest) && p > 0 && best_value[P] > 0 &&
                m.at<int32_t>(R(p) + 0x58) > 0) { // g_Planet_TankCount
                int room = field<int32_t>(M, 0x78) - field<int32_t>(M, 0x5c);
                if (weakest < 1000 && best_value[P] > weakest && room < best_count[P]) {
                    const int n = std::min(best_count[P] - room, weakest_count);
                    if (n > 0)
                        transfer_units(main_fleet(e), -p, weakest_design, n);
                    M = F(main_fleet(e));
                    room = field<int32_t>(M, 0x78) - field<int32_t>(M, 0x5c);
                    own_tanks -= n;
                }
                const int n = std::min(best_count[P], room);
                if (n > 0)
                    transfer_units(-p, main_fleet(e), best_design[P], n);
            }
        }
    }

    // Wars with empires that are gone end.
    for (int c = 1; c <= empires(); c++)
        if (c != e && relation(e, c) == 1 && !active(c)) {
            relation(e, c) = 0;
            relation(c, e) = 0;
        }

    // Without a war: perhaps declare one (1 in 720 a day; always without planets;
    // at difficulty 4 another 1 in 720 against a human).
    if (!(m.at<int32_t>(0xba1448) != 0 && !network())) { // g_DiplomacyProcessingActive
        int wars = 0;
        for (int c = 1; c <= empires(); c++)
            if (c != e && relation(e, c) == 1)
                wars++;
        if (wars == 0) {
            const int t = pick_war_target(e);
            if (t > 0 && m.at<int32_t>(0x99045c + static_cast<uint32_t>(e * 19 + t) * 4) < 0) { // g_Diplomacy_PeaceDaysLeft
                bool declare = game.rng.draw(10, 1, 720) == 1 || planet_count(e) == 0;
                if (!declare && difficulty() == 4 && controller(t) == 1)
                    declare = game.rng.draw(10, 1, 720) == 1;
                if (declare)
                    throw std::logic_error("Diplomacy_SendWarDeclaration: not ported yet");
            }
        }
    }

    // The attack: an enemy fleet near enough (mode 2) or an enemy planet (mode 1).
    int mode = 0, target = 0;
    bool seen_war_planet = false; // [esp+0x17]
    const int year = m.at<int32_t>(0x990458), month = m.at<int32_t>(0x993284);
    if (m.at<uint8_t>(kCanFight + static_cast<uint32_t>(e)) && main_fleet(e) > 0 && !(year == 2327 && month == 3)) {
        uint8_t* M = F(main_fleet(e));
        static constexpr float kReach[11] = {10, 10, 10, 10, 10, 20, 30, 35, 40, 45, 50};
        static constexpr float kReachArmed[11] = {30, 30, 30, 30, 30, 100, 130, 160, 200, 1000, 1000};
        float best = 1e10f;
        bool cautious = false; // [esp+0x4b]
        if (planet_count(e) > 0)
            for (int i = 1; i <= fleet_count(); i++) {
                uint8_t* g = F(i);
                const uint8_t o = field<uint8_t>(g, 0x15);
                if (o == 0xff || field<int16_t>(g, 0x16) != 0 || relation(e, o) != 1 || !field<uint8_t>(g, 0x19 + e))
                    continue;
                const int mfire = field<int32_t>(M, 0x60), gfire = field<int32_t>(g, 0x60);
                if (mfire <= gfire)
                    continue;
                if (!(field<int32_t>(F(main_fleet(o)), 0x60) > mfire / 8) && !(field<int32_t>(g, 0x68) > 0))
                    continue;
                const int dx = ftol(static_cast<double>(field<float>(M, 0x30)) - field<float>(g, 0x30));
                const int dy = ftol(static_cast<double>(field<float>(M, 0x34)) - field<float>(g, 0x34));
                float d = static_cast<float>(std::sqrt(static_cast<double>(dy * dy + dx * dx)));
                if (E(kEconomic, e) <= 0)
                    d = static_cast<float>(static_cast<double>(d) / 3.0);
                int k = ftol((static_cast<double>(field<float>(M, 0x38)) - field<float>(g, 0x38)) * 50.0 + 5.0 + 0.5);
                k = std::clamp(k, 0, 10);
                const int armed = field<int32_t>(g, 0x68);
                float w = armed > 0 ? kReachArmed[k] : kReach[k];
                const int pt = ftol(field<float>(g, 0x44));
                bool attacking_us = false;
                if (field<int16_t>(g, 0x40) == 2 && field<int16_t>(g, 0x42) == 1 && owner(pt) == e &&
                    static_cast<double>(armed) * 1.3 > static_cast<double>(fortress(pt) + tank_strength(pt))) {
                    w = w + w;
                    attacking_us = true;
                }
                if (!(d <= w))
                    continue;
                const int s = mfire / (gfire + 1) + 3;
                float t = static_cast<float>(static_cast<double>(static_cast<float>(s)) * d);
                t = static_cast<float>(static_cast<double>(t) / static_cast<float>(k + 2));
                if (attacking_us)
                    t = static_cast<float>(static_cast<double>(t) / 3.0);
                if (t < best) {
                    mode = 2;
                    target = i;
                    best = t;
                    cautious = k >= 6 && (!(static_cast<double>(w) / 2.0 < d) || mfire < 2 * gfire) &&
                               static_cast<double>(gfire) * 1.3 < static_cast<double>(mfire);
                }
            }
        const int fleet_mode = mode;
        bool strong_enough = false; // [esp+0x63]
        const float factor = difficulty() >= 3 ? 1.2f : 1.0f;
        best = 1e10f;
        for (int p = 1; p <= max_planets(); p++) {
            const uint8_t o = owner(p);
            if ((protect_sol && o == 1) || (protect_kra && o == 5) || o == 0)
                continue;
            if (m.at<int16_t>(R(p) + 0xd8 + static_cast<uint32_t>(e) * 2) <= 0 || relation(e, o) != 1)
                continue;
            if (!can_change_owner(p) || o == e)
                continue;
            seen_war_planet = true;
            const int str = ftol(static_cast<double>(static_cast<float>(tank_strength(p) + fortress(p))) * factor);
            M = F(main_fleet(e));
            if (E(kEconomic, e) > 0 || field<int32_t>(M, 0x5c) < 1 || field<int32_t>(M, 0x68) <= 0)
                continue;
            float unused_d;
            int unused_f;
            if (check_nearby_enemies(main_fleet(e), px(p), py(p), 10.0f, unused_d, unused_f) != 0 && planet_count(e) != 0)
                continue;
            M = F(main_fleet(e));
            const int armed = field<int32_t>(M, 0x68);
            if (armed < str && planet_count(e) != 0)
                continue;
            const float hdx = static_cast<float>(static_cast<double>(px(p)) - static_cast<float>(E(kHomeX, e)));
            const float hdy = static_cast<float>(static_cast<double>(py(p)) - static_cast<float>(E(kHomeY, e)));
            const float home = static_cast<float>(std::sqrt(static_cast<double>(hdx) * hdx + static_cast<double>(hdy) * hdy) + 100.0);
            const float mdx = static_cast<float>(static_cast<double>(px(p)) - field<float>(M, 0x30));
            const float mdy = static_cast<float>(static_cast<double>(py(p)) - field<float>(M, 0x34));
            float s = static_cast<float>((std::sqrt(static_cast<double>(mdy) * mdy + static_cast<double>(mdx) * mdx) + 50.0) * home);
            s = static_cast<float>(static_cast<double>(s) / static_cast<float>(m.at<int32_t>(R(p) + 0x28) + 30000));
            s = static_cast<float>(static_cast<double>(s) /
                                   static_cast<float>(m.at<int32_t>(R(p) + 0x74) + m.at<int32_t>(R(p) + 0x70) + 5000));
            s = static_cast<float>(static_cast<double>(static_cast<float>(armed + 5 * str)) * s);
            const double armed_d = armed, limit = static_cast<double>(str) * 1.5;
            if (armed_d < limit)
                s = static_cast<float>(static_cast<double>(s) * 10.0);
            if (!(static_cast<double>(str) + str > armed_d))
                strong_enough = true;
            else
                s = static_cast<float>(static_cast<double>(s) * 10.0);
            if (s < best && !(fleet_mode != 0 && (cautious || armed_d < limit) && planet_count(e) != 0)) {
                mode = 1;
                target = p;
                best = s;
            }
        }
        if (!strong_enough && E(kEconomic, e) <= 0) {
            M = F(main_fleet(e));
            const int cap = field<int32_t>(M, 0x78), n = field<int32_t>(M, 0x5c);
            if (mode == 1 && seen_war_planet && cap > n && own_tanks * 4 > n && (cap - n) * 4 > n) {
                E(kEconomic, e) = 300;
                mode = 0;
            }
        }
        if (E(kEconomic, e) > 0) {
            M = F(main_fleet(e));
            if (!(field<int32_t>(M, 0x78) > field<int32_t>(M, 0x5c) && own_tanks > 0 && seen_war_planet))
                E(kEconomic, e) = 0;
        }
    }

    // The main fleet evades or regroups, the other fleets too or join it.
    uint8_t res = 0;
    if (main_fleet(e) > 0 && field<uint8_t>(F(main_fleet(e)), 0x15) == e) {
        res = static_cast<uint8_t>(evade_or_regroup(main_fleet(e), mode, target));
        for (int i = 1; i <= fleet_count(); i++) {
            uint8_t* g = F(i);
            if (field<uint8_t>(g, 0x15) != e || field<int16_t>(g, 0x16) != 0 || i == main_fleet(e))
                continue;
            const uint8_t r = static_cast<uint8_t>(evade_or_regroup(i, field<int16_t>(g, 0x42), ftol(field<float>(g, 0x44))));
            if (r == 1 || r == 2 || r == 3)
                continue;
            g = F(i);
            const uint8_t fl = field<uint8_t>(g, 0x52);
            if ((fl & 0x18) || ((fl & 0x20) && field<int16_t>(g, 0x40) != 0))
                continue;
            set_order_if_not_scripted(i, 1, 2, fbits(static_cast<float>(main_fleet(e))), 0);
            g = F(i);
            field<uint8_t>(g, 0x52) |= 0x20;
            if (field<int16_t>(g, 0x4e) + field<int16_t>(g, 0x4c) == field<int32_t>(g, 0x54))
                field<uint8_t>(g, 0x52) &= 0xdf;
        }
    }
    if (mode > 0 && game.rng.draw(10, 1, difficulty() == 1 ? 50 : 1) != 1)
        mode = 0;

    const int mf = main_fleet(e);
    if (mf > 0 && res != 1 && res != 2 && res != 3) {
        if (mode > 0) {
            set_order_if_not_scripted(mf, 2, mode, fbits(static_cast<float>(target)), 0);
        } else if (field<int16_t>(F(mf), 0x40) == 0) {
            uint8_t* M = F(mf);
            if (field<int32_t>(M, 0x54) - field<int32_t>(M, 0x58) <= 0) {
                set_order_if_not_scripted(mf, 1, 1, fbits(static_cast<float>(E(kMainPlanet, e))), 0);
            } else {
                // Explore: the sector grid (30x30 cells from -300) marks the cells of
                // the own planets 2 and their neighbours within 2 cells 1; the main
                // fleet goes to the cell marked 1 nearest to it and to home.
                auto cell = [](float v) { return ftol((static_cast<double>(v) + 300.0) / 30.0 + 1.0); };
                for (int p = 1; p <= max_planets(); p++) {
                    if (owner(p) != e)
                        continue;
                    const int gx = cell(px(p)), gy = cell(py(p));
                    for (int dx = -1; dx <= 1; dx++)
                        for (int dy = -1; dy <= 1; dy++)
                            if (gx + dx >= 1 && gx + dx <= 20 && gy + dy >= 1 && gy + dy <= 20)
                                grid(e, gx + dx, gy + dy) = 2;
                    for (int dx = -2; dx <= 2; dx++)
                        for (int dy = -2; dy <= 2; dy++)
                            if (gx + dx >= 1 && gx + dx <= 20 && gy + dy >= 1 && gy + dy <= 20 && grid(e, gx + dx, gy + dy) == 0)
                                grid(e, gx + dx, gy + dy) = 1;
                }
                const int hx = (E(kHomeX, e) + 300) / 30 + 1, hy = (E(kHomeY, e) + 300) / 30 + 1;
                M = F(mf);
                const int fgx = cell(field<float>(M, 0x30)), fgy = cell(field<float>(M, 0x34));
                grid(e, fgx, fgy) = 2; // no bounds check
                int bcx = 0, bcy = 0;
                float bs = 9999999.0f;
                for (int cx = 1; cx <= 20; cx++)
                    for (int cy = 1; cy <= 20; cy++) {
                        if (grid(e, cx, cy) != 1)
                            continue;
                        const float a = static_cast<float>(hx - cx), b = static_cast<float>(hy - cy);
                        const float c = static_cast<float>(fgx - cx), d = static_cast<float>(fgy - cy);
                        const float s1 = static_cast<float>(std::sqrt(static_cast<double>(d) * d + static_cast<double>(c) * c));
                        const float s2 = static_cast<float>(std::sqrt(static_cast<double>(b) * b + static_cast<double>(a) * a));
                        const float sc = static_cast<float>(s2 + s1 / 3.0);
                        if (sc < bs) {
                            bs = sc;
                            bcx = cx;
                            bcy = cy;
                        }
                    }
                // With room for tanks: the own planet with the strongest tanks instead.
                bool ordered = false;
                M = F(mf);
                if (seen_war_planet && military <= 0 &&
                    (field<int32_t>(M, 0x78) > field<int32_t>(M, 0x5c) || max_value > weakest) &&
                    (bcx == 0 || game.rng.draw(10, 1, 1) == 1)) {
                    M = F(main_fleet(e));
                    const int mx = ftol(field<float>(M, 0x30)), my = ftol(field<float>(M, 0x34));
                    int bp = 0;
                    float bv = 0.0f;
                    for (int p = 1; p <= max_planets(); p++) {
                        const auto P = static_cast<std::size_t>(p);
                        if (owner(p) != e || !(field<int32_t>(M, 0x78) > field<int32_t>(M, 0x5c) || best_value[P] > weakest) ||
                            best_value[P] != max_value)
                            continue;
                        const float dx = static_cast<float>(static_cast<double>(px(p)) - static_cast<float>(mx));
                        const float dy = static_cast<float>(static_cast<double>(py(p)) - static_cast<float>(my));
                        const float d2 = static_cast<float>(static_cast<double>(dy) * dy + static_cast<double>(dx) * dx);
                        const float t = static_cast<float>(tank_strength(p));
                        const float v = static_cast<float>(static_cast<double>(t) * t / (static_cast<double>(d2) + 1.0));
                        if (v > bv) {
                            bp = p;
                            bv = v;
                        }
                    }
                    if (bp > 0) {
                        set_order_if_not_scripted(main_fleet(e), 1, 1, fbits(static_cast<float>(bp)), 0);
                        ordered = true;
                    }
                }
                if (!ordered) {
                    if (bcx > 0)
                        set_order_if_not_scripted(main_fleet(e), 1, 0, fbits(static_cast<float>((bcx * 3 - 33) * 10)),
                                                  fbits(static_cast<float>((bcy * 3 - 33) * 10)));
                    else
                        set_order_if_not_scripted(main_fleet(e), 1, 1, fbits(static_cast<float>(E(kMainPlanet, e))), 0);
                }
            }
        }
    }
    // Threatened (2, 3): the main fleet leaves its tanks on the nearest own planet
    // (within 30) and the military strategy waits 60 days.
    if (res == 2 || res == 3) {
        const int p = find_nearest_planet_to_fleet(game, main_fleet(e), 30.0f, true, true);
        if (p > 0) {
            while (field<int32_t>(F(main_fleet(e)), 0x5c) > 0) {
                int d = 0, n = 0;
                for (int s = 1; s <= stack_count(); s++) {
                    const int16_t sd = m.at<int16_t>(stack(s) + 2);
                    const int32_t sn = m.at<int32_t>(stack(s) + 4);
                    if (sd != 0x7fff && m.at<int16_t>(stack(s)) == main_fleet(e) && sn > 0 && design_value(e, sd) > 0) {
                        d = sd;
                        n = sn;
                    }
                }
                if (d <= 0)
                    throw std::logic_error("AI_UpdateEmpireStrategy: the original loops forever (main fleet tanks it cannot drop)");
                transfer_units(main_fleet(e), -p, d, n);
            }
            military = 60;
        }
    }
}

} // namespace

void ai_update_empire_strategy(Game& game, int empire)
{
    Strategy(game).update(empire);
}

int ai_evade_or_regroup_fleet(Game& game, int fleet, int kind, int target)
{
    return Strategy(game).evade_or_regroup(fleet, kind, target);
}

int ai_check_for_nearby_enemy_fleets(Game& game, int fleet, float x, float y, float radius, float& dist, int& found)
{
    return Strategy(game).check_nearby_enemies(fleet, x, y, radius, dist, found);
}

} // namespace ig2
