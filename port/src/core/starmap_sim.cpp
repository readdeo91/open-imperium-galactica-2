#include "core/notify.h"
#include "core/starmap_sim.h"
#include "core/story.h"

#include "core/ai_daily.h"
#include "core/battles.h"
#include "core/buildings.h"

#include "core/colony.h"
#include "core/designs.h"
#include "core/fleets.h"
#include "core/diplomacy.h"
#include "core/game.h"
#include "core/session.h"
#include "core/globals.h"
#include "core/grwar.h"
#include "core/planets.h"
#include "core/trade.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace ig2 {

// Planet_TryInfectWithVirus (routines.cpp, 0x524540): only a planet of the player; one
// with fewer people than (finished hospitals (type 6) + 1) * 2,500 is immune ("Immunis"
// under cheat mode). Otherwise stream 8 (inline) rolls 0..99 against
// (hospitals + 1) * 250,000 / people * 2 - 100: under it, no infection. Infected: the
// virus days rise to rand(8, 200..300) at least, info tag 100, g_StoryManager_HasVirus;
// a first infection triggers special event 0xe.
bool planet_try_infect_with_virus(Game& game, int p)
{
    auto& m = game.mem;
    const uint32_t rec = 0x96f520 + static_cast<uint32_t>(p) * 0x188;
    const int16_t days_before = m.at<int16_t>(rec + 0xb8); // g_Planet_VirusTime
    if (m.at<uint8_t>(rec + 0x20) != m.at<int32_t>(0x6d2c68))
        return false;
    int hospitals = 0;
    const int used = m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(p) * 4); // g_Planet_BuildingSlotsUsed
    for (int k = 1; k <= used; k++) {
        const BuildingRecord& r = game.buildings.at(static_cast<std::size_t>(p)).at(static_cast<std::size_t>(k));
        if (r.type() == 6 && r.get<int16_t>(8) == 0)
            hospitals++;
    }
    const int people = m.at<int32_t>(rec + 0x28); // g_Planet_Population
    if (people < (hospitals * 25 + 25) * 100)
        return false; // (the "Immunis" notice under cheat mode)
    const int chance = (hospitals * 25 + 25) * 10000 / people * 2 - 100;
    if (game.rng.draw(8, 0, 99) < chance) // (routines.cpp 0xe3a)
        return false;
    const int days = game.rng.draw(8, 200, 300); // (0xe3c)
    if (m.at<int16_t>(rec + 0xb8) < days)
        m.at<int16_t>(rec + 0xb8) = static_cast<int16_t>(days);
    bool has = false;
    for (int k = 1; k <= 5; k++)
        if (m.at<int16_t>(rec + 0x168 + static_cast<uint32_t>(k) * 2) == 100)
            has = true;
    if (!has)
        planet_add_info_tag(game, p, 100, true);
    m.at<int32_t>(0xba13c8) = 1; // g_StoryManager_HasVirus
    if (days_before == 0)
        story_trigger_special(game, 0xe, p);
    return true;
}

namespace {

constexpr uint32_t kPlanet = 0x96f540;     // planet record p at kPlanet + p*0x188 (+0 owner)
constexpr uint32_t kRangeByLevel = 0x96f290; // g_Empire_RadarRangeByLevel: float [e*8 + level]
constexpr uint32_t kRangeSqByLevel = 0x98fd64; // g_Empire_RadarRangeSqByLevel: float [e*8 + level]
constexpr uint32_t kFactor = 0x990a64;     // g_Empire_RadarFactor: float [e]
constexpr uint32_t kFactorSq = 0x9903bc;   // g_Empire_RadarFactorSq: float [e]
constexpr uint32_t kDiscovery = 0x96e78c;  // g_EmpireDiscoveryMatrix: byte [e*19 + other]

struct Sim {
    Game& game;
    Memory& m;
    explicit Sim(Game& g) : game(g), m(g.mem) {}

    int player() { return m.at<int32_t>(0x6d2c68); }
    int max_planets() { return m.at<int32_t>(0x6d2cf4); }
    int fleet_count() { return m.at<int32_t>(0x993a58); }
    bool network() { return m.at<uint8_t>(0x99c582) != 0; }
    int story_radar_fleet() { return m.at<int32_t>(0xba13c0); }
    uint32_t planet(int p) { return kPlanet + static_cast<uint32_t>(p) * 0x188; }
    uint8_t& owner(int p) { return m.at<uint8_t>(planet(p)); }
    float px(int p) { return m.at<float>(planet(p) - 8); }
    float py(int p) { return m.at<float>(planet(p) - 4); }
    uint8_t& radar(int p) { return m.at<uint8_t>(planet(p) + 0x4e); }
    uint8_t& alert(int p) { return m.at<uint8_t>(planet(p) + 0x9b); } // g_Planet_StoryRadarAlert
    int16_t& knowledge(int p, int e) { return m.at<int16_t>(planet(p) + 0xb8 + static_cast<uint32_t>(e) * 2); }
    uint8_t& discovered(int e, int other) { return m.at<uint8_t>(kDiscovery + static_cast<uint32_t>(e * 19 + other)); }
    float range_sq_by_level(int e, int level) { return m.at<float>(kRangeSqByLevel + static_cast<uint32_t>(e * 8 + level) * 4); }
    float radar_range(int e) { return m.at<float>(kRangeByLevel + static_cast<uint32_t>(e * 8 + 1) * 4); }
    float factor_sq(int e) { return m.at<float>(kFactorSq + static_cast<uint32_t>(e) * 4); }
    float cf(uint32_t a) { return m.at<float>(a); }   // a float constant of the image
    double cd(uint32_t a) { return m.at<double>(a); } // a double constant of the image

    // (x - x2)² + (y - y2)² as the original computes it: each difference stored as a
    // float, the squares and their sum at double precision, not stored.
    static double dist_sq(float x, float y, float x2, float y2)
    {
        const float dx = x - x2, dy = y - y2;
        return static_cast<double>(dy) * dy + static_cast<double>(dx) * dx;
    }

    // An empire sees another for the first time (the player: a story event and the
    // diplomacy screen's first meeting).
    void discover(int e, int other)
    {
        if (discovered(e, other))
            return;
        if (e == player()) {
            story_trigger_special(game, 0xb, e, other);
            if (e == player())
                diplomacy_on_empire_met(game, other, true);
        }
        discovered(e, other) = 1;
    }

    void radar_pass();
    void fleets_pass();
    bool move_fleet(int f);    // one fleet's movement and arrival; true: a battle began
    void terraformer_arrives(int f, int p, int fo);
    void trader_wander(int f);
    void on_unit_built(int planet, int fleet, int design, int count, int redirect, bool to_fleet, int kind, bool pack,
                       bool orbital, bool whole);
    void production_pass();
    void current_fleet_check();
};

void Sim::radar_pass()
{
    // planets without a radar building of their own that their owner knows of: level 1
    // when a radar (building 1) is built there, else 0
    for (uint32_t i = 0; i < 18; i++) {
        m.at<int32_t>(0x99c438 + i * 4) = 0; // g_EmpireTotalColonizers[1..18]
        m.at<int32_t>(0x990ab8 + i * 4) = 0; // g_EmpireTotalTerraformers[1..18]
    }
    const int maxp = max_planets();
    for (int p = 1; p <= maxp; p++) {
        if (radar(p) > 1)
            continue;
        bool built = false;
        if (owner(p) != 0 && knowledge(p, owner(p)) >= 0) {
            const int n = m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(p) * 4);
            const auto& list = game.buildings.at(static_cast<std::size_t>(p));
            for (int i = 1; i <= n && !built; i++)
                built = list.at(static_cast<std::size_t>(i)).raw[0] == 1 && list.at(static_cast<std::size_t>(i)).get<int16_t>(8) == 0;
        }
        radar(p) = built ? 1 : 0;
    }

