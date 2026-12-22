#include "core/fleets.h"

#include "core/story_globals.h"

#include "core/ai_daily.h"
#include "core/colonies.h"
#include "core/game.h"
#include "core/grwar.h"
#include "core/globals.h"

#include <bit>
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

const std::string& default_fleet_name(const Game& game)
{
    static const std::string before_texts = "-Fleet";
    const std::string& t = game.text.get(0x11, 5, 0x2e);
    return game.text_loaded ? t : before_texts;
}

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
    const bool other_name = std::strcmp(reinterpret_cast<const char*>(f), default_fleet_name(game).c_str()) != 0;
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
    auto& m = game.mem;
    const int owner = fleet < 1 ? static_cast<int>(m.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(-fleet) * g::kPlanetRecordSize + 0x20))
                                : game.fleet(fleet)[0x15];
    int16_t kind;
    std::memcpy(&kind, game.design(owner, design) + 0x16, 2);
    if (kind < 2 && fleet < 1) // (a ship design for a planet: nothing)
        return;
    tanks_add(game, fleet, design, count);
    if (fleet < 0) {
        for (int i = 0; i < count; i++)
            update_planet_unit_counts(game, design, -fleet);
        rearrange_tank_groups(game, -fleet, owner);
    }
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
        const std::string name = human ? mem_cstr(m, 0x6dd78c, 64) : default_fleet_name(game);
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

namespace {

// A g_FleetWaypoints record (0xc bytes): x, y (floats) and the next record's index
// (int16 at +8: 0 ends the chain, -1 marks a free record). Record 0 is not used.
std::array<uint8_t, 0xc>& waypoint(Game& game, int i)
{
    return game.fleet_waypoints.at(static_cast<std::size_t>(i));
}
int16_t& waypoint_next(Game& game, int i)
{
    return *reinterpret_cast<int16_t*>(waypoint(game, i).data() + 8);
}

// Waypoint_Alloc (0x51dfd0): the first free record of 1..g_FleetWaypointCount, else
// a new one at the end (next = -1). The array grows by 0x1fe records once the count
// reaches its size - 3; the new array gets records 1..count copied.
int waypoint_alloc(Game& game)
{
    auto& m = game.mem;
    int32_t& count = m.at<int32_t>(0x9930cc); // g_FleetWaypointCount
    int32_t& size = m.at<int32_t>(0x99ca78);  // g_FleetWaypointAlloc
    for (int i = 1; i <= count; i++)
        if (waypoint_next(game, i) == -1)
            return i;
    if (size - 3 <= count) {
        std::vector<std::array<uint8_t, 0xc>> grown(static_cast<std::size_t>(size + 0x1fe));
        for (int i = 1; i <= count; i++)
            grown[static_cast<std::size_t>(i)] = waypoint(game, i);
        game.fleet_waypoints = std::move(grown);
        size += 0x1fe;
        game.heap_pointer(0x99ca74, true); // g_FleetWaypoints
    }
    count++;
    waypoint_next(game, count) = -1;
    return count;
}

// Waypoint_FreeChain (0x51e0c0)(record): the record and those after it marked free;
// a record already free is only logged ("Clearing empty waypoint").
void waypoint_free_chain(Game& game, int i)
{
    const int16_t next = waypoint_next(game, i);
    if (next < 0)
        return;
    if (next != 0)
        waypoint_free_chain(game, next);
    waypoint_next(game, i) = -1;
}

// Fleet_AddWaypoint (0x51e100)(fleet, x, y): a fleet with an order (meant to be
// moving to a point) gets the point at the end of its chain (+0x50 the first record);
// an idle fleet is sent to the point instead.
void fleet_add_waypoint(Game& game, int fleet, uint32_t x, uint32_t y)
{
    if (field<int16_t>(game.fleet(fleet), 0x40) == 0) {
        fleet_set_order(game, fleet, 1, 0, x, y);
        return;
    }
    // (an order other than 1 to a point is only logged: "Invalid FlottaAddWaypoint call")
    const int16_t head = field<int16_t>(game.fleet(fleet), 0x50);
    int rec;
    if (head == 0) {
        rec = waypoint_alloc(game);
        field<int16_t>(game.fleet(fleet), 0x50) = static_cast<int16_t>(rec);
    } else {
        int last = -1, i = head;
        while (i > 0) {
            last = i;
            i = waypoint_next(game, i);
        }
        if (last < 0)
            throw std::logic_error("Fleet_AddWaypoint: a fleet's chain starts with a free record (the original writes through its x)");
        // (a chain ending in a free record is logged: "Waypoint list damaged")
        rec = waypoint_alloc(game);
        waypoint_next(game, last) = static_cast<int16_t>(rec);
    }
    waypoint_next(game, rec) = 0;
    std::memcpy(waypoint(game, rec).data(), &x, 4);
    std::memcpy(waypoint(game, rec).data() + 4, &y, 4);
}

// Fleet_PopWaypoint (0x51e1d0): the fleet's first record leaves the chain. Without
// the patrol flag (+0x52 bit 1) it is freed. On a patrol it gets the fleet's
// position and goes to the end of the chain, so the fleet comes back here; but when
// it was the last record it is not put back anywhere (next 0, not free): the patrol
// ends after this leg and the record stays used for good.
void fleet_pop_waypoint(Game& game, int fleet)
{
    uint8_t* f = game.fleet(fleet);
    const int16_t head = field<int16_t>(f, 0x50);
    if (head == 0)
        return;
    const int16_t next = waypoint_next(game, head);
    field<int16_t>(f, 0x50) = next;
    if (!(field<uint8_t>(f, 0x52) & 2)) {
        waypoint_next(game, head) = -1;
        return;
    }
    waypoint_next(game, head) = 0;
    if (next != 0) {
        int last = next;
        while (waypoint_next(game, last) != 0)
            last = waypoint_next(game, last);
        waypoint_next(game, last) = head;
    }
    std::memcpy(waypoint(game, head).data(), f + 0x30, 8);
}

} // namespace

