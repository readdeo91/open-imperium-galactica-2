#include "core/fleets.h"

#include "core/ai_daily.h"
#include "core/colonies.h"
#include "core/game.h"
#include "core/globals.h"

#include <cmath>
#include <cstring>
#include <stdexcept>

namespace ig2 {

namespace {

constexpr uint32_t kFleetCount = 0x993a58;      // g_FleetCount
constexpr uint32_t kFleetCapacity = 0x993144;   // g_Fleets_Capacity
constexpr uint32_t kFleetUnitCount = 0x990004;  // g_FleetUnitCount
constexpr uint32_t kFleetUnitCapacity = 0x999f6c;
constexpr uint32_t kTankStacks = 0x999fa0;      // owner short, design short, count int
constexpr uint32_t kTankStackCount = 0x96df60;
constexpr uint32_t kCurrentFleet = 0x990c24;    // g_Starmap_CurrentFleet

uint8_t* design_of(Game& game, int empire, int design)
{
    return game.unit_designs.at(static_cast<std::size_t>(empire)).at(static_cast<std::size_t>(design)).data();
}

template <class T> T& field(uint8_t* rec, int off) { return *reinterpret_cast<T*>(rec + off); }

void fleet_changed(Game& game, int fleet)
{
    auto& m = game.mem;
    if (fleet == m.at<int32_t>(0x99beec) || fleet == m.at<int32_t>(0x99bee8)) // g_Transfer_SideA / B
        m.at<uint8_t>(0x999f70) = 1;                                         // g_FleetContentsChanged
    if (fleet == m.at<int32_t>(kCurrentFleet))
        m.at<uint8_t>(0x982d2c) = 1; // g_UI_PlayerFleetsChanged
}

} // namespace

void fleet_totals_add_ships(Game& game, int fleet, int design, int n)
{
    if (fleet < 0)
        return;
    auto& m = game.mem;
    uint8_t* f = game.fleets.at(static_cast<std::size_t>(fleet)).data();
    const int e = f[0x15];
    uint8_t* d = design_of(game, e, design);
    field<uint32_t>(f, 0x78) += static_cast<uint32_t>(d[0x28]) * static_cast<uint32_t>(n);
    field<int32_t>(f, 0x54) += n;
    field<int32_t>(f, 0x60) += field<int32_t>(d, 0x2c) * n;
    field<int32_t>(f, 0x6c) += field<int32_t>(d, 0x30) * n;
    if (d[0x34]) {
        field<int16_t>(f, 0x4c) = static_cast<int16_t>(field<int16_t>(f, 0x4c) + n);
        m.at<int32_t>(0x99c434 + static_cast<uint32_t>(e) * 4) += n; // g_EmpireTotalColonizers
    }
    if (d[0x35]) {
        field<int16_t>(f, 0x4e) = static_cast<int16_t>(field<int16_t>(f, 0x4e) + n);
        m.at<int32_t>(0x990ab4 + static_cast<uint32_t>(e) * 4) += n; // g_EmpireTotalTerraformers
    }
    if (design == 0x1c) {
        if (n > 0)
            f[0x53] |= 0x20;
        else if (n < 0)
            f[0x53] &= 0xdf;
    }
}

void unit_totals_add(Game& game, int fleet, int design, int n)
{
    auto& m = game.mem;
    if (fleet < 1) {
        const uint32_t prec = g::kPlanetRecords + static_cast<uint32_t>(-fleet) * g::kPlanetRecordSize;
        uint8_t* d = design_of(game, m.at<uint8_t>(prec + 0x20), design);
        if (field<int16_t>(d, 0x16) != 2)
            return; // GameAssert "Fighters on planet"
        m.at<int32_t>(prec + 0x58) += n; // g_Planet_TankCount
        const double s = std::sqrt(static_cast<double>(field<int32_t>(d, 0x30) * field<int32_t>(d, 0x2c)));
        int32_t& strength = m.at<int32_t>(prec + 0x5c); // g_Planet_TankStrength
        strength = static_cast<int32_t>(s * n + static_cast<double>(strength));
        return;
    }
    uint8_t* f = game.fleets.at(static_cast<std::size_t>(fleet)).data();
    uint8_t* d = design_of(game, f[0x15], design);
    if (field<int16_t>(d, 0x16) == 2) {
        // tanks: strength += sqrt(hull * firepower) * n (x87 doubles, truncated)
        field<int32_t>(f, 0x5c) += n;
        const double s = std::sqrt(static_cast<double>(field<int32_t>(d, 0x30) * field<int32_t>(d, 0x2c)));
        field<int32_t>(f, 0x68) = static_cast<int32_t>(s * n + static_cast<double>(field<int32_t>(f, 0x68)));
        return;
    }
    const int fp = field<int32_t>(d, 0x2c) * n, hull = field<int32_t>(d, 0x30) * n;
    field<int32_t>(f, 0x54) += n;
    field<int32_t>(f, 0x60) += fp;
    field<int32_t>(f, 0x6c) += hull;
    field<int32_t>(f, 0x58) += n;
    field<int32_t>(f, 0x64) += fp;
    field<int32_t>(f, 0x70) += hull;
}

namespace {

void tanks_add(Game& game, int owner, int design, int n)
{
    auto& m = game.mem;
    int32_t& count = m.at<int32_t>(kTankStackCount);
    auto des = [&](int i) -> int16_t& { return m.at<int16_t>(kTankStacks + static_cast<uint32_t>(i) * 8 + 2); };
    auto own = [&](int i) -> int16_t& { return m.at<int16_t>(kTankStacks + static_cast<uint32_t>(i) * 8); };
    auto cnt = [&](int i) -> int32_t& { return m.at<int32_t>(kTankStacks + static_cast<uint32_t>(i) * 8 + 4); };
    int slot = 0;
    for (int i = 1; i <= count; i++)
        if (des(i) != 0x7fff && des(i) == design && own(i) == owner)
            slot = i;
    if (slot == 0)
        for (int i = 1; i <= count; i++)
            if (des(i) == 0x7fff)
                slot = i;
    if (slot == 0) {
        if (count > 999)
            return;
        slot = ++count;
        des(slot) = 0x7fff;
    }
    if (des(slot) == 0x7fff) {
        des(slot) = static_cast<int16_t>(design);
        own(slot) = static_cast<int16_t>(owner);
        cnt(slot) = n;
    } else {
        cnt(slot) += n;
    }
    unit_totals_add(game, owner, design, n);
    fleet_changed(game, owner);
}

} // namespace

int create_new_fleet(Game& game, const std::string& name, int owner, int story_id, float x, float y, float speed)
{
    auto& m = game.mem;
    m.at<int32_t>(0x96e3c0 + static_cast<uint32_t>(owner) * 4)++; // g_Empire_FleetCount
    int32_t& count = m.at<int32_t>(kFleetCount);
    int slot = 0;
    for (int i = 1; i <= count; i++)
        if (game.fleets.at(static_cast<std::size_t>(i))[0x15] == 0xff)
            slot = i;
    if (slot == 0) {
        if (m.at<int32_t>(kFleetCapacity) <= count)
            game.resize_fleets(m.at<int32_t>(kFleetCapacity) + 100);
        slot = ++count;
    }
    uint8_t* f = game.fleets.at(static_cast<std::size_t>(slot)).data();
    std::memcpy(f, name.c_str(), name.size() + 1); // (strcpy: a long name runs into the fields)
    f[0x15] = static_cast<uint8_t>(owner);
    field<int16_t>(f, 0x16) = static_cast<int16_t>(story_id);
    f[0x2c] = f[0x2d] = 0;
    f[0x18] &= 0xfc;
    std::memset(f + 0x1a, 0, 0x12);
    f[owner + 0x19] = 1;
    if (speed <= 1.0f) {
        if (speed == 0.0f)
            speed = 6.0f;
        field<float>(f, 0x3c) = 0;
        field<float>(f, 0x38) = static_cast<float>(speed / 100.0);
    } else {
        field<float>(f, 0x3c) = static_cast<float>(speed / 100.0);
        field<float>(f, 0x38) = static_cast<float>(speed / 100.0);
    }
    field<float>(f, 0x30) = x;
    field<float>(f, 0x34) = y;
    std::memset(f + 0x40, 0, 0x13); // +0x40..+0x52
    const bool other_name = std::strcmp(reinterpret_cast<const char*>(f), mem_cstr(m, 0x6db988, 64).c_str()) != 0;
    f[0x53] = static_cast<uint8_t>((f[0x53] & 0x80) | (other_name ? 8 : 0));
    std::memset(f + 0x54, 0, 0x2c);
    return slot;
}

void fleet_add_one_unit(Game& game, int fleet, int design)
{
    if (fleet < 1)
        return;
    auto& m = game.mem;
    int32_t& count = m.at<int32_t>(kFleetUnitCount);
    int slot = 0;
    for (int i = 1; i <= count; i++)
        if (field<int16_t>(game.fleet_units.at(static_cast<std::size_t>(i)).data(), 2) == 0x7fff)
            slot = i;
    if (slot == 0) {
        if (m.at<int32_t>(kFleetUnitCapacity) <= count)
            game.resize_fleet_units(m.at<int32_t>(kFleetUnitCapacity) + 100);
        slot = ++count;
    }
    uint8_t* u = game.fleet_units.at(static_cast<std::size_t>(slot)).data();
    field<int16_t>(u, 2) = static_cast<int16_t>(design);
    field<int16_t>(u, 0) = static_cast<int16_t>(fleet);
    u[4] = 0;
    fleet_totals_add_ships(game, fleet, design, 1);
    fleet_changed(game, fleet);
}

void add_unit_to_fleet(Game& game, int fleet, int design, int count)
{
    if (fleet < 1) {
        game.not_ported("AddUnitToFleet for a planet");
        return;
    }
    tanks_add(game, fleet, design, count);
}

void create_quick_start_fleets(Game& game)
{
    auto& m = game.mem;
    const bool net = m.at<uint8_t>(0x99c582) != 0; // g_IsNetworkGame
    const int difficulty = m.at<int32_t>(0x712668);
    for (int k = 0; k < 8; k++) {
        const int e = k + 1;
        if (!m.at<uint8_t>(0x99c621 + static_cast<uint32_t>(k))) // g_EmpireActiveFlags
            continue;
        const int planet = story_resolve_planet(game, -e, 2);
        const bool human = m.at<uint8_t>(0x992d35 + static_cast<uint32_t>(k)) == 1;
        const std::string name = mem_cstr(m, human ? 0x6dd78c : 0x6db988, 64);
        const uint32_t prec = g::kPlanetRecords + static_cast<uint32_t>(planet) * g::kPlanetRecordSize;
        const float y = static_cast<float>(static_cast<double>(m.at<float>(prec + 0x1c)) - m.at<float>(0x67e4b8));
        const int f = create_new_fleet(game, name, e, 0, m.at<float>(prec + 0x18), y, 0.0f);
        m.at<int32_t>(kCurrentFleet) = f;
        fleet_add_one_unit(game, f, 0x2b);
        fleet_add_one_unit(game, f, 0x2b);
        if (!net || e != 5)
            fleet_add_one_unit(game, f, 0x2b);
        if (!net && human) {
            if (difficulty == 1) {
                fleet_add_one_unit(game, f, 0x2b);
                fleet_add_one_unit(game, f, 0x2c);
                fleet_add_one_unit(game, f, 0x2d);
            } else if (difficulty == 2) {
                fleet_add_one_unit(game, f, 0x2b);
                fleet_add_one_unit(game, f, 0x2c);
            }
        }
        add_unit_to_fleet(game, f, 0x2a, 8);
        add_unit_to_fleet(game, f, 0x29, 2);
        if (e == g::Player_EmpireID(m))
            m.at<int32_t>(0x982960) = planet; // g_CurrentPlanetID
    }
    for (int i = 1; i <= 8; i++) {
        const uint32_t name_ptr = m.at<uint32_t>(0x6dc904 + static_cast<uint32_t>(i - 1) * 4); // g_TraderFleetNames
        const int y = game.rng.draw(1, -250, 250);
        const int x = game.rng.draw(1, -250, 250);
        const int f = create_new_fleet(game, mem_cstr(m, name_ptr, 64), 9, 10000 + i, static_cast<float>(x),
                                       static_cast<float>(y), 5.0f);
        m.at<int32_t>(kCurrentFleet) = f;
        game.fleets.at(static_cast<std::size_t>(f))[0x53] &= 0xf7;
        fleet_add_one_unit(game, f, 8);
    }
}

void fleet_set_order(Game& game, int fleet, int order, int kind, uint32_t target, uint32_t target2)
{
    auto& m = game.mem;
    uint8_t* f = game.fleet(fleet);
    if (order == 13 || order == 14) {
        if (field<int16_t>(f, 0x40) == 1 && field<int16_t>(f, 0x42) == 0) {
            game.not_ported("Fleet_AddWaypoint");
            if (order == 14)
                field<uint8_t>(f, 0x52) |= 2;
            return;
        }
        order = 1;
    }
    uint8_t flags = field<uint8_t>(f, 0x52);
    const uint32_t owner = field<uint8_t>(f, 0x15);
    if (flags & 8)
        m.at<int32_t>(0x99c434 + owner * 4)++; // g_EmpireTotalColonizers
    flags &= 0xf7;
    if (flags & 0x10)
        m.at<int32_t>(0x990ab4 + owner * 4)++; // g_EmpireTotalTerraformers
    flags &= 0xef;
    field<uint8_t>(f, 0x52) = flags;
    if (m.at<uint8_t>(0x992d34 + owner) == 1) // g_EmpireControllerType_Array: human
        field<uint8_t>(f, 0x52) = flags & 0xdf;
    if (field<int16_t>(f, 0x4e) + field<int16_t>(f, 0x4c) == field<int32_t>(f, 0x54))
        field<uint8_t>(f, 0x52) &= 0xdf;
    field<int16_t>(f, 0x40) = static_cast<int16_t>(order);
    field<int16_t>(f, 0x42) = static_cast<int16_t>(kind);
    field<uint32_t>(f, 0x44) = target;
    field<uint32_t>(f, 0x48) = target2;
    if (fleet > 0 && fleet <= m.at<int32_t>(kFleetCount) && field<int16_t>(f, 0x50) != 0) {
        field<int16_t>(f, 0x50) = 0;
        field<uint8_t>(f, 0x52) &= 0xfd;
        game.not_ported("Waypoint_FreeChain (a fleet's waypoints, g_FleetWaypoints)");
    }
}

void fleet_next_waypoint(Game& game, int fleet)
{
    uint8_t* f = game.fleet(fleet);
    if (field<int16_t>(f, 0x50) != 0 && field<int16_t>(f, 0x40) == 1 && field<int16_t>(f, 0x42) == 0) {
        game.not_ported("Fleet_PopWaypoint");
        return;
    }
    fleet_stop(game, fleet);
}

// Fleet_Delete (0x51d7f0). The record pointer is taken on entry and the owner read
// again at the end: when removing the last ship deletes the fleet already
// (Fleet_RemoveUnit -> Fleet_Delete, computer empires), the outer call lowers
// g_Empire_FleetCount[0xff] (0x96e7bc, inside g_EmpireDiscoveryMatrix). Kept.
void fleet_delete(Game& game, int fleet)
{
    auto& m = game.mem;
    if (field<uint8_t>(game.fleet(fleet), 0x15) == 0xff || (field<uint8_t>(game.fleet(fleet), 0x53) & 4))
        return;
    const float self = static_cast<float>(fleet);
    for (int i = 1; i <= m.at<int32_t>(kFleetCount); i++) { // fleets attacking it stop
        uint8_t* g = game.fleet(i);
        if (field<uint8_t>(g, 0x15) != 0xff && field<int16_t>(g, 0x40) > 0 && field<int16_t>(g, 0x42) == 2 &&
            field<float>(g, 0x44) == self)
            fleet_stop(game, i);
    }
    for (int i = 1; i <= m.at<int32_t>(kFleetUnitCount); i++) {
        uint8_t* u = game.fleet_unit(i);
        if (field<int16_t>(u, 0) == fleet && field<int16_t>(u, 2) != 0x7fff)
            fleet_remove_unit(game, i);
    }
    for (int s = 1; s <= m.at<int32_t>(kTankStackCount); s++) {
        const uint32_t st = kTankStacks + static_cast<uint32_t>(s) * 8;
        if (m.at<int16_t>(st) == fleet && m.at<int16_t>(st + 2) != 0x7fff)
            throw std::logic_error("Fleet_Delete: a fleet with tanks (Tanks_Remove) is not ported yet");
    }
    uint8_t* f = game.fleet(fleet);
    const uint8_t owner = field<uint8_t>(f, 0x15);
    field<uint8_t>(f, 0x15) = 0xff;
    m.at<int32_t>(0x96e3c0 + static_cast<uint32_t>(owner) * 4)--; // g_Empire_FleetCount
    if (m.at<int32_t>(kCurrentFleet) == fleet) {
        if (m.at<uint8_t>(0x96e31c) && m.at<int32_t>(0x99658c) == 0x16) // g_TextEdit_Active, g_TextEdit_FieldID
            m.at<uint8_t>(0x96e31c) = 0;
        if (m.at<uint8_t>(0xb821e8)) // g_FleetPanel_Open
            game.not_ported("Fleet_Delete: closing the fleet panel (Starmap_RestorePanelCamera)");
    }
    if (m.at<int32_t>(0x99c008) == 2 && m.at<uint8_t>(0x96f4f0) &&
        (m.at<int32_t>(0x99beec) == fleet || m.at<int32_t>(0x99bee8) == fleet))
        game.not_ported("Fleet_Delete: closing the transfer screen (Starmap_RestorePanelCamera)");
}

int find_nearest_planet_to_fleet(Game& game, int fleet, float max_dist, bool same_owner, bool no_ground_war)
{
    auto& m = game.mem;
    uint8_t* f = game.fleet(fleet);
    const float x = field<float>(f, 0x30), y = field<float>(f, 0x34);
    const uint8_t owner = field<uint8_t>(f, 0x15);
    int best = 0;
    if (owner > 0)
        for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) {
            const uint32_t rec = g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize; // +0x20 owner, +0x18/+0x1c x, y
            if (same_owner && m.at<uint8_t>(rec + 0x20) != owner)
                continue;
            const double dx = std::fabs(static_cast<double>(x) - m.at<float>(rec + 0x18));
            const float d = static_cast<float>(std::fabs(static_cast<double>(y) - m.at<float>(rec + 0x1c)) + dx);
            if (d < max_dist) {
                max_dist = d;
                best = p;
            }
        }
    if (m.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(best) * g::kPlanetRecordSize + 0x64) && no_ground_war)
        best = 0; // g_Planet_GroundWarOn
    return best;
}