    // fleets: reset radar and speed, count colonizers and terraformers, list the
    // radar bases (story fleets 1011, 1021, 1311)
    int bases = 0;
    for (int f = 1; f <= fleet_count(); f++) {
        uint8_t* F = game.fleet(f);
        if (F[0x15] == 0xff)
            continue;
        F[0x53] &= 0xef;
        field<int32_t>(F, 0x38) = 0;
        field<int32_t>(F, 0x7c) = 0;
        F[0x52] &= 0xfe;
        if (story_radar_fleet() == f && !(F[0x18] & 1))
            field<float>(F, 0x7c) = static_cast<float>(static_cast<double>(cf(0x6d3ae0)) / cf(0x67e4f8));
        if (!(F[0x52] & 8))
            m.at<int32_t>(0x99c434 + F[0x15] * 4u) += field<int16_t>(F, 0x4c);
        if (!(F[0x52] & 0x10))
            m.at<int32_t>(0x990ab4 + F[0x15] * 4u) += field<int16_t>(F, 0x4e);
        const int16_t id = field<int16_t>(F, 0x16);
        if (id == 0x3f3 || id == 0x3fd || id == 0x51f)
            m.at<int32_t>(0xaecb1c + static_cast<uint32_t>(bases++) * 4) = f; // g_Starmap_RadarBaseFleets
    }

    // each ship: the fleet's speed is its slowest ship's (or the override), its radar
    // radius the best ship radar (half the level's range times the owner's factor),
    // cloaked when any ship is
    const bool booster = m.at<int32_t>(0x9a3018) != 0; // g_Debug_SpeedBooster
    for (int u = 1; u <= m.at<int32_t>(0x990004); u++) {
        uint8_t* U = game.fleet_unit(u);
        const int16_t d = field<int16_t>(U, 2);
        if (d == 0x7fff)
            continue;
        uint8_t* F = game.fleet(field<int16_t>(U, 0));
        const int o = F[0x15];
        uint8_t* D = game.design(o, d);
        float speed = field<float>(D, 0x3c);
        if (!(speed > cf(0x67e320)) && field<int32_t>(D, 0x48) != 0x50)
            continue;
        if (field<int32_t>(D, 0x48) == 0x50)
            speed = static_cast<float>(static_cast<double>(speed) / cf(0x67e4f8));
        if (!(field<float>(F, 0x38) > cd(0x67f488)))
            field<float>(F, 0x38) = speed;
        float v;
        if (field<float>(F, 0x3c) > cf(0x67e320))
            v = field<float>(F, 0x3c);
        else
            v = field<float>(F, 0x38) < speed ? field<float>(F, 0x38) : speed;
        field<float>(F, 0x38) = v;
        if (!(F[0x18] & 1)) {
            const float r = static_cast<float>(static_cast<double>(m.at<float>(0x6d3ad8 + D[0x6a] * 4u)) / cf(0x67e318) *
                                               m.at<float>(kFactor + static_cast<uint32_t>(o) * 4));
            field<float>(F, 0x7c) = field<float>(F, 0x7c) > r ? field<float>(F, 0x7c) : r;
        } else {
            field<float>(F, 0x7c) = 0.0f;
        }
        const uint8_t cloak = ((F[0x53] & 0x10) || D[0x6b]) ? 1 : 0;
        F[0x53] = static_cast<uint8_t>(cloak << 4 | (F[0x53] & 0xef));
        if (booster)
            field<float>(F, 0x38) = static_cast<float>(static_cast<double>(v) * cf(0x67e3a0));
    }

    // a fleet far from its owner's (and allies') radar planets and the radar bases
    // loses radar: none beyond 3 ranges, fading from 2 to 3
    for (int f = 1; f <= fleet_count(); f++) {
        uint8_t* F = game.fleet(f);
        const int o = F[0x15];
        if (o == 0xff)
            continue;
        const float x = field<float>(F, 0x30), y = field<float>(F, 0x34);
        float best;
        if (m.at<int32_t>(0xba13e0) == 0 && f != story_radar_fleet()) { // g_EmpireSensorRange_OverrideFlag
            best = std::bit_cast<float>(0x60ad78ecu); // 1e20
            for (int p = 1; p <= max_planets(); p++) {
                const int po = owner(p);
                bool use = false;
                if (po == o || m.at<uint8_t>(0x9fc175 + static_cast<uint32_t>(po + o * 19) * 0x26) == 5)
                    use = radar(p) != 0;
                if (!use && p == m.at<int32_t>(0xba13e8)) // g_EmpireSensorRange_OverrideID
                    use = true;
                if (!use)
                    continue;
                const float d = static_cast<float>(dist_sq(x, y, px(p), py(p)));
                if (d < best)
                    best = d;
            }
        } else {
            best = 0.0f;
        }
        const float range = radar_range(o);
        const float range_sq = range_sq_by_level(o, 1);
        if (bases > 0) {
            // (the range is added, not squared: bases count as a little nearer)
            const double extra = static_cast<double>(range) * cd(0x67e308);
            for (int b = 0; b < bases; b++) {
                uint8_t* B = game.fleet(m.at<int32_t>(0xaecb1c + static_cast<uint32_t>(b) * 4));
                const float dx = x - field<float>(B, 0x30), dy = y - field<float>(B, 0x34);
                double s = static_cast<double>(dy) * dy;
                s = s + s;
                s = static_cast<double>(dx) * dx + s;
                const float d = static_cast<float>(s + extra);
                if (d < best)
                    best = d;
            }
        }
        const float s = static_cast<float>(static_cast<double>(range_sq) * factor_sq(o));
        if (static_cast<double>(s) * cf(0x67e4f8) < best) {
            if (static_cast<double>(s) * cf(0x67eec4) < best)
                field<float>(F, 0x7c) = 0.0f;
            else
                field<float>(F, 0x7c) = static_cast<float>(
                    (cd(0x67e3d8) - std::sqrt(static_cast<double>(best) / s)) * field<float>(F, 0x7c));
        }
    }

    // alliances: per empire itself and every empire it has an alliance (relation 5)
    // with, in empire order
    const int empires = m.at<int32_t>(0x6d2cfc);
    std::array<int, 20> allies_n{};
    std::array<std::array<int, 21>, 20> allies{};
    for (int e = 1; e <= empires; e++)
        for (int k = 1; k <= empires; k++)
            if (m.at<uint8_t>(0x9fc175 + static_cast<uint32_t>(e * 19 + k) * 0x26) == 5 || e == k)
                allies[e][++allies_n[e]] = k;