void fleet_set_order(Game& game, int fleet, int order, int kind, uint32_t target, uint32_t target2)
{
    auto& m = game.mem;
    uint8_t* f = game.fleet(fleet);
    if (order == 13 || order == 14) {
        if (field<int16_t>(f, 0x40) == 1 && field<int16_t>(f, 0x42) == 0) {
            fleet_add_waypoint(game, fleet, target, target2);
            if (order == 14)
                field<uint8_t>(game.fleet(fleet), 0x52) |= 2;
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
    // the waypoints are dropped (+0x52 bit 1, the patrol, with them); a chain whose
    // first record is free is only logged ("Clearing empty waypoint") and left
    if (fleet > 0 && fleet <= m.at<int32_t>(kFleetCount) && field<int16_t>(f, 0x50) != 0) {
        const int16_t head = field<int16_t>(f, 0x50);
        field<int16_t>(f, 0x50) = 0;
        field<uint8_t>(f, 0x52) &= 0xfd;
        const int16_t next = waypoint_next(game, head);
        if (next < 0)
            return;
        if (next != 0)
            waypoint_free_chain(game, next);
        waypoint_next(game, head) = -1;
    }
}

void fleet_next_waypoint(Game& game, int fleet)
{
    uint8_t* f = game.fleet(fleet);
    if (field<int16_t>(f, 0x50) != 0 && field<int16_t>(f, 0x40) == 1 && field<int16_t>(f, 0x42) == 0) {
        std::memcpy(f + 0x44, waypoint(game, field<int16_t>(f, 0x50)).data(), 8);
        fleet_pop_waypoint(game, fleet);
        return;
    }
    fleet_stop(game, fleet);
}

// Fleet_Delete (0x51d7f0). The record pointer is taken on entry and the owner read
// again at the end: when removing the last ship deletes the fleet already
// (Fleet_RemoveUnit -> Fleet_Delete, computer empires), the outer call lowers
// g_Empire_FleetCount[0xff] (0x96e7bc, inside g_EmpireDiscoveryMatrix). Kept.
void starmap_restore_panel_camera(Game& game)
{
    auto& m = game.mem;
    if (!m.at<uint8_t>(g_Starmap_PanelCameraMoved))
        return;
    m.at<float>(g_Starmap_CameraTargetX) = m.at<float>(g_Starmap_SavedCameraX);
    m.at<float>(g_Starmap_GlideStartZoom) = m.at<float>(g_Starmap_ZoomTarget);
    m.at<float>(g_Starmap_CameraTargetY) = m.at<float>(g_Starmap_SavedCameraY);
    m.at<float>(g_Starmap_ZoomTarget) = m.at<float>(g_Starmap_SavedZoom);
    m.at<uint8_t>(g_Starmap_CameraGliding) = 1;
    m.at<int32_t>(g_Starmap_CameraGlideTicks) = 8;
    m.at<float>(g_Starmap_RotationTarget) = m.at<float>(g_Starmap_SavedRotation);
    m.at<float>(g_Starmap_TiltTarget) = m.at<float>(g_Starmap_SavedTilt);
    m.at<uint8_t>(g_Starmap_PanelCameraMoved) = 0;
    m.at<uint8_t>(g_Game_InitializationComplete) = 1;
    // (PlayClickSound(5))
}

void transfer_screen_gone(Game& game)
{
    auto& m = game.mem;
    m.at<uint8_t>(g_Transfer_Open) = 0;
    m.at<uint8_t>(g_Transfer_GroupsChanged) = 1;
    m.at<uint8_t>(g_Transfer_ModelsReady) = 0;
    m.at<uint8_t>(g_Transfer_GroupsBuilt) = 0;
    starmap_restore_panel_camera(game);
}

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
            tanks_delete(game, fleet, m.at<int16_t>(st + 2), m.at<int32_t>(st + 4));
    }
    uint8_t* f = game.fleet(fleet);
    const uint8_t owner = field<uint8_t>(f, 0x15);
    field<uint8_t>(f, 0x15) = 0xff;
    m.at<int32_t>(0x96e3c0 + static_cast<uint32_t>(owner) * 4)--; // g_Empire_FleetCount
    if (m.at<int32_t>(kCurrentFleet) == fleet) {
        if (m.at<uint8_t>(0x96e31c) && m.at<int32_t>(0x99658c) == 0x16) // g_TextEdit_Active, g_TextEdit_FieldID
            m.at<uint8_t>(0x96e31c) = 0;
        if (m.at<uint8_t>(g_FleetPanel_Open)) {
            m.at<uint8_t>(g_FleetPanel_Open) = 0;
            m.at<uint8_t>(g_FleetPanel_GroupsChanged) = 1;
            m.at<uint8_t>(g_FleetPanel_ModelsReady) = 0;
            m.at<uint8_t>(g_FleetPanel_GroupsBuilt) = 0;
            starmap_restore_panel_camera(game);
        }
    }
    if (m.at<int32_t>(0x99c008) == 2 && m.at<uint8_t>(0x96f4f0) &&
        (m.at<int32_t>(0x99beec) == fleet || m.at<int32_t>(0x99bee8) == fleet))
        transfer_screen_gone(game);
}