int find_nearest_fleet_to_planet(Game& game, int planet, float max_dist, bool same_owner, bool idle, bool has_room,
                                 bool not_in_battle, int preferred)
{
    auto& m = game.mem;
    const uint32_t rec = g::kPlanetRecords + static_cast<uint32_t>(planet) * g::kPlanetRecordSize;
    const float px = m.at<float>(rec + 0x18), py = m.at<float>(rec + 0x1c);
    const float as_float = static_cast<float>(planet);
    auto qualifies = [&](uint8_t* f) {
        const uint8_t owner = field<uint8_t>(f, 0x15);
        if (owner == 0xff || owner == 0)
            return false;
        if (same_owner && m.at<uint8_t>(rec + 0x20) != owner)
            return false;
        if (idle && field<int16_t>(f, 0x40) != 0 &&
            !(field<int16_t>(f, 0x40) == 1 && field<int16_t>(f, 0x42) == 1 && field<float>(f, 0x44) == as_float))
            return false;
        if (has_room && field<int32_t>(f, 0x5c) >= field<int32_t>(f, 0x78))
            return false;
        return (field<uint8_t>(f, 0x52) & 0x18) == 0;
    };
    auto dist = [&](uint8_t* f) {
        const double dy = std::fabs(static_cast<double>(py) - field<float>(f, 0x34));
        return static_cast<float>(std::fabs(static_cast<double>(px) - field<float>(f, 0x30)) + dy);
    };
    if (preferred > 0) {
        uint8_t* f = game.fleet(preferred);
        if (qualifies(f) && !(not_in_battle && (field<uint8_t>(f, 0x52) & 1)) && dist(f) < max_dist)
            return preferred;
    }
    int best = 0;
    for (int i = 1; i <= m.at<int32_t>(kFleetCount); i++) {
        uint8_t* f = game.fleet(i);
        if (!qualifies(f))
            continue;
        if (best != 0 && field<int16_t>(f, 0x40) != 0)
            continue;
        if (not_in_battle && (field<uint8_t>(f, 0x52) & 1))
            continue;
        const float d = dist(f);
        if (d < max_dist) {
            max_dist = d;
            best = i;
        }
    }
    return best;
}

} // namespace ig2