    // who sees each fleet: its owner, those whose radar planets (and their allies')
    // or fleets reach it, the player at level 2+ radar planets of any owner
    for (int f = 1; f <= fleet_count(); f++) {
        uint8_t* F = game.fleet(f);
        if (F[0x15] == 0xff)
            continue;
        if (!(field<float>(F, 0x38) > cf(0x67e320)))
            field<uint32_t>(F, 0x38) = 0x3d75c28f; // 0.06
        const float x = field<float>(F, 0x30), y = field<float>(F, 0x34);
        uint8_t old[19];
        std::memcpy(old, F + 0x19, 19);
        for (int e = 1; e <= m.at<int32_t>(0x6d2cfc); e++)
            F[0x19 + e] = 0;
        F[0x19 + F[0x15]] = 1;
        const int pl = player();
        for (int p = 1; p <= max_planets(); p++) {
            int o = owner(p);
            if (!network() && o == 0)
                o = pl;
            if (!radar(p))
                continue;
            float r = static_cast<float>(static_cast<double>(range_sq_by_level(o, radar(p))) * factor_sq(o));
            if ((F[0x53] & 0x10) && radar_range(o) < cf(0x6d3ae8)) // g_Starmap_SensorRangeBoost
                r = static_cast<float>(static_cast<double>(r) / cf(0x67e3f8));
            if (!(dist_sq(x, y, px(p), py(p)) < r))
                continue;
            const int n = allies_n[o] + 1;
            for (int j = 1; j <= n; j++) {
                if (j > allies_n[o] && network())
                    continue;
                int who = j < 21 ? allies[o][j] : 0;
                if (j == n)
                    who = pl;
                if (j > allies_n[o]) {
                    if (radar(p) <= 1)
                        continue;
                    if (!(static_cast<double>(range_sq_by_level(pl, radar(p))) * factor_sq(pl) > dist_sq(x, y, px(p), py(p))))
                        continue;
                }
                F[0x19 + who] = 1;
            }
        }
        for (int g = 1; g <= fleet_count(); g++) {
            uint8_t* G = game.fleet(g);
            const int og = G[0x15];
            if (og == 0xff || (G[0x52] & 0x20))
                continue;
            float r = static_cast<float>(static_cast<double>(field<float>(G, 0x7c)) * field<float>(G, 0x7c));
            if ((F[0x53] & 0x10) && radar_range(og) < cf(0x6d3ae8))
                r = static_cast<float>(static_cast<double>(r) / cf(0x67e3f8));
            if (!(dist_sq(x, y, field<float>(G, 0x30), field<float>(G, 0x34)) < r))
                continue;
            F[0x19 + og] = 1;
            if (g == story_radar_fleet())
                F[0x19 + pl] = 1;
        }
        if (story_radar_fleet() == f && !(F[0x18] & 1))
            F[0x19 + pl] = 1;
        for (int w = 0; w < m.at<int32_t>(0x990b14); w++) { // g_WormholeCount: the wormholes' fleets
            const uint32_t wb = 0x99c4c6 + static_cast<uint32_t>(w) * 0x1c;
            if (m.at<uint8_t>(wb - 2))
                game.fleet(m.at<int16_t>(wb))[0x19 + pl] = 1;
            if (m.at<uint8_t>(wb + 0xa))
                game.fleet(m.at<int16_t>(wb + 0xc))[0x19 + pl] = 1;
        }
        // a fleet coming for the player's planet or fleet comes into sight
        if (F[0x19 + pl] && !old[pl] && field<int16_t>(F, 0x40) == 2 && field<float>(F, 0x44) > cf(0x67e320)) {
            const int16_t kind = field<int16_t>(F, 0x42);
            const int t = static_cast<int>(field<float>(F, 0x44));
            const bool mine = (kind == 1 && owner(t) == pl) || (kind == 2 && game.fleet(t)[0x15] == pl);
            if (mine && F[0x15] > 0 && field<int16_t>(F, 0x16) != 0x1f88) {
                add_game_message(game, 0xe, mem_string(game, 0xb82300), false, false); // g_Message_FleetArrived (never written)
                set_game_speed(game, 1, false); // ResumeNormalGameSpeed (0x526080)
            }
        }
        for (int e = 1; e <= m.at<int32_t>(0x6d2cf8); e++) {
            if (!F[0x19 + e] || (old[e] && !(F[0x52] & 0x40)))
                continue;
            if ((F[0x52] & 0x40) && e == player()) {
                F[0x52] &= 0xbf;
                // Story_OnFleetInRadar (0x5dd5fd): g_StoryTrig_RadarFleet, g_StoryTrig_FleetInRadar
                m.at<int32_t>(0xba4258) = f;
                m.at<uint8_t>(0xba24b2) = 1;
                update_story_state(game, true);
            }
            discover(e, game.fleet(f)[0x15]);
        }
    }

    // what each planet's empire knows of the other planets and fleets
    for (int p1 = 1; p1 <= max_planets(); p1++) {
        const float x = px(p1), y = py(p1);
        for (int p2 = 1; p2 <= max_planets(); p2++) {
            const int lvl = radar(p2);
            if (!lvl)
                continue;
            int o = owner(p2);
            if (!network() && o == 0)
                o = player();
            if (!(knowledge(p1, o) == 0 || (o == player() && alert(p1)) || allies_n[o] > 1 || lvl > 1))
                continue;
            if (!(static_cast<double>(range_sq_by_level(o, lvl)) * factor_sq(o) > dist_sq(x, y, px(p2), py(p2))))
                continue;
            const int n = allies_n[o];
            for (int j = 1; j <= n + 1; j++) {
                if (j > n && network())
                    continue;
                int who = j < 21 ? allies[o][j] : 0;
                if (j == n + 1)
                    who = player();
                if (j > n) {
                    if (radar(p2) <= 1)
                        continue;
                    if (!(static_cast<double>(range_sq_by_level(player(), radar(p2))) * factor_sq(player()) >
                          dist_sq(x, y, px(p2), py(p2))))
                        continue;
                }
                if (knowledge(p1, who) != 0 && !(who == player() && alert(p1)))
                    continue;
                knowledge(p1, who) = 1;
                if (who == player() && alert(p1)) {
                    alert(p1) = 0;
                    // Story_OnPlanetInRadar (0x5dd6da): g_StoryTrig_RadarPlanet, g_StoryTrig_PlanetInRadar
                    m.at<int32_t>(0xb835e8) = p1;
                    m.at<uint8_t>(0xba24b3) = 1;
                    update_story_state(game, true);
                }
                if (who > 0 && owner(p1) > 0)
                    discover(who, owner(p1));
            }
        }
        for (int f = 1; f <= fleet_count(); f++) {
            uint8_t* F = game.fleet(f);
            const int o = F[0x15];
            if (o == 0xff || (F[0x52] & 0x20))
                continue;
            if (!(knowledge(p1, o) == 0 || (o == player() && alert(p1)) || story_radar_fleet() == f))
                continue;
            const float r = field<float>(F, 0x7c);
            if (!(static_cast<double>(r) * r > dist_sq(x, y, field<float>(F, 0x30), field<float>(F, 0x34))))
                continue;
            knowledge(p1, o) = 1;
            if ((m.at<uint8_t>(0xbc806c) || m.at<uint8_t>(0xbc8198)) && m.at<int32_t>(0xbca2b8) == 1) {
                // the tutorial's "explore a planet": the planet takes the name of string 2,4,6
                const std::string& name = game.text.get(2, 4, 6);
                std::memcpy(m.ptr(0x96f520 + static_cast<uint32_t>(p1) * 0x188, static_cast<uint32_t>(name.size() + 1)), name.c_str(), name.size() + 1);
                tutorial_signal_event(game, 1);
            }
            if (F[0x15] == player() && alert(p1)) {
                alert(p1) = 0;
                // Story_OnPlanetInRadar (0x5dd6da): g_StoryTrig_RadarPlanet, g_StoryTrig_PlanetInRadar
                m.at<int32_t>(0xb835e8) = p1;
                m.at<uint8_t>(0xba24b3) = 1;
                update_story_state(game, true);
            }
            if (F[0x15] > 0 && owner(p1) > 0)
                discover(F[0x15], owner(p1));
            if (story_radar_fleet() == f) {
                knowledge(p1, player()) = 1;
                if (owner(p1) > 0 && !discovered(player(), owner(p1))) {
                    story_trigger_special(game, 0xb, player(), owner(p1));
                    diplomacy_on_empire_met(game, owner(p1), true);
                    discovered(player(), owner(p1)) = 1;
                }
            }
        }
    }
}

// An idle trader (owner 9, story id 10000..10999) picks its next planet: weight
// (900 - distance) * trade agreement (2, else 1) * relation * 3, tripled when the
// candidate holds a working building of type 0x32 (a trade centre). (The count reads
// [esp+0x18] after the 8 bytes pushed for sqrt: the candidate, not the pick so far.)
void Sim::trader_wander(int f)
{
    uint8_t* F = game.fleet(f);
    const int here = find_nearest_planet_to_fleet(game, f, std::bit_cast<float>(0x49742400u), false, false);
    field<uint8_t>(F, 0x18) &= 0xfe;
    int best = 0;
    game.pick.reset();
    for (int p = 1; p <= max_planets(); p++) {
        const int o = owner(p);
        if (o < 1 || o > 8 || p == here)
            continue;
        int a = owner(here);
        if (a == 0)
            a = o;
        const uint32_t rel = 0x9fc174 + static_cast<uint32_t>(o + a * 19) * 0x26;
        int relation = m.at<uint8_t>(rel + 1);       // g_DiplomacyMatrix_RelationType
        int trade = (m.at<uint8_t>(rel) != 0) + 1;    // g_DiplomacyMatrix_TradeAgreement
        if (a > 8 || o > 8)
            relation = trade = 1;
        const float dx = field<float>(F, 0x30) - px(p), dy = field<float>(F, 0x34) - py(p);
        const float dist = static_cast<float>(std::sqrt(static_cast<double>(dy) * dy + static_cast<double>(dx) * dx));
        const int d = static_cast<int>(dist);
        const int mult = count_units_of_type_on_planet(game, p, 0x32, true) < 1 ? 1 : 3;
        if (game.pick.pick(game.rng, 14, (900 - d) * mult * trade * relation * 3))
            best = p;
    }
    if (best > 0)
        fleet_set_order(game, f, 1, 1, std::bit_cast<uint32_t>(static_cast<float>(best)), 0);
}