void tanks_remove(Game& game, int owner, int design, int n)
{
    auto& m = game.mem;
    const int count = m.at<int32_t>(kTankStackCount);
    int slot = 0;
    for (int i = count; i > 0; i--) {
        const uint32_t st = kTankStacks + static_cast<uint32_t>(i) * 8;
        if (m.at<int16_t>(st + 2) == design && m.at<int16_t>(st) == owner)
            slot = i;
    }
    if (slot == 0)
        return;
    const uint32_t st = kTankStacks + static_cast<uint32_t>(slot) * 8;
    int32_t& have = m.at<int32_t>(st + 4);
    if (have < n) {
        game.not_ported("Tanks_Remove: GameAssert (not enough tanks)");
        n = have;
    }
    have -= n;
    if (have < 1)
        m.at<int16_t>(st + 2) = 0x7fff;
    unit_totals_add(game, owner, design, -n);
    fleet_changed(game, owner);
}

void tanks_delete(Game& game, int owner, int design, int n)
{
    tanks_remove(game, owner, design, n);
    if (owner < 0) {
        const int planet = -owner;
        const int empire = game.mem.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(planet) * g::kPlanetRecordSize + 0x20);
        for (int i = 0; i < n; i++)
            grwar_remove_one_tank(game, planet, design, empire);
    }
}

void transfer_units_between_fleets(Game& game, int from, int to, int design, int n)
{
    auto& m = game.mem;
    const uint8_t changed = m.at<uint8_t>(0x999f70); // g_FleetContentsChanged
    tanks_delete(game, from, design, n);
    if (from < 0)
        rearrange_tank_groups(game, -from,
                              m.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(-from) * g::kPlanetRecordSize + 0x20));
    add_unit_to_fleet(game, to, design, n);
    // the transfer screen: recount, and its contents changed unless the move is
    // between its two sides (then the flag from before the move is put back)
    const int a = m.at<int32_t>(0x99beec), b = m.at<int32_t>(0x99bee8); // g_Transfer_SideA / SideB
    m.at<uint8_t>(0x96e32c) = 1;                                       // g_Transfer_Recount
    uint8_t& flag = m.at<uint8_t>(0x999f70);
    if (from == a && to != b) {
        flag = 1;
        return;
    }
    if (from == b) {
        if (to != a) {
            flag = 1;
            return;
        }
    } else if (to != a) {
        flag = to != b ? changed : (from != a ? 1 : changed);
        return;
    }
    if (from != b) {
        flag = 1;
        return;
    }
    flag = to != b ? changed : (from != a ? 1 : changed);
}