// OnUnitBuilt (0x5c1c50)(empire, planet, fleet, design, count, redirect, to_fleet,
// kind (design +0x16), pack (design +0x36), orbital (+0x37), -, whole): an orbital
// design joins the planet's orbit list; a unit not for a fleet goes to the planet
// (AddUnitToFleet with -planet); else to the nearest fleet, or (redirect, or no
// fleet) a new fleet for a ship (kind 1), sent to the redirect planet with fleet
// +0x52 bit 0x20. A pack design (+0x36) adds count * 5 units unless `whole`; ships
// (not kind 2) are added one by one. A fleet left without units is deleted.
void Sim::on_unit_built(int planet, int fleet, int design, int count, int redirect, bool to_fleet, int kind,
                        bool pack, bool orbital, bool whole)
{
    if (kind == -1)
        return;
    if (kind == 2 && to_fleet && field<int32_t>(game.fleet(fleet), 0x78) <= field<int32_t>(game.fleet(fleet), 0x5c))
        to_fleet = false;
    const uint32_t R = g::kPlanetRecords + static_cast<uint32_t>(planet) * g::kPlanetRecordSize;
    if (orbital) {
        int32_t& n = m.at<int32_t>(R + 0x114); // g_Planet_OrbitCount
        n++;
        m.at<int16_t>(R + 0xfe + static_cast<uint32_t>(n) * 2) = static_cast<int16_t>(design); // g_Planet_OrbitUnits
        return;
    }
    if (!to_fleet) {
        add_unit_to_fleet(game, -planet, design, count);
        return;
    }
    if (redirect > 0 || fleet == 0) {
        if (kind == 1)
            fleet = create_new_fleet(game, default_fleet_name(game), m.at<uint8_t>(R + 0x20), 0, m.at<float>(R + 0x18),
                                     m.at<float>(R + 0x1c), 0.0f); // g_DefaultFleetName
        if (fleet == 0)
            return;
    }
    if (fleet < 0)
        return;
    if (pack)
        add_unit_to_fleet(game, fleet, design, whole ? count : count * 5);
    else if (kind == 2)
        add_unit_to_fleet(game, fleet, design, count);
    else
        for (int i = 0; i < count; i++)
            fleet_add_one_unit(game, fleet, design);
    if (redirect > 0 && kind == 1) {
        fleet_set_order(game, fleet, 1, 1, std::bit_cast<uint32_t>(static_cast<float>(redirect)), 0);
        field<uint8_t>(game.fleet(fleet), 0x52) |= 0x20;
    }
    if (field<int32_t>(game.fleet(fleet), 0x54) == 0)
        fleet_delete(game, fleet);
}

// The planets' ship (k 0) and tank (k 1) production. Planet record (from the name):
// +0x64 ground war; per k: +0x70 rate, +0x78 four queued designs (short), +0x88 counts,
// +0x90 repeat flags, +0x98 bytes swapped along, +0xa0 work left, +0xa8 built of the
// first entry, +0xad bytes; +0xac, +0xb1 used by OnUnitBuilt.
void Sim::production_pass()
{
    for (uint32_t e = 1; e <= 18; e++)
        m.at<double>(0x9932e8 + e * 0x30) = 0.0; // g_Empire_MoneyLimits_1: production's spending this month
    const int speed = m.at<int32_t>(0x98ffc4);
    for (int p = 1; p <= max_planets(); p++) {
        const uint32_t R = g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize;
        const int e = m.at<uint8_t>(R + 0x20);
        const uint32_t ue = static_cast<uint32_t>(e);
        for (uint32_t k = 0; k < 2; k++) {
            auto slot = [&](uint32_t j) -> int16_t& { return m.at<int16_t>(R + 0x78 + k * 8 + j * 2); };
            auto b = [&](uint32_t off, uint32_t j) -> uint8_t& { return m.at<uint8_t>(R + off + k * 4 + j); };
            int32_t& work = m.at<int32_t>(R + 0xa0 + k * 4);
            if (slot(0) <= 0 || m.at<uint8_t>(R + 0x64))
                continue;
            uint8_t* D = game.design(e, slot(0));
            const int rate = m.at<int32_t>(R + 0x70 + k * 4);
            double a = static_cast<double>(rate * speed) * cd(0x67e688);
            const bool human = m.at<uint8_t>(0x992d34 + ue) == 1;
            if (!human)
                a = static_cast<double>(m.at<float>(0x6bd114 + static_cast<uint32_t>(m.at<int32_t>(0x712668)) * 4)) * a;
            if (network() && !human)
                a = a / cd(0x67e398);
            const double price = field<int32_t>(D, 0x24), cost = field<int32_t>(D, 0x20);
            const double pay = price * a / cost;
            const double cap = static_cast<double>(31 - m.at<int32_t>(0x993f08)) * static_cast<double>(rate) * cd(0x67e308);
            const double rem = work;
            const double use = cap < rem ? cap : rem;
            double& limit = m.at<double>(0x9932e8 + ue * 0x30);
            limit = use * price / cost + limit;
            if (!(get_empire_money(game, e, 1) < pay) || pay <= 0.0) {
                work = static_cast<int32_t>(static_cast<double>(work) - a);
                add_empire_money(game, e, 1, -pay);
            }
            if (work > 0)
                continue;
            int32_t& last = m.at<int32_t>(0x992948 + static_cast<uint32_t>(p - 1) * 4); // g_Planet_LastNearestFleet
            last = find_nearest_fleet_to_planet(game, p, 6.0f, true, true, k == 1, false, last);
            {
                const int fleet = last;
                const uint8_t* d = game.design(e, slot(0));
                int16_t kind;
                std::memcpy(&kind, d + 0x16, 2);
                const bool room = fleet >= 1 && field<int32_t>(game.fleet(fleet), 0x78) > field<int32_t>(game.fleet(fleet), 0x5c);
                const bool to_fleet = kind == 1 || (room && m.at<uint8_t>(R + 0xb1));
                const int redirect = d[0x37] ? 0 : m.at<uint8_t>(R + 0xac);
                on_unit_built(p, fleet, slot(0), 1, redirect, to_fleet, kind, d[0x36] != 0, d[0x37] != 0, false);
            }
            const int cur = m.at<int32_t>(0x982960); // g_CurrentPlanetID
            if (k == 0 && m.at<uint8_t>(0xb49fe0) && p == cur)
                m.at<uint8_t>(0xb7bb70) = 1; // g_Starmap_ShipModelRemove
            else if (k == 1 && m.at<uint8_t>(0xb0e258) && p == cur)
                m.at<uint8_t>(0xad3e90) = 1; // g_Starmap_TankModelRemove
            m.at<uint8_t>(R + 0xa8 + k)++;
            const uint8_t count0 = b(0x88, 0);
            if (m.at<uint8_t>(R + 0xa8 + k) < count0) {
                if (slot(0) > 0)
                    work = field<int32_t>(game.design(e, slot(0)), 0x20);
            } else {
                const int16_t d0 = slot(0);
                const uint8_t rep = b(0x90, 0), x0 = b(0xad, 0);
                auto shift = [&] {
                    for (uint32_t j = 0; j < 3; j++) {
                        slot(j) = slot(j + 1);
                        b(0x88, j) = b(0x89, j);
                        b(0x90, j) = b(0x91, j);
                        b(0xad, j) = b(0xae, j);
                        std::swap(b(0x98, j), b(0x99, j));
                    }
                };
                shift();
                m.at<uint8_t>(R + 0xa8 + k) = 0;
                slot(3) = 0;
                while (slot(0) > 0 && b(0x88, 0) == 0) {
                    shift();
                    slot(3) = 0;
                }
                if (rep) { // a repeated entry goes back to the end of the queue
                    uint32_t j = 3;
                    while (j > 0 && slot(j - 1) == 0)
                        j--;
                    slot(j) = d0;
                    b(0x88, j) = count0;
                    b(0x90, j) = rep;
                    b(0xad, j) = x0;
                    std::swap(b(0x98, j), b(0x98, 3));
                }
                if (slot(0) > 0)
                    work = field<int32_t>(game.design(e, slot(0)), 0x20);
            }
            if (slot(0) > 0 && m.at<uint8_t>(0x9965bc) && p == cur) { // g_Starmap_BuildPanelOpen
                if (k == 0) {
                    m.at<uint8_t>(0xad6b08) = 1;  // g_Starmap_ShipModelCreate
                    m.at<int32_t>(0xb80740) = 0;
                } else {
                    m.at<uint8_t>(0xb7bba8) = 1;  // g_Starmap_TankModelCreate
                    m.at<int32_t>(0xaecaf4) = 0;
                }
            }
        }
    }
}

// The fleet shown in the starmap's fleet view (g_Starmap_CurrentViewMode 2) is no
// longer visible: the player's first fleet without +0x18 bit 0, else the player's
// first fleet, else the first visible fleet, else the view goes back to mode 1.
void Sim::current_fleet_check()
{
    if (m.at<int32_t>(0x999f5c) != 2)
        return;
    int32_t& cur = m.at<int32_t>(0x990c24);
    uint8_t* C = game.fleet(cur);
    const uint8_t b53 = field<uint8_t>(C, 0x53);
    if (b53 & 4)
        return;
    const int pl = player();
    const int seer = m.at<int32_t>(0xba3400);
    if (field<uint8_t>(C, 0x15) != 0xff &&
        !((field<uint8_t>(C, 0x19 + static_cast<std::size_t>(pl)) == 0 || (field<uint8_t>(C, 0x18) & 1)) &&
          !m.at<uint8_t>(0x99c68c) && !(b53 & 1) && !seer))
        return;
    const int n = fleet_count();
    auto find = [&](auto ok) {
        for (cur = 1; cur <= n; cur++)
            if (ok(game.fleet(cur)))
                return true;
        return false;
    };
    const bool found = find([&](uint8_t* F) { return field<uint8_t>(F, 0x15) == pl && !(field<uint8_t>(F, 0x18) & 1); }) ||
                       find([&](uint8_t* F) { return field<uint8_t>(F, 0x15) == pl; }) ||
                       find([&](uint8_t* F) {
                           return field<uint8_t>(F, 0x15) != 0xff &&
                                  (field<uint8_t>(F, 0x19 + static_cast<std::size_t>(pl)) || (field<uint8_t>(F, 0x53) & 1) || seer);
                       });
    if (!found) // the current fleet is left past the count
        m.at<int32_t>(0x999f5c) = 1;
    if (m.at<uint8_t>(0x96e31c) && m.at<int32_t>(0x99658c) / 10 == 2) { // g_TextEdit_Active, g_TextEdit_FieldID
        m.at<uint8_t>(0x96e31c) = 0;
        game.not_ported("Starmap_UpdateSimulation: the fleet name edit box (g_TextEdit_Buffer)");
    }
}

// Story_OnFleetArrived (0x5dc4c0): the story triggers of an arriving fleet.
void story_on_fleet_arrived(Game& game, int f)
{
    auto& m = game.mem;
    uint8_t* F = game.fleet(f);
    const int kind = field<int16_t>(F, 0x42);
    if (kind != 1 && kind != 0 && kind != 2)
        return;
    m.at<int32_t>(0xba4250) = field<int16_t>(F, 0x16); // g_StoryTrig_ArrivedFleetStoryID
    m.at<int32_t>(0xba33fc) = f;                       // g_StoryTrig_ArrivedFleet
    const int target = static_cast<int>(field<float>(F, 0x44));
    m.at<int32_t>(0xb986c8) = target;                  // g_StoryTrig_ArrivedTarget
    m.at<int32_t>(0xb84fb0) = kind;                    // g_StoryTrig_ArrivedMoveMode
    m.at<int32_t>(0xba247c) = kind == 2 ? field<int16_t>(game.fleet(target), 0x16) : 0;
    m.at<uint8_t>(0xba24a8) = 1;                       // g_StoryTrig_FleetArrived
}

} // namespace

// ShowCombatStartedMessage (0x5dd356): after a ground battle (g_StoryTrig_GroundBattle-
// Ended) the story runs, unless the attacker had won and still holds the planet; a
// planet left without buildings counts as the attacker's win and the start owner's.
void show_combat_started_message(Game& game)
{
    auto& m = game.mem;
    if (m.at<uint8_t>(0xba24ac)) { // g_StoryTrig_GroundBattleEnded
        const int p = m.at<int32_t>(0xb84f90);
        if (m.at<int32_t>(0x99dfac + static_cast<uint32_t>(p) * 4) == 0) { // g_Planet_BuildingCount
            m.at<uint8_t>(0xba424c) = 1;
            m.at<int32_t>(0xba138c) = m.at<int32_t>(0xba148c);
        } else if (m.at<uint8_t>(0xba424c) &&
                   m.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize + 0x20) ==
                       m.at<int32_t>(0xba138c)) {
            m.at<uint8_t>(0xba24ac) = 0;
            return;
        }
        update_story_state(game, true);
    }
}