void transfer_unit_design_to_fleet(Game& game, int entry, int to)
{
    auto& m = game.mem;
    uint8_t* u = game.fleet_unit(entry);
    const int design = field<int16_t>(u, 2), from = field<int16_t>(u, 0);
    if (design == 0x7fff)
        return;
    field<int16_t>(u, 0) = static_cast<int16_t>(to);
    fleet_totals_add_ships(game, from, design, -1);
    fleet_totals_add_ships(game, to, design, 1);
    const int a = m.at<int32_t>(0x99beec), b = m.at<int32_t>(0x99bee8); // g_Transfer_SideA / SideB
    if (from == a || from == b || to == a || to == b)
        m.at<uint8_t>(0x96e32c) = 1; // g_Transfer_Recount
    // g_FleetContentsChanged unless the move is between the transfer screen's sides
    const bool between = (from == a && to == b) || (from == b && to == a);
    if (!between && (from == a || from == b || to == a || to == b))
        m.at<uint8_t>(0x999f70) = 1;
    if (from == m.at<int32_t>(kCurrentFleet) || to == m.at<int32_t>(kCurrentFleet))
        m.at<uint8_t>(0x982d2c) = 1; // g_UI_PlayerFleetsChanged
}

void fleet_merge(Game& game, int a, int b)
{
    auto& m = game.mem;
    const int count = m.at<int32_t>(kFleetCount);
    if (a < 1 || a > count || b < 1 || b > count || a == b)
        return;
    if (m.at<uint8_t>(0x96e31c) && m.at<int32_t>(0x99658c) == 0x16 && // g_TextEdit_Active, g_TextEdit_FieldID
        (m.at<int32_t>(kCurrentFleet) == a || m.at<int32_t>(kCurrentFleet) == b))
        m.at<uint8_t>(0x96e31c) = 0;
    uint8_t* A = game.fleet(a);
    uint8_t* B = game.fleet(b);
    if (field<float>(A, 0x7c) < field<float>(B, 0x7c))
        field<float>(A, 0x7c) = field<float>(B, 0x7c);
    const std::string& unnamed = default_fleet_name(game);
    if (std::strcmp(reinterpret_cast<const char*>(A), unnamed.c_str()) == 0)
        std::strcpy(reinterpret_cast<char*>(A), reinterpret_cast<const char*>(B));
    if (field<int16_t>(A, 0x16) == 0)
        field<int16_t>(A, 0x16) = field<int16_t>(B, 0x16);
    else if (field<int16_t>(B, 0x16) != 0)
        game.not_ported("Fleet_Merge: LogCheckError (both fleets have a story id)");
    const bool named = std::strcmp(reinterpret_cast<const char*>(A), unnamed.c_str()) != 0;
    A[0x53] = static_cast<uint8_t>((A[0x53] & 0xf7) | (named ? 8 : 0));
    const float target = static_cast<float>(b);
    for (int i = 1; i <= m.at<int32_t>(kFleetCount); i++) { // fleets attacking b attack a
        uint8_t* g = game.fleet(i);
        if (field<uint8_t>(g, 0x15) == 0xff || i == a || i == b)
            continue;
        const int16_t order = field<int16_t>(g, 0x40);
        if (order > 0 && field<int16_t>(g, 0x42) == 2 && field<float>(g, 0x44) == target) {
            const uint8_t keep = field<uint8_t>(g, 0x52) & 0x20;
            fleet_set_order(game, i, order, 2, std::bit_cast<uint32_t>(static_cast<float>(a)), 0);
            g = game.fleet(i);
            field<uint8_t>(g, 0x52) = static_cast<uint8_t>((field<uint8_t>(g, 0x52) & 0xdf) | keep);
        }
    }
    for (int i = 1; i <= m.at<int32_t>(kFleetUnitCount); i++) {
        const uint8_t* u = game.fleet_unit(i);
        if (field<int16_t>(const_cast<uint8_t*>(u), 0) == b && field<int16_t>(const_cast<uint8_t*>(u), 2) != 0x7fff)
            transfer_unit_design_to_fleet(game, i, a);
    }
    for (int s = 1; s <= m.at<int32_t>(kTankStackCount); s++) {
        const uint32_t st = kTankStacks + static_cast<uint32_t>(s) * 8;
        if (m.at<int16_t>(st) == b && m.at<int16_t>(st + 2) != 0x7fff)
            transfer_units_between_fleets(game, b, a, m.at<int16_t>(st + 2), m.at<int32_t>(st + 4));
    }
    A = game.fleet(a);
    B = game.fleet(b);
    const uint8_t owner = field<uint8_t>(B, 0x15);
    field<uint8_t>(B, 0x15) = 0xff;
    m.at<int32_t>(0x96e3c0 + static_cast<uint32_t>(owner) * 4)--; // g_Empire_FleetCount
    const int sa = m.at<int32_t>(0x99beec), sb = m.at<int32_t>(0x99bee8);
    if (m.at<int32_t>(0x99c008) == 2 && m.at<uint8_t>(0x96f4f0) && // the transfer screen
        ((sa == a && sb == b) || (sa == b && sb == a))) {
        m.at<uint8_t>(g_Transfer_Open) = 0;
        m.at<uint8_t>(g_Transfer_GroupsChanged) = 1;
        m.at<uint8_t>(g_Transfer_ModelsReady) = 0;
        m.at<uint8_t>(g_Transfer_GroupsBuilt) = 0;
    }
    if (m.at<uint8_t>(0x992d34 + field<uint8_t>(A, 0x15)) == 1) // g_EmpireControllerType: human
        field<uint8_t>(A, 0x52) &= 0xdf;
    if (field<int16_t>(A, 0x4e) + field<int16_t>(A, 0x4c) == field<int32_t>(A, 0x54))
        field<uint8_t>(A, 0x52) &= 0xdf;
    if (m.at<int32_t>(kCurrentFleet) == b)
        m.at<int32_t>(kCurrentFleet) = a;
    if (sa == b)
        m.at<int32_t>(0x99beec) = a;
    if (sb == b)
        m.at<int32_t>(0x99bee8) = a;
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

// Transfer_Close (0x5ade20): the fleet transfer window closes (screen code, no
// command). The starmap's current fleet moves to the side that still has ships, and
// in a single-player game an empty side of the player's (left by a split, 0x14) is
// deleted at once.
bool transfer_shows(Game& game, int fleet)
{
    auto& m = game.mem;
    return m.at<int32_t>(0x99c008) == 2 && m.at<uint8_t>(0x96f4f0) && // g_CurrentViewMode, g_Transfer_Open
           (m.at<int32_t>(0x99beec) == fleet || m.at<int32_t>(0x99bee8) == fleet);
}

void transfer_close(Game& game)
{
    auto& m = game.mem;
    if (!m.at<uint8_t>(0x96f4f0)) // g_Transfer_Open
        return;
    m.at<uint8_t>(0x96f4f0) = 0;
    m.at<uint8_t>(0xb821dc) = 1;
    m.at<uint8_t>(0xb821da) = 0; // g_Transfer_ModelsReady
    m.at<uint8_t>(0xb821db) = 0; // g_Transfer_GroupsBuilt
    const int a = m.at<int32_t>(0x99beec), b = m.at<int32_t>(0x99bee8); // g_Transfer_SideA, _SideB
    auto units = [&](int f) { return field<int32_t>(game.fleet(f), 0x54); };
    int32_t& cur = m.at<int32_t>(kCurrentFleet);
    if (units(cur) <= 0 && cur == b && a > 0)
        cur = a;
    if (units(cur) <= 0 && cur == a && b > 0)
        cur = b;
    if (m.at<uint8_t>(0x96e3bc) || m.at<uint8_t>(0x99c582)) // g_Transfer_WithPlanet, g_IsNetworkGame
        return;
    if (m.at<uint8_t>(0xbc81a4))
        game.not_ported("Transfer_Close: the tutorial's event 5");
    const int player = m.at<int32_t>(0x6d2c68); // g_Player_EmpireID
    if (game.fleet(a)[0x15] == player && units(a) <= 0)
        fleet_delete(game, a);
    if (game.fleet(b)[0x15] == player && units(b) <= 0)
        fleet_delete(game, b);
}

} // namespace ig2