namespace {

// The story hooks after each moving fleet: ShowFleetArrivalMessage (0x5dceea),
// Story_RunIfFleetArrived (0x5dc58f), ShowCombatStartedMessage (0x5dd356); each runs
// UpdateStoryState (0x63c1c0) when its trigger is set.
void story_after_fleet_moved(Game& game)
{
    auto& m = game.mem;
    if (m.at<uint8_t>(0xba24ab)) { // g_StoryTrig_SpaceBattleEnded
        m.at<int32_t>(0xba1420) = 0;
        update_story_state(game, true);
    }
    if (m.at<uint8_t>(0xba24a8)) // g_StoryTrig_FleetArrived
        update_story_state(game, true);
    show_combat_started_message(game);
}

void Sim::fleets_pass()
{
    // Fleets with ships in a running space battle are marked as in battle (+0x52 bit 0).
    for (uint32_t i = 0; i < 10; i++) {
        const uint32_t b = 0xa9e6c8 + i * 0x2dec; // g_SpaceBattleDataArray
        if (!m.at<uint8_t>(b + 0x1f7e))
            continue;
        for (int k = 0; k < m.at<int32_t>(b + 0xc28); k++) {
            const uint32_t o = m.at<uint32_t>(b + 0xc20) + static_cast<uint32_t>(k) * 600;
            if (!m.at<uint8_t>(o) || m.at<int32_t>(o + 0x14) == 0)
                continue;
            for (int j = 0; j < m.at<int32_t>(o + 0x1b0); j++) {
                const int unit = m.at<int32_t>(m.at<uint32_t>(o + 0x28) + static_cast<uint32_t>(j) * 4);
                game.fleet(field<int16_t>(game.fleet_unit(unit), 0))[0x52] |= 1;
            }
        }
    }
    update_global_combat_status(game);

    bool battle = false; // a battle began: the other fleets wait for the next tick
    for (int f = 1; f <= fleet_count(); f++) {
        uint8_t* F = game.fleet(f);
        if (field<uint8_t>(F, 0x15) == 0xff || battle)
            continue;
        const int t = static_cast<int>(field<float>(F, 0x44));
        auto owner_of = [&](int p) { return m.at<uint8_t>(planet(p)); };
        if (field<int16_t>(F, 0x40) > 0 && field<int16_t>(F, 0x42) == 2) {
            uint8_t* T = game.fleet(t);
            if (field<uint8_t>(T, 0x15) == 0xff)
                fleet_stop(game, f); // "EXTREM: Nem letezo flottara mozog" (moves to a fleet that does not exist)
            const uint8_t fo = field<uint8_t>(F, 0x15);
            auto unseen = [&](int e) {
                return (field<uint8_t>(T, 0x19 + static_cast<std::size_t>(e)) == 0 && (field<uint8_t>(T, 0x53) & 1) == 0 &&
                        m.at<int32_t>(0xba3400) == 0) ||
                       (field<uint8_t>(T, 0x18) & 1) != 0;
            };
            if (!network()) {
                if (fo <= 8 && unseen(fo) && !m.at<uint8_t>(0x99c68c)) { // g_CheatMode
                    fleet_set_order(game, f, 1, 0, field<uint32_t>(T, 0x30), field<uint32_t>(T, 0x34));
                    if (fo == player())
                        add_game_message(game, 4, mem_string(game, 0xb82304), false, false); // g_Message_FleetAmbush (never written)
                }
            } else
                game.not_ported("Starmap_UpdateSimulation: network games");
        }
        if (field<int16_t>(F, 0x40) == 2 && field<int16_t>(F, 0x42) == 1 && owner_of(t) == field<uint8_t>(F, 0x15))
            fleet_stop(game, f); // attacks its own planet
        if ((field<uint8_t>(F, 0x52) & 8) && field<int16_t>(F, 0x40) == 1 && field<int16_t>(F, 0x42) == 1 && owner_of(t) > 0)
            fleet_stop(game, f); // the colonizer's planet was taken
        if ((field<uint8_t>(F, 0x52) & 0x10) && field<int16_t>(F, 0x40) == 1 && field<int16_t>(F, 0x42) == 1 &&
            owner_of(t) > 0)
            fleet_stop(game, f); // the terraformer's planet was taken
        {
            const uint8_t o = field<uint8_t>(F, 0x15);
            if (o > 0 && o < 9 && !m.at<uint8_t>(0x99c620 + o)) // g_EmpireActiveFlags
                fleet_delete(game, f);
        }
        if (field<int16_t>(F, 0x40) > 0 && field<float>(F, 0x38) > cf(0x67e320)) {
            if (field<uint8_t>(F, 0x52) & 1)
                fleet_stop(game, f); // in a space battle
            else
                battle = move_fleet(f);
        }
        if (field<int16_t>(F, 0x40) == 0) {
            const int16_t id = field<int16_t>(F, 0x16);
            if (id >= 10000 && id < 11000 && field<uint8_t>(F, 0x15) == 9 &&
                ((field<uint8_t>(F, 0x18) & 1) == 0 || game.rng.draw(14, 0, 100) == 0))
                trader_wander(f);
        }
        if (field<int32_t>(F, 0x54) < 1) {
            const bool keep = (field<uint8_t>(F, 0x53) & 0x44) != 0;
            const uint8_t o = field<uint8_t>(F, 0x15);
            // (asm 0x5c6812) the player's: command 0x1b deletes it at the next step,
            // unless the transfer window shows it
            if (!keep && o == player() && !transfer_shows(game, f))
                game.send_ints(0x1b, player(), {f});
            if (!keep && m.at<uint8_t>(0x992d34 + o) != 1)
                fleet_delete(game, f);
        }
    }
    production_pass();
    current_fleet_check();
    float& sim_time = m.at<float>(0x993148); // g_StarmapSimulationTime
    sim_time = static_cast<float>(static_cast<double>(m.at<int32_t>(0x98ffc4)) / cd(0x67e628) + sim_time);
}

// A terraformer fleet (+0x52 bit 4) ordered to an unowned planet arrives (in
// MoveAllFleets, 0x5c5ca2..0x5c5f1e). The planet takes the surface type 1..8 with the
// highest growth rate (the first one), its colony map the next of that type
// (ColonySurface_NextOfType), and the starmap's planet sprite lists are rebuilt.
// Story event 0x18, and the fleet is deleted.
//
// Original bug kept: the growth rate row is the fleet's empire number, not its race
// (g_RacePlanetTypeGrowthRate 0x6d3c50 + owner * 0x24), so the planet gets the type
// that suits the race whose number equals the empire's.
//
// In the sprite loop the original calls UpdateGameLogic (0x4c1110) once per planet:
// the main loop pass (MainGameLoop_Update), guarded by 0x9a30c0, which is clear
// during a step since InitializeApplication calls MainGameLoop_Update directly. So
// each planet can run a screen frame inside the step (a simulation step only once
// 50 ms have passed): screen, not ported.
void Sim::terraformer_arrives(int f, int p, int fo)
{
    const uint32_t row = 0x6d3c50 + static_cast<uint32_t>(fo) * 0x24; // g_RacePlanetTypeGrowthRate, by empire (bug)
    int best = 1;
    for (int k = 1; k <= 8; k++)
        if (m.at<int32_t>(row + static_cast<uint32_t>(k) * 4) > m.at<int32_t>(row + static_cast<uint32_t>(best) * 4))
            best = k;
    const uint32_t rec = 0x96f520 + static_cast<uint32_t>(p) * 0x188;
    m.at<uint8_t>(rec + 0x22) = static_cast<uint8_t>(best);                                   // g_Planet_SurfaceType
    m.at<uint8_t>(rec + 0x23) = static_cast<uint8_t>(colony_surface_next_of_type(game, best - 1)); // g_Planet_ColonyMapID
    // the starmap's planet sprites: 8 lists by surface type (pointer 0xb80b78, flag
    // 0xb80b84, count 0xb80b88; 0x38 apart), records of 0x4c bytes from 0xb58a88
    for (uint32_t g = 0; g < 8; g++) {
        m.at<uint32_t>(0xb80b78 + g * 0x38) = 0xb58a88 + g * 0x3b60;
        m.at<int32_t>(0xb80b88 + g * 0x38) = 0;
        m.at<uint8_t>(0xb80b84 + g * 0x38) = 0;
    }
    for (int i = 0; i < m.at<int32_t>(0x993f04); i++) { // g_ScenarioNumPlanets
        const uint32_t r = 0x96f520 + static_cast<uint32_t>(i + 1) * 0x188;
        const uint32_t g = static_cast<uint32_t>((m.at<uint8_t>(r + 0x22) - 1) & 7);
        const int32_t idx = m.at<int32_t>(0xb80b88 + g * 0x38)++;
        m.at<int32_t>(0xb49cb8 + static_cast<uint32_t>(i) * 4) = idx; // g_Starmap_PlanetSpriteIndex
        const uint32_t sp = m.at<uint32_t>(0xb80b78 + g * 0x38) + static_cast<uint32_t>(idx) * 0x4c;
        m.at<uint32_t>(sp) = 0;
        m.at<uint32_t>(sp + 4) = m.at<uint32_t>(r + 0x18); // x
        m.at<uint32_t>(sp + 8) = m.at<uint32_t>(r + 0x1c); // y
        m.at<uint32_t>(sp + 0xc) = m.at<uint32_t>(r + 0x17c);
        m.at<uint32_t>(sp + 0x48) = m.at<uint32_t>(r + 0x17c);
        m.at<float>(sp + 0x14) = static_cast<float>(m.at<uint8_t>(r + 0x181));
        m.at<float>(0xad556c + static_cast<uint32_t>(i + 1) * 4) = static_cast<float>(m.at<uint8_t>(r + 0x181) >> 1); // g_Planet_VisualScale
    }
    story_trigger_special(game, 0x18, fo, p);
    fleet_delete(game, f);
    if (m.at<int32_t>(0x99c008) == 3 && m.at<int32_t>(0x982960) == p) // the colony screen of the planet is open
        game.not_ported("a terraformer arrives at the planet on the colony screen (tutorial, view switch)");
}

bool Sim::move_fleet(int f)
{
    uint8_t* F = game.fleet(f);
    const float x0 = field<float>(F, 0x30), y0 = field<float>(F, 0x34);
    const int t = static_cast<int>(field<float>(F, 0x44));
    float step = static_cast<float>(field<float>(F, 0x38) * cd(0x67e4d0));
    const int16_t kind = field<int16_t>(F, 0x42);
    float tx = 0, ty = 0;   // the target
    float ax = 0, ay = 0;   // where to steer (ahead of a moving target fleet)
    if (kind == 0) {
        tx = ax = field<float>(F, 0x44);
        ty = ay = field<float>(F, 0x48);
    }
    if (kind == 1) {
        tx = ax = px(t);
        ty = ay = static_cast<float>(py(t) + cd(0x67e398));
    }
    if (kind == 2) {
        step = static_cast<float>(step + cd(0x67eb10));
        uint8_t* T = game.fleet(t);
        tx = ax = field<float>(T, 0x30);
        ty = ay = field<float>(T, 0x34);
        const int t2 = static_cast<int>(field<float>(T, 0x44));
        if (field<int16_t>(T, 0x40) != 0 && field<float>(T, 0x38) > cf(0x67e320)) {
            float gx = 0, gy = 0; // the target fleet's own target (left over from the stack for other kinds)
            const int16_t k2 = field<int16_t>(T, 0x42);
            if (k2 == 0) {
                gx = field<float>(T, 0x44);
                gy = field<float>(T, 0x48);
            }
            if (k2 == 1) {
                gx = px(t2);
                gy = py(t2);
            }
            if (k2 == 2) {
                gx = field<float>(game.fleet(t2), 0x30);
                gy = field<float>(game.fleet(t2), 0x34);
            }
            if (k2 < 0 || k2 > 2)
                game.not_ported("Starmap_UpdateSimulation: a target fleet with target kind > 2");
            const float dx = tx - x0, dy = ty - y0;
            const float dist = static_cast<float>(std::sqrt(static_cast<double>(dy) * dy + static_cast<double>(dx) * dx));
            const float ex = gx - tx, ey = gy - ty;
            const float dist2 = static_cast<float>(std::sqrt(static_cast<double>(ey) * ey + static_cast<double>(ex) * ex));
            const float tstep = static_cast<float>(field<float>(T, 0x38) * cd(0x67e4d0));
            const float r1 = dist / step;
            const float r2 = dist2 / tstep;
            const double half = static_cast<double>(r1) * cd(0x67e310);
            const float lead = static_cast<float>(r2 <= half ? static_cast<double>(r2) : half);
            if (dist2 > cd(0x67e338)) {
                ax = static_cast<float>(static_cast<double>(lead) * tstep * ex / dist2 + tx);
                ay = static_cast<float>(static_cast<double>(lead) * tstep * ey / dist2 + ty);
            }
        }
    }
    float dx = tx - x0, dy = ty - y0;
    float dist = static_cast<float>(std::sqrt(static_cast<double>(dy) * dy + static_cast<double>(dx) * dx));
    dx = ax - x0;
    dy = ay - y0;
    float adist = static_cast<float>(std::sqrt(static_cast<double>(dy) * dy + static_cast<double>(dx) * dx));
    if (adist == cf(0x67e320)) {
        ax = tx;
        ay = ty;
        adist = dist;
    }
    const float speed = static_cast<float>(m.at<int32_t>(0x98ffc4)); // g_Game_SimulationSpeedMultiplier
    float nx, ny;
    bool battle = false;
    const bool arrive = !(static_cast<double>(step) * speed < dist) || (kind == 2 && dist <= cf(0x67e2fc));
    if (!arrive) {
        nx = static_cast<float>((static_cast<double>(ax) - x0) * step * speed / adist + x0);
        ny = static_cast<float>((static_cast<double>(ay) - y0) * step * speed / adist + y0);
    } else {
        nx = tx;
        ny = ty;
        story_on_fleet_arrived(game, f);
        const uint8_t flags = field<uint8_t>(F, 0x52);
        const uint8_t fo = field<uint8_t>(F, 0x15);
        const int16_t order = field<int16_t>(F, 0x40);
        if (flags & 8) {
            if (order == 1 && kind == 1) {
                const int p = static_cast<int>(field<float>(F, 0x44));
                if (owner(p) == 0) {
                    planet_change_owner(game, p, fo);
                    planet_colonize(game, p, fo, m.at<uint8_t>(0x96e438 + fo), 0, false, 0, 0); // g_Empire_Race
                    story_trigger_special(game, 0xa, fo, p);
                    fleet_delete(game, f);
                }
            }
        } else if (flags & 0x10) {
            if (order == 1 && kind == 1) {
                const int p = static_cast<int>(field<float>(F, 0x44));
                if (owner(p) == 0)
                    terraformer_arrives(f, p, fo);
            }
        } else if (field<uint8_t>(F, 0x18) & 2) {
            // a story fleet arrives (+0x18 bit 1): special event 0x10 (story id, fleet), and it goes
            story_trigger_special(game, 0x10, field<int16_t>(F, 0x16), f);
            fleet_delete(game, f);
        } else {
            if (order == 1 && kind == 1) {
                const int p = static_cast<int>(field<float>(F, 0x44));
                if (flags & 4) {
                    if ((owner(p) == fo || (owner(p) > 0 && fo == 9)) && !planet_try_infect_with_virus(game, p))
                        field<uint8_t>(F, 0x52) = flags & 0xfb;
                } else if (m.at<int16_t>(planet(p) + 0x98) > 0) // g_Planet_VirusTime
                    field<uint8_t>(F, 0x52) = flags | 4;
                int pick = -1, best = -1;
                for (int i = 1; i <= fleet_count(); i++) {
                    uint8_t* G = game.fleet(i);
                    const uint8_t o = field<uint8_t>(F, 0x15);
                    if (i == f || o == 9 || o == 10 || field<uint8_t>(G, 0x15) != o || field<int16_t>(G, 0x40) != 0 ||
                        (field<uint8_t>(G, 0x52) & 0x18) || (field<uint8_t>(G, 0x18) & 1))
                        continue;
                    const double ddx = std::fabs(static_cast<double>(x0) - field<float>(G, 0x30));
                    const float d = static_cast<float>(std::fabs(static_cast<double>(y0) - field<float>(G, 0x34)) + ddx);
                    if (d < cf(0x67e44c) && field<int32_t>(G, 0x60) > best) {
                        best = field<int32_t>(G, 0x60);
                        pick = i;
                    }
                }
                if (pick > 0)
                    fleet_merge(game, pick, f);
            }
            const int16_t o2 = field<int16_t>(F, 0x40);
            if (field<uint8_t>(F, 0x15) != 0xff && (o2 == 1 || o2 == 2) && field<int16_t>(F, 0x42) == 2 &&
                (field<uint8_t>(game.fleet(static_cast<int>(field<float>(F, 0x44))), 0x53) & 4)) {
                // through a wormhole: out at the other end, both ends known to the owner,
                // and special event 0x14 (owner, 1, fleet, the wormhole count: the loop's
                // index left at its end)
                const float target = field<float>(F, 0x44);
                const int n = m.at<int32_t>(0x990b14); // g_WormholeCount
                for (int w = 1; w <= n; w++) {
                    const uint32_t r = 0x99c4a0 + static_cast<uint32_t>(w) * 0x1c; // x1, y1, seen1, end1, x2, y2, seen2, end2
                    for (uint32_t end : {0u, 0xcu}) {
                        const uint32_t other = 0xcu - end;
                        if (target != static_cast<float>(m.at<int16_t>(r + end + 0xa)))
                            continue;
                        m.at<uint8_t>(r + 8) = 1;
                        m.at<uint8_t>(r + 0x14) = 1;
                        nx = m.at<float>(r + other);
                        ny = m.at<float>(r + other + 4);
                        game.fleet(m.at<int16_t>(r + other + 0xa))[0x19 + field<uint8_t>(F, 0x15)] = 1;
                        field<int32_t>(F, 0x7c) = 0;
                    }
                }
                story_trigger_special(game, 0x14, field<uint8_t>(F, 0x15), 1, f, n);
            }
            if (field<uint8_t>(F, 0x15) != 0xff && field<int16_t>(F, 0x40) == 2 && field<int16_t>(F, 0x42) == 2) {
                const int e = static_cast<int>(field<float>(F, 0x44));
                const uint8_t b = field<uint8_t>(game.fleet(e), 0x53);
                if (b & 0x40)
                    story_trigger_special(game, 0x12, e, 2, f);
                else if (!(b & 4)) {
                    start_fleet_battle(game, f, e, 0);
                    battle = true;
                }
            }
            if (field<uint8_t>(F, 0x15) != 0xff && field<int16_t>(F, 0x40) == 2 && field<int16_t>(F, 0x42) == 1) {
                if (field<uint8_t>(F, 0x53) & 0x40)
                    story_trigger_special(game, 0x12, f, 1, static_cast<int>(field<float>(F, 0x44)));
                else {
                    // A planet attacked: a space battle with the nearest idle fleet of its
                    // owner, else with its orbit units and defences; with none of those (or
                    // info tag -8080 or -8241) straight to the invasion.
                    const int p = static_cast<int>(field<float>(F, 0x44));
                    bool invade = planet_has_info_tag(game, p, -8080) || planet_has_info_tag(game, p, -8241);
                    int defender = 0;
                    if (!invade) {
                        defender = find_nearest_fleet_to_planet(game, p, 15.0f, true, true, false, false, 0);
                        if (defender == 0 && m.at<int32_t>(0x96f634 + static_cast<uint32_t>(p) * 0x188) == 0) { // g_Planet_OrbitCount
                            int defences = 0;
                            for (int type : {0x25, 0x24, 0x1f, 0x1e, 0x1d, 0x1c, 0x26})
                                defences += count_units_of_type_on_planet(game, p, type, true);
                            invade = defences == 0;
                        }
                    }
                    if (invade)
                        start_planet_invasion(game, f, p);
                    else
                        start_fleet_battle(game, f, defender, p);
                    battle = true;
                }
            }
            const int t3 = static_cast<int>(field<float>(F, 0x44));
            if (field<uint8_t>(F, 0x15) != 0xff && field<int16_t>(F, 0x40) == 1 && field<int16_t>(F, 0x42) == 2 &&
                !(field<uint8_t>(game.fleet(t3), 0x52) & 0x18)) {
                if (field<uint8_t>(F, 0x15) == field<uint8_t>(game.fleet(t3), 0x15))
                    fleet_merge(game, t3, f);
                story_on_fleet_arrived(game, f);
            }
            if (field<uint8_t>(F, 0x15) != 0xff) {
                const int16_t id = field<int16_t>(F, 0x16);
                if (id >= 10000 && id < 11000) {
                    // A trader reaches its planet: the planet's owner earns
                    // 10000 * trade centres (0x30) * (0.5 * min(trade ports (0x31), 1) + C), doubled for race 3.
                    if (!(field<uint8_t>(F, 0x18) & 1)) {
                        const int p = find_nearest_planet_to_fleet(game, f, std::bit_cast<float>(0x49742400u), false, false);
                        const int centres = count_units_of_type_on_planet(game, p, 0x30, true);
                        int ports = count_units_of_type_on_planet(game, p, 0x31, true);
                        if (ports > 1)
                            ports = 1;
                        const int po = owner(p);
                        const int mult = m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(po)) == 3 ? 2 : 1; // g_Empire_Race
                        const int money = static_cast<int>((static_cast<double>(ports) * cd(0x67e310) + cd(0x67e438)) *
                                                           static_cast<double>(centres * 10000) * static_cast<double>(mult));
                        add_empire_money(game, po, 0, static_cast<double>(money));
                        m.at<int32_t>(0x992ce8 + static_cast<uint32_t>(po) * 4) += money; // g_Empire_TraderIncome
                    }
                    field<uint8_t>(F, 0x18) |= 1;
                    nx = x0;
                    ny = y0;
                    fleet_stop(game, f);
                } else if (field<int16_t>(F, 0x40) != 1 || field<int16_t>(F, 0x42) != 2 ||
                           (field<uint8_t>(game.fleet(static_cast<int>(field<float>(F, 0x44))), 0x53) & 4))
                    fleet_next_waypoint(game, f);
            }
        }
    }
    field<float>(F, 0x30) = nx;
    field<float>(F, 0x34) = ny;
    story_after_fleet_moved(game);
    return battle;
}

} // namespace

int radar_update_empire_ranges(Game& game)
{
    auto& m = game.mem;
    const int empires = m.at<int32_t>(0x6d2cfc);
    for (int e = 1; e <= empires; e++)
        m.at<float>(kRangeByLevel + static_cast<uint32_t>(e * 8 + 1) * 4) = 0.0f;
    for (int e = 1; e <= empires; e++)
        for (int k = 1; k <= 4; k++) // radar items 33..36
            if (m.at<uint8_t>(0x982d7d + static_cast<uint32_t>(32 + k) * 0x114 + static_cast<uint32_t>(e)) == 5)
                m.at<float>(kRangeByLevel + static_cast<uint32_t>(e * 8 + 1) * 4) = static_cast<float>(k + (e == 2 ? 1 : 0));
    const int pl = m.at<int32_t>(0x6d2c68);
    float& pr = m.at<float>(kRangeByLevel + static_cast<uint32_t>(pl * 8 + 1) * 4);
    if (!m.at<uint8_t>(0x99c582) && m.at<int32_t>(0xba13d0)) // g_Story_RadarBoost
        pr = static_cast<float>(static_cast<double>(pr) + m.at<float>(0x67e2fc));
    const int player_level = static_cast<int>(pr);
    for (int e = 1; e <= m.at<int32_t>(0x6d2cfc); e++) {
        float& r = m.at<float>(kRangeByLevel + static_cast<uint32_t>(e * 8 + 1) * 4);
        r = m.at<float>(0x6d3ad8 + static_cast<uint32_t>(static_cast<int>(r)) * 4); // g_RadarLevel_Range
        m.at<float>(kRangeSqByLevel + static_cast<uint32_t>(e * 8 + 1) * 4) = static_cast<float>(static_cast<double>(r) * r);
        float& fac = m.at<float>(kFactor + static_cast<uint32_t>(e) * 4);
        fac = m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(e)) == 1 ? 1.0f : 1.5f;
        for (int k = 1; k <= m.at<int32_t>(0x6d2cfc); k++)
            if (m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(k)) == 1 &&
                m.at<uint8_t>(0x9fc175 + static_cast<uint32_t>(e * 19 + k) * 0x26) == 5)
                fac = 1.0f;
        m.at<float>(kFactorSq + static_cast<uint32_t>(e) * 4) = static_cast<float>(static_cast<double>(fac) * fac);
    }
    const uint32_t pb = static_cast<uint32_t>(pl) * 0x20;
    for (uint32_t i = 0; i < 0x20; i += 4) {
        m.at<uint32_t>(kRangeByLevel + i) = m.at<uint32_t>(kRangeByLevel + pb + i);
        m.at<uint32_t>(kRangeSqByLevel + i) = m.at<uint32_t>(kRangeSqByLevel + pb + i);
    }
    m.at<uint32_t>(kFactor) = m.at<uint32_t>(kFactor + static_cast<uint32_t>(pl) * 4);
    m.at<uint32_t>(kFactorSq) = m.at<uint32_t>(kFactorSq + static_cast<uint32_t>(pl) * 4);
    return player_level;
}

void starmap_update_simulation(Game& game)
{
    Sim s(game);
    radar_update_empire_ranges(game);
    if (game.mem.at<int32_t>(0x99660c) % 10 == 1) // g_SimTickCount
        s.radar_pass();
    s.fleets_pass();
}

void on_unit_built(Game& game, int planet, int fleet, int design, int count, int redirect, bool to_fleet, int kind,
                   bool pack, bool orbital, bool whole)
{
    Sim(game).on_unit_built(planet, fleet, design, count, redirect, to_fleet, kind, pack, orbital, whole);
}

void starmap_mark_seen_wormholes(Game& game)
{
    auto& m = game.mem;
    const int pl = m.at<int32_t>(0x6d2c68); // g_Player_EmpireID
    const int n = m.at<int32_t>(0x990b14);  // g_WormholeCount
    for (int w = 0; w < n; w++) {
        const uint32_t wb = 0x99c4c6 + static_cast<uint32_t>(w) * 0x1c; // g_Wormhole_End1Fleet_W1
        for (uint32_t end : {wb, wb + 0xc}) {
            uint8_t& seen = m.at<uint8_t>(end - 2);
            const int16_t f = m.at<int16_t>(end);
            if (!seen && f > 0 && game.fleet(f)[0x19 + pl] != 0) {
                seen = 1;
                game.fleet(f)[0x53] |= 1;
            }
        }
    }
}

} // namespace ig2
