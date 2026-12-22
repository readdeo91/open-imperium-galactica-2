#include "core/ai_daily.h"

#include "core/ai.h"
#include "core/designs.h"
#include "core/empires.h"
#include "core/fleets.h"
#include "core/game.h"
#include "core/globals.h"
#include "core/trade.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace ig2 {

namespace {

template <class T> T& field(uint8_t* rec, int off) { return *reinterpret_cast<T*>(rec + off); }

// Image addresses (per empire e unless said otherwise).
constexpr uint32_t kOwner = 0x96f540;          // planet p's record from its owner byte: kOwner + p*0x188
constexpr uint32_t kRace = 0x96e438;           // g_Empire_Race: byte [e]
constexpr uint32_t kActive = 0x99c620;         // g_EmpireActiveFlags: byte [e]
constexpr uint32_t kController = 0x992d34;     // g_EmpireControllerType_Array: byte [e] (1 human)
constexpr uint32_t kDiscovery = 0x96e78c;      // g_EmpireDiscoveryMatrix: byte [e*19 + other]
constexpr uint32_t kRelation = 0x9fc175;       // g_DiplomacyMatrix_RelationType: byte [(e*19 + other)*38]
constexpr uint32_t kHomeX = 0x9ff6e8, kHomeY = 0x9ff734; // g_AI_HomeX/Y: int [e]
constexpr uint32_t kMainFleet = 0xa01590;      // g_AI_MainFleet: int [e]
constexpr uint32_t kMainPlanet = 0x9ff794;     // g_AI_MainPlanet: int [e]
constexpr uint32_t kWarState = 0xa03ae8;       // g_AI_WarState: int [e]
constexpr uint32_t kGlobalFlags = 0x9ff780;    // g_AI_GlobalFlags: byte [e] (wants colonizers)
constexpr uint32_t kBudgetPools = 0x982990;    // g_Empire_BudgetPools: double [e*6 + pool]
constexpr uint32_t kSpyRecords = 0x993f30;     // g_Spy_Records: 0x4c bytes [s + e*13]
constexpr uint32_t kSpySlots = 0x99036c;       // g_Empire_SpySlotCount: int [e]
constexpr uint32_t kMission = 0x6d3184;        // g_SpyMission table: 0x20 bytes per mission
constexpr uint32_t kItems = 0x982d38;          // research item i at kItems + i*0x114 (items 1..192)

struct Ai {
    Game& game;
    Memory& m;
    explicit Ai(Game& g) : game(g), m(g.mem) {}

    int empires() { return m.at<int32_t>(0x6d2cfc); }      // g_EmpireCount
    int majors() { return m.at<int32_t>(0x6d2cf8); }       // g_MajorEmpireCount
    int max_planets() { return m.at<int32_t>(0x6d2cf4); }  // g_MaxPlanets_Global
    int fleet_count() { return m.at<int32_t>(0x993a58); }  // g_FleetCount
    int unit_count() { return m.at<int32_t>(0x990004); }   // g_FleetUnitCount
    int stack_count() { return m.at<int32_t>(0x96df60); }  // g_TankStackCount
    int player() { return m.at<int32_t>(0x6d2c68); }
    int day() { return m.at<int32_t>(0x993f08); }
    bool network() { return m.at<uint8_t>(0x99c582) != 0; }
    double cd(uint32_t a) { return m.at<double>(a); }

    uint32_t pl(int p) { return kOwner + static_cast<uint32_t>(p) * 0x188; }
    template <class T> T& P(int p, int off) { return m.at<T>(pl(p) + static_cast<uint32_t>(off)); }
    uint8_t& owner(int p) { return P<uint8_t>(p, 0); }
    float px(int p) { return P<float>(p, -8); }
    float py(int p) { return P<float>(p, -4); }
    int16_t& knowledge(int p, int e) { return P<int16_t>(p, 0xb8 + e * 2); }

    uint8_t race(int e) { return m.at<uint8_t>(kRace + static_cast<uint32_t>(e)); }
    bool active(int e) { return m.at<uint8_t>(kActive + static_cast<uint32_t>(e)) != 0; }
    uint8_t controller(int e) { return m.at<uint8_t>(kController + static_cast<uint32_t>(e)); }
    template <class T> T& E(uint32_t base, int e, int size = sizeof(T))
    {
        return m.at<T>(base + static_cast<uint32_t>(e * size));
    }
    double& pool(int e, int k) { return m.at<double>(kBudgetPools + static_cast<uint32_t>(e * 6 + k) * 8); }
    uint8_t relation(int e, int other) { return m.at<uint8_t>(kRelation + static_cast<uint32_t>((e * 19 + other) * 38)); }

    // The production plan: 10 categories of 0x24 bytes per empire (0x18c bytes),
    // addressed from each category's Queued1 int (0x9ff820 for empire 0's first).
    uint32_t plan(int e, int c) { return 0x9ff820 + static_cast<uint32_t>(e * 0x18c + (c - 1) * 0x24); }
    int32_t& plan_queued(int e, int c, int k) { return m.at<int32_t>(plan(e, c) + static_cast<uint32_t>(k - 1) * 4); }
    int32_t& plan_units(int e, int c, int k) { return m.at<int32_t>(plan(e, c) - 0x10 + static_cast<uint32_t>(k - 1) * 4); }
    int32_t& plan_target(int e, int c) { return m.at<int32_t>(plan(e, c) - 8); }
    int16_t& plan_design(int e, int c, int k) { return m.at<int16_t>(plan(e, c) - 0x1a + static_cast<uint32_t>(k - 1) * 2); }

    uint8_t* design(int e, int d) { return game.design(e, d); }
    uint8_t* unit(int u) { return game.fleet_unit(u); }
    uint32_t stack(int s) { return 0x999fa0 + static_cast<uint32_t>(s) * 8; } // +0 holder, +2 design, +4 count

    // A spy slot's record from its state short (record +0x10).
    uint32_t spy(int e, int s) { return kSpyRecords + static_cast<uint32_t>(s + e * 13) * 0x4c + 0x10; }
    uint8_t mission_byte(int mission, int off) { return m.at<uint8_t>(kMission + static_cast<uint32_t>(mission * 0x20 + off)); }
    int32_t mission_int(int mission, int off) { return m.at<int32_t>(kMission + static_cast<uint32_t>(mission * 0x20 + off)); }
    uint8_t& item_status(int item, int e) { return m.at<uint8_t>(kItems + static_cast<uint32_t>(item * 0x114 + 0x45 + e)); }

    void pick_main_fleet_and_home();
    void process_production(int e);
    void process_research_and_spying(int e);
    void process_colonization(int e);
    void pick_research(int e);
    int spy_mission_chance(int e, int slot, int mission, int target);
    int spy_mission_value(int e, int slot, int mission, int target);
    bool spy_mission_target_valid(int e, int slot, int mission, int target, int a, int b);
    bool can_colonize_planet(int e, int p);
    int find_best_fleet_for_mission(int x, int y, int e);
    void transfer_unit_design_to_fleet(int entry, int to);
    int dispatch_colonization_fleet(int fleet, int planet);
    int find_best_terraform_fleet(int x, int y, int e);
    void dispatch_terraform_fleet(int fleet, int planet);
};

int production_class(int percent)
{
    if (percent <= 74)
        return 1;
    if (percent <= 99)
        return 2;
    if (percent <= 124)
        return 3;
    return percent > 149 ? 5 : 4;
}

} // namespace

bool can_colonize_planet(Game& game, int empire, int planet)
{
    return Ai(game).can_colonize_planet(empire, planet);
}

bool planet_has_info_tag(Game& game, int planet, int tag)
{
    for (int k = 1; k <= 5; k++)
        if (game.mem.at<int16_t>(kOwner + static_cast<uint32_t>(planet) * 0x188 + 0x148 + static_cast<uint32_t>(k) * 2) == tag)
            return true;
    return false;
}

int get_spy_mission_chance(Game& game, int empire, int slot, int mission, int target)
{
    Ai a(game);
    return a.spy_mission_chance(empire, slot, mission, target);
}

int planet_get_production_percent(Game& game, int planet)
{
    Ai a(game);
    int who = a.owner(planet);
    if (who == 0)
        who = a.player();
    int32_t bonus = 0;
    bool any = false; // Planet_HasAnyInfoTag (0x524b80)
    for (int k = 1; k <= 5; k++)
        any = any || a.P<int16_t>(planet, 0x148 + k * 2) != 0;
    if (!a.network() && any) {
        if (planet_has_info_tag(game, planet, 0xc3a) || planet_has_info_tag(game, planet, 0x1f41))
            bonus = 20;
        if (planet_has_info_tag(game, planet, 0x1f42))
            bonus = 10;
        if (planet_has_info_tag(game, planet, 0x91b))
            bonus = 15;
    }
    const float base = static_cast<float>(a.P<int32_t>(planet, 4)); // g_Planet_BaseProductionPercent
    const float factor = game.mem.at<float>(0x6bd0d8 + static_cast<uint32_t>(a.race(who)) * 4);
    return static_cast<int>(static_cast<double>(base) * factor + static_cast<float>(bonus));
}

int unit_get_sell_value(Game& game, int empire, int d)
{
    Ai a(game);
    uint8_t* D = a.design(empire, d);
    float div = 2.0f;
    if (field<uint8_t>(D, 0x36))
        div = 10.0f;
    if (a.m.at<int32_t>(0xba1444) && field<int32_t>(D, 0x44) == 5 && field<int16_t>(D, 0x40) == a.player())
        div = 0.5f; // g_Story_DestroyerDoublePrice
    const int32_t story = field<int32_t>(D, 0x80);
    if (story > 0x6a4 && story < 0xbb8 && story != 0x8fc && story != 0x8fd && story != 0x906 &&
        (story < 0x924 || story >= 0x938))
        return 0;
    if (div < 0.0f)
        return 0;
    return static_cast<int>(static_cast<double>(static_cast<float>(field<int32_t>(D, 0x24))) / div);
}

void fleet_remove_unit(Game& game, int u)
{
    Ai a(game);
    uint8_t* U = a.unit(u);
    const int f = field<int16_t>(U, 0);
    const int d = field<int16_t>(U, 2);
    if (d == 0x7fff)
        return;
    field<int16_t>(U, 2) = 0x7fff;
    fleet_totals_add_ships(game, f, d, -1);
    uint8_t* F = game.fleet(f);
    const int over = field<int32_t>(F, 0x5c) - field<int32_t>(F, 0x78); // tanks above the room
    for (int s = 1; s <= a.stack_count() && over > 0; s++) {
        const uint32_t S = a.stack(s);
        const int sd = a.m.at<int16_t>(S + 2);
        if (sd == 0x7fff || a.m.at<int16_t>(S) != f || field<uint8_t>(a.design(field<uint8_t>(F, 0x15), sd), 0x36))
            continue;
        // Kept: `over` is not lowered, so every stack of the fleet loses up to `over`.
        tanks_delete(game, f, sd, std::min(over, a.m.at<int32_t>(S + 4)));
    }
    if (f == a.m.at<int32_t>(0x99beec) || f == a.m.at<int32_t>(0x99bee8)) // g_Transfer_SideA/B
        a.m.at<uint8_t>(0x999f70) = 1;                                      // g_FleetContentsChanged
    if (f == a.m.at<int32_t>(0x990c24))                                     // g_Starmap_CurrentFleet
        a.m.at<uint8_t>(0x982d2c) = 1;                                      // g_UI_PlayerFleetsChanged
    if (field<int32_t>(F, 0x54) <= 0 && !(field<uint8_t>(F, 0x53) & 0x44)) {
        // The player's emptied fleet goes by command 0x1b at the next step (a human's
        // fleet is not deleted here), unless the transfer window shows it.
        if (field<uint8_t>(F, 0x15) == a.player() && !transfer_shows(game, f))
            game.send_ints(0x1b, a.player(), {f});
        if (a.controller(field<uint8_t>(F, 0x15)) != 1)
            fleet_delete(game, f);
    }
}

int find_building_by_owner_type_and_planet(Game& game, int stream, int owner, int planet, int kind, int& slot)
{
    Ai a(game);
    int found = 0, n = 0;
    slot = 0;
    for (int p = 1; p <= a.max_planets(); p++) {
        if ((planet != 0 && planet != p) || a.owner(p) != owner)
            continue;
        const int used = a.m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(p) * 4); // g_Planet_BuildingSlotsUsed
        for (int b = 1; b <= used; b++) {
            const BuildingRecord& r = game.buildings.at(static_cast<std::size_t>(p)).at(static_cast<std::size_t>(b));
            if (r.type() == 0 || r.get<uint16_t>(8) != 0)
                continue;
            if (kind != 0 && kind != a.m.at<uint8_t>(0x6a2288 + static_cast<uint32_t>(r.type()) * 0x24)) // g_BuildingTypeData
                continue;
            if (game.rng.draw(stream, 0, n) == 0) {
                found = p;
                slot = b;
            }
            n++;
        }
    }
    return found;
}

namespace {

// AI_PickMainFleetAndHome (0x4dbf00).
void Ai::pick_main_fleet_and_home()
{
    for (int e = 1; e <= empires(); e++) {
        if (!active(e))
            continue;
        float sx = 0, sy = 0;
        int n = 0;
        for (int p = 1; p <= max_planets(); p++)
            if (owner(p) == e) {
                sx = sx + px(p);
                sy = sy + py(p);
                n++;
            }
        if (n > 0) {
            const float fn = static_cast<float>(n);
            sx = sx / fn;
            sy = sy / fn;
        } else {
            sx = sy = 0;
        }
        E<int32_t>(kHomeX, e, 4) = static_cast<int32_t>(sx);
        E<int32_t>(kHomeY, e, 4) = static_cast<int32_t>(sy);
        int best = 0, strength = -1;
        for (int f = 1; f <= fleet_count(); f++) {
            uint8_t* F = game.fleet(f);
            if (field<uint8_t>(F, 0x15) == e && !(field<uint8_t>(F, 0x52) & 0x18) && field<int16_t>(F, 0x16) == 0 &&
                strength < field<int32_t>(F, 0x60)) {
                strength = field<int32_t>(F, 0x60);
                best = f;
            }
        }
        const uint8_t ctl = controller(e);
        int32_t& main = E<int32_t>(kMainFleet, e, 4);
        if (ctl != 1 && main > 0 && field<uint8_t>(game.fleet(main), 0x15) == e)
            field<uint8_t>(game.fleet(main), 0x53) &= 0xf7;
        main = best;
        field<uint8_t>(game.fleet(best), 0x52) &= 0xdf; // fleet 0 too when there is none
        if (best > 0 && ctl != 1) {
            // sprintf(g_Text_RaceFleetFormat (text 17 5 47), g_RaceName[race] (text 17 1 race+5)),
            // strncpy 20 chars into the name.
            const std::string& fmt = game.text.get(17, 5, 47);
            const std::string& race_name = game.text.get(17, 1, race(e) + 5);
            std::string name;
            const std::size_t at = fmt.find("%s");
            name = at == std::string::npos ? fmt : fmt.substr(0, at) + race_name + fmt.substr(at + 2);
            uint8_t* F = game.fleet(best);
            for (std::size_t k = 0; k < 0x14; k++)
                F[k] = k < name.size() ? static_cast<uint8_t>(name[k]) : 0;
            field<uint8_t>(F, 0x53) |= 8;
        }
        for (int j = 1; j <= empires(); j++)
            if (active(j) && m.at<uint8_t>(kDiscovery + static_cast<uint32_t>(e * 19 + j)))
                m.at<int32_t>(0x99045c + static_cast<uint32_t>(e * 19 + j) * 4)--; // g_Diplomacy_PeaceDaysLeft
    }
}

// AI_ProcessProduction (0x4daeb0).
void Ai::process_production(int e)
{
    for (int c = 1; c <= 10; c++) {
        const int first = m.at<uint8_t>(0x6e1304 + static_cast<uint32_t>(c)); // g_AI_ProdCategory_FirstTarget
        const int last = m.at<uint8_t>(0x6e1310 + static_cast<uint32_t>(c));  // g_AI_ProdCategory_LastTarget
        plan_units(e, c, 1) = 0;
        plan_queued(e, c, 1) = 0;
        plan_units(e, c, 2) = 0;
        plan_queued(e, c, 2) = 0;
        plan_target(e, c) = 0;
        int16_t d1 = 0, d2 = 0; // the last positive design target of the category's chassis
        for (int t = first; t <= last; t++) {
            const int16_t v = m.at<int16_t>(0x9fbbbc + static_cast<uint32_t>(e * 25 + t) * 2); // g_AI_DesignTarget_Primary
            if (v > 0)
                d1 = v;
        }
        for (int t = first; t <= last; t++) {
            const int16_t v = m.at<int16_t>(0xa01674 + static_cast<uint32_t>(e * 25 + t) * 2); // ..._Secondary
            if (v > 0)
                d2 = v;
        }
        plan_design(e, c, 1) = d1;
        plan_design(e, c, 2) = d2;
        const uint8_t kind = m.at<uint8_t>(0x6e12f8 + static_cast<uint32_t>(c)); // g_AI_ProdCategory_Kind
        if (kind != 1 && kind != 2)
            continue;
        for (int k = 1; k <= 2; k++) {
            const int d = plan_design(e, c, k);
            int queued = 0;
            const int slot0 = field<int16_t>(design(e, d), 0x16) - 1; // ships queue 0x58.., tanks 0x60..
            if (d > 0)
                for (int p = 1; p <= max_planets(); p++)
                    if (owner(p) == e)
                        for (int s = 0; s < 4; s++)
                            queued += P<int16_t>(p, 0x58 + slot0 * 8 + s * 2) == d;
            plan_queued(e, c, k) = queued;
            int units = 0;
            for (int u = 1; u <= unit_count(); u++)
                if (field<int16_t>(unit(u), 2) == d && field<uint8_t>(game.fleet(field<int16_t>(unit(u), 0)), 0x15) == e)
                    units++;
            for (int s = 1; s <= stack_count(); s++) {
                if (m.at<int16_t>(stack(s) + 2) != d)
                    continue;
                const int holder = m.at<int16_t>(stack(s));
                const int who = holder > 0 ? field<uint8_t>(game.fleet(holder), 0x15) : owner(-holder);
                if (who == e)
                    units += m.at<int32_t>(stack(s) + 4);
            }
            plan_units(e, c, k) = units;
        }
    }
    plan_target(e, 1) = 0;
    plan_target(e, 4) = 0;
    plan_target(e, 2) = 0;
    plan_target(e, 3) = m.at<uint8_t>(kGlobalFlags + static_cast<uint32_t>(e)) ? 1 : 0;
    const int main = E<int32_t>(kMainPlanet, e, 4);
    for (int p = 1; p <= max_planets(); p++) {
        if (owner(p) != e)
            continue;
        P<uint8_t>(p, 0x8c) = p == main ? 0 : static_cast<uint8_t>(main); // g_Planet_RedirectTarget
        int ship = plan_design(e, 8, 1), ship2 = plan_design(e, 10, 1);
        if (plan_queued(e, 10, 1) + plan_units(e, 10, 1) > plan_queued(e, 10, 2) + plan_units(e, 10, 2) &&
            plan_design(e, 10, 2) > 0)
            ship2 = plan_design(e, 10, 2);
        if (P<int16_t>(p, 0x58) == 0 && P<int32_t>(p, 0x50) > 0) {
            if ((E<int32_t>(kWarState, e, 4) <= 2 || game.rng.draw(10, 1, 3) == 1) && p == E<int32_t>(kMainPlanet, e, 4))
                for (int c = 1; c <= 10; c++)
                    if (m.at<uint8_t>(0x6e12f8 + static_cast<uint32_t>(c)) == 1 && plan_design(e, c, 1) > 0 &&
                        plan_target(e, c) > plan_units(e, c, 1) + plan_queued(e, c, 1)) {
                        ship = plan_design(e, c, 1);
                        ship2 = 0;
                    }
            const uint8_t flag = field<uint8_t>(design(e, ship), 0x36) ? 3 : 1;
            P<int16_t>(p, 0x58) = static_cast<int16_t>(ship);
            P<uint8_t>(p, 0x68) = flag;
            P<uint8_t>(p, 0x70) = 0;
            P<uint8_t>(p, 0x8d) = 0;
            P<int16_t>(p, 0x5a) = static_cast<int16_t>(ship2);
            P<uint8_t>(p, 0x69) = 1;
            P<uint8_t>(p, 0x71) = 0;
            P<uint8_t>(p, 0x8e) = 0;
            P<int32_t>(p, 0x80) = field<int32_t>(design(e, P<int16_t>(p, 0x58)), 0x20);
            P<uint8_t>(p, 0x88) = 0;
            if (p == m.at<int32_t>(0x982960)) { // g_CurrentPlanetID
                if (m.at<uint8_t>(0xb49fe0))    // g_Starmap_ShipModelShown
                    m.at<uint8_t>(0xb7bb70) = 1;
                if (m.at<uint8_t>(0x9965bc) && ship > 0) { // g_Starmap_BuildPanelOpen
                    m.at<uint8_t>(0xad6b08) = 1;
                    m.at<int32_t>(0xb80740) = 0;
                }
            }
        }
        int tank = plan_design(e, 6, 1);
        if (plan_queued(e, 6, 1) + plan_units(e, 6, 1) > plan_queued(e, 6, 2) + plan_units(e, 6, 2) &&
            plan_design(e, 6, 2) > 0)
            tank = plan_design(e, 6, 2);
        if (P<int16_t>(p, 0x60) == 0 && P<int32_t>(p, 0x38) < 10 && P<int32_t>(p, 0x54) > 0) {
            P<int16_t>(p, 0x60) = static_cast<int16_t>(tank);
            P<uint8_t>(p, 0x6c) = 1;
            P<uint8_t>(p, 0x74) = 0;
            P<uint8_t>(p, 0x91) = 0;
            P<int32_t>(p, 0x84) = field<int32_t>(design(e, P<int16_t>(p, 0x60)), 0x20);
            P<uint8_t>(p, 0x89) = 0;
            if (p == m.at<int32_t>(0x982960)) {
                if (m.at<uint8_t>(0xb0e258)) // g_Starmap_TankModelShown
                    m.at<uint8_t>(0xad3e90) = 1;
                if (m.at<uint8_t>(0x9965bc) && tank > 0) {
                    m.at<uint8_t>(0xb7bba8) = 1;
                    m.at<int32_t>(0xaecaf4) = 0;
                }
            }
        }
    }
    // Day 20: the ships of the weakest class (design +0x3c * 100, 0..16) are sold
    // when that class holds less than a tenth of the fleets' strength.
    std::array<int32_t, 17> strength{};
    int32_t total = 0;
    auto plain = [](uint8_t* D) {
        return !field<uint8_t>(D, 0x34) && !field<uint8_t>(D, 0x35) && !field<uint8_t>(D, 0x37) && !field<uint8_t>(D, 0x38);
    };
    auto ship_class = [](uint8_t* D) {
        const int c = static_cast<int>(static_cast<double>(field<float>(D, 0x3c)) * 100.0f + 0.5);
        return std::clamp(c, 0, 16);
    };
    if (day() == 20)
        for (int u = 1; u <= unit_count(); u++) {
            const int d = field<int16_t>(unit(u), 2);
            if (d == 0x7fff || field<uint8_t>(game.fleet(field<int16_t>(unit(u), 0)), 0x15) != e)
                continue;
            uint8_t* D = design(e, d);
            if (!plain(D))
                continue;
            const int c = ship_class(D);
            const int32_t v = static_cast<int32_t>(
                std::sqrt(static_cast<double>(field<int32_t>(D, 0x30) * field<int32_t>(D, 0x2c))));
            strength[static_cast<std::size_t>(c)] += v;
            total += v;
        }
    int weakest = 0;
    for (int c = 16; c >= 1; c--)
        if (strength[static_cast<std::size_t>(c)] > 0)
            weakest = c;
    if (weakest > 0 && static_cast<double>(total) * cd(0x67e488) > static_cast<double>(strength[static_cast<std::size_t>(weakest)]))
        for (int u = 1; u <= unit_count(); u++) {
            const int d = field<int16_t>(unit(u), 2);
            if (d == 0x7fff)
                continue;
            uint8_t* F = game.fleet(field<int16_t>(unit(u), 0));
            if (field<uint8_t>(F, 0x15) != e || field<int16_t>(F, 0x16) != 0)
                continue;
            uint8_t* D = design(e, d);
            if (!plain(D) || ship_class(D) != weakest)
                continue;
            add_empire_money(game, e, 0, static_cast<double>(unit_get_sell_value(game, e, d))); // AddEmpireMoney_Logged
            fleet_remove_unit(game, u);
        }
}

// GetSpyMissionChance (0x59e860)(empire, slot, mission, target).
int Ai::spy_mission_chance(int e, int slot, int mission, int target)
{
    float mult = race(e) == 3 ? 2.0f : 1.0f;
    if (m.at<int32_t>(0x712668) == 1 && !network() && controller(e) == 1) // g_Difficulty
        mult = mult + mult;
    const uint8_t inf = m.at<uint8_t>(spy(e, slot) + 0x21);
    const uint8_t lo = mission_byte(mission, 0x15), full = mission_byte(mission, 0x16), top = mission_byte(mission, 0x17);
    int chance;
    if (inf < lo) {
        chance = 0;
    } else if (inf >= full) {
        chance = static_cast<int>(static_cast<double>(static_cast<float>(top)) * mult);
    } else {
        float r = static_cast<float>(static_cast<float>(inf - lo + 1) / static_cast<float>(full - lo + 1));
        if (r > 1.0f)
            r = 1.0f;
        chance = static_cast<int>(static_cast<double>(static_cast<float>(top)) * r * mult);
    }
    if (chance > top + 10)
        chance = top + 10;
    if (chance > 90 && mission > 1)
        chance = 90;
    else if (chance > 100)
        chance = 100;
    if (mission_byte(mission, 0x1a)) // g_SpyMission_NoCountdown
        chance = 0;
    if (mission == 11) {
        if (target == 0 || m.at<int32_t>(0x9965c0 + static_cast<uint32_t>(target) * 4) != 0) { // g_Empire_HostageKind
            chance = 0;
        } else {
            if (network())
                return chance;
            if (target == 5)
                chance = 0;
        }
    }
    if (network())
        return chance;
    if (race(target) == 5)
        chance /= 2;
    return chance;
}

// CalculateSpyMissionValue (0x59ed70)(empire, slot, mission, target).
int Ai::spy_mission_value(int e, int, int mission, int target)
{
    int best = 0, v = 0;
    switch (mission) {
    case 1: { // the highest training level the empire's population points pay for
        int level = 1;
        for (int k = 1; k <= 5; k++)
            if (static_cast<double>(m.at<int32_t>(0x992c74 + static_cast<uint32_t>(e) * 4)) >=
                static_cast<double>(m.at<int32_t>(0x70a178 + static_cast<uint32_t>(k) * 4))) // g_SpyTraining_LevelCost
                level = k;
        return level;
    }
    case 6: { // a building type to sabotage
        static constexpr int kTypes[6] = {0, 0x61, 0x62, 0x63, 0x66, 0x68};
        return kTypes[game.rng.draw(4, 1, 5)];
    }
    case 7: // the target's best ship hull (design +0x48)
        for (int u = 1; u <= unit_count(); u++) {
            const int d = field<int16_t>(unit(u), 2);
            if (d == 0x7fff || field<uint8_t>(game.fleet(field<int16_t>(unit(u), 0)), 0x15) != target)
                continue;
            const int32_t h = field<int32_t>(design(target, d), 0x48);
            if (h > best)
                v = best = h;
        }
        return v;
    case 8: { // the target's research the empire lacks, by the empire's race priority
        const int r = race(e) <= 8 ? race(e) : 1;
        for (int i = 1; i <= 192; i++)
            if (item_status(i, e) < 5 && item_status(i, target) == 5) {
                const int s = 1000 - m.at<uint8_t>(kItems + static_cast<uint32_t>(i * 0x114 + 0xb7 + r));
                if (s > best) {
                    best = s;
                    v = i;
                }
            }
        return v;
    }
    case 9: // the target's most populated planet
        for (int p = 1; p <= max_planets(); p++)
            if (owner(p) == target && P<int32_t>(p, 8) > best) {
                v = p;
                best = P<int32_t>(p, 8);
            }
        return v;
    default:
        return 0;
    }
}

// IsSpyMissionTargetValid (0x59ea00)(empire, slot, mission, target, a, b).
bool Ai::spy_mission_target_valid(int e, int, int mission, int target, int a, int b)
{
    bool ok = !(mission_byte(mission, 0x18) && !active(target)); // g_SpyMission_HasEnemyTarget
    if (mission_int(mission, 0) == 1 && a > 0 && owner(a) != target)        // g_SpyMission_TargetKind
        return false;
    if (!ok)
        return false;
    switch (mission) {
    case 3: // a planet of the target the empire has not seen
        if (a != 0)
            return true;
        ok = false;
        for (int p = 1; p <= max_planets(); p++)
            if (owner(p) == target && knowledge(p, e) == 0)
                ok = true;
        return ok;
    case 4: // research the target has that the empire does not know of
        ok = false;
        for (int i = 1; i <= 192; i++)
            if (item_status(i, target) == 5 &&
                m.at<uint8_t>(kItems + static_cast<uint32_t>(i * 0x114 + 0xc0 + e * 9 + target)) == 0)
                ok = true;
        return ok;
    case 5: { // money
        const double money = get_empire_money(game, target, 0);
        if (money < cd(0x67e3b0))
            return false;
        return static_cast<int>(money / cd(0x67e3d0) / cd(0x67e3b0) * cd(0x67e3b0)) > 0;
    }
    case 6: { // a building to sabotage
        int slot;
        return find_building_by_owner_type_and_planet(game, 4, target, a, b, slot) > 0 ||
               find_building_by_owner_type_and_planet(game, 4, target, a, 0, slot) > 0 ||
               find_building_by_owner_type_and_planet(game, 4, target, 0, b, slot) > 0 ||
               find_building_by_owner_type_and_planet(game, 4, target, 0, 0, slot) > 0;
    }
    case 7:
        ok = false;
        for (int u = 1; u <= unit_count(); u++)
            if (field<int16_t>(unit(u), 2) != 0x7fff && field<uint8_t>(game.fleet(field<int16_t>(unit(u), 0)), 0x15) == target)
                ok = true;
        return ok;
    case 8:
        if (a == 0) {
            ok = false;
            for (int i = 1; i <= 192; i++)
                if (item_status(i, e) < 5 && item_status(i, target) == 5)
                    ok = true;
            return ok;
        }
        return item_status(a, e) < 5 && item_status(a, target) == 5;
    case 9:
        ok = false;
        for (int p = 1; p <= max_planets(); p++)
            if ((a == 0 || a == p) && owner(p) == target)
                ok = true;
        return ok;
    case 10: // the target has spies at home or training
        ok = false;
        for (int s = 1; s <= m.at<int32_t>(kSpySlots + static_cast<uint32_t>(target) * 4); s++) {
            const int16_t st = m.at<int16_t>(spy(target, s));
            if (st == 1 || st == 2)
                ok = true;
        }
        return ok;
    case 11:
        if (m.at<int32_t>(0x9965c0 + static_cast<uint32_t>(target) * 4) != 0)
            return false;
        return network() || target != 2;
    default:
        return true;
    }
}

// AI_ProcessResearchAndSpying (0x4db700): the spies' skill points, which spies to
// keep, and new missions.
void Ai::process_research_and_spying(int e)
{
    const int slots = m.at<int32_t>(kSpySlots + static_cast<uint32_t>(e) * 4);
    std::array<int32_t, 13> order{}, score{};
    std::array<uint8_t, 13> keep{};
    static constexpr uint8_t kKeptSkills[4] = {1, 0, 1, 0}, kOtherSkills[4] = {0, 1, 1, 0};
    int count = 0;
    for (int s = 1; s <= slots && m.at<int16_t>(spy(e, s)) > 0; s++) {
        count++;
        keep[static_cast<std::size_t>(s)] = 1;
        order[static_cast<std::size_t>(count)] = s;
        const uint32_t S = spy(e, s);
        score[static_cast<std::size_t>(s)] = m.at<uint8_t>(S + 0x21) * 2000 / (m.at<uint8_t>(S + 0x22) + 1);
    }
    if (count > m.at<int32_t>(0x9965e4 + static_cast<uint32_t>(e) * 4) || count >= 12) { // g_Empire_SpyLimit
        int worst = 0;
        int32_t low = 99999999;
        for (int s = 1; s <= slots && m.at<int16_t>(spy(e, s)) > 0; s++)
            if (m.at<int32_t>(spy(e, s) + 0x2c) < low) {
                low = m.at<int32_t>(spy(e, s) + 0x2c);
                worst = s;
            }
        if (worst > 0)
            m.at<int16_t>(spy(e, worst)) = 0;
    }
    for (int i = 1; i <= count - 1; i++)
        for (int j = i; j >= 1; j--)
            if (score[static_cast<std::size_t>(order[static_cast<std::size_t>(j)])] <
                score[static_cast<std::size_t>(order[static_cast<std::size_t>(j + 1)])])
                std::swap(order[static_cast<std::size_t>(j)], order[static_cast<std::size_t>(j + 1)]);
    auto drop = [&](int k) { keep[static_cast<std::size_t>(order[static_cast<std::size_t>(k)])] = 0; };
    if (count >= 2)
        drop(count);
    if (count >= 3)
        drop(count - 1);
    if (count >= 7)
        drop(count - 2);
    if (count >= 9)
        drop(count - 2); // kept: the same spy again (count - 3 meant)
    int best = 0;
    for (int s = 1; s <= slots && m.at<int16_t>(spy(e, s)) > 0; s++)
        if (keep[static_cast<std::size_t>(s)] &&
            (best == 0 || m.at<uint8_t>(spy(e, s) + 0x21) > m.at<uint8_t>(spy(e, best) + 0x21)))
            best = s;

    bool sent_other = false;   // a spy not kept was sent this day
    int target_empire = 0;     // kept from the last pick for later slots
    int arg_a = 0, arg_b = 0;  // the mission's arguments, kept between slots too
    for (int i = 1; i <= m.at<int32_t>(kSpySlots + static_cast<uint32_t>(e) * 4); i++) {
        const uint32_t S = spy(e, i);
        const int16_t state = m.at<int16_t>(S);
        if (state <= 0)
            return;
        if (state != 1 && !(state == 3 && m.at<int16_t>(S + 0xa) == 13))
            continue;
        const bool kept = keep[static_cast<std::size_t>(i)] != 0;
        while (m.at<int32_t>(S + 0x28) > 0) { // skill points: the lowest of skills 1/3 (kept) or 2/3
            int skill = 0;
            for (int k = 0; k < 4; k++)
                if ((kept ? kKeptSkills[k] : kOtherSkills[k]) &&
                    (skill == 0 || m.at<uint8_t>(S + 0x21 + static_cast<uint32_t>(k)) < m.at<uint8_t>(S + 0x20 + static_cast<uint32_t>(skill))))
                    skill = k + 1;
            m.at<int32_t>(S + 0x28)--;
            m.at<uint8_t>(S + 0x20 + static_cast<uint32_t>(skill))++;
        }
        int mission = 0;
        if (m.at<int32_t>(S + 0x2c) < 2000) {
            if (kept && i == best)
                mission = 1;
            if (!kept && !sent_other)
                mission = 1;
        }
        bool idle_path = false;
        if (i == best && game.rng.draw(10, 1, 500 - m.at<int32_t>(0x712668) * 200) <= 1 && !(pool(e, 4) < 0.0)) {
            int target = 0, pick_mission = 0, pick_a = 0, pick_b = 0;
            game.pick.reset();
            for (int j = 1; j <= majors(); j++) {
                if (j == e || !active(j) || !m.at<uint8_t>(kDiscovery + static_cast<uint32_t>(e * 19 + j)) || race(j) == 5)
                    continue;
                static constexpr int32_t kWeight[6] = {0, 100, 40, 25, 15, 8};
                for (int k = 3; k <= 10; k++) {
                    if (mission_byte(k, 0x14) > m.at<uint8_t>(S + 0x30)) // g_SpyMission level
                        continue;
                    const int v = spy_mission_value(e, i, k, j) & 0xff;
                    arg_a = v;
                    arg_b = 0;
                    if (k == 6) {
                        arg_a = 0;
                        arg_b = v;
                    }
                    if (!spy_mission_target_valid(e, i, k, j, arg_a, arg_b))
                        continue;
                    const int chance = spy_mission_chance(e, i, k, j) * 40 / 100;
                    const int rel = relation(e, j);
                    int32_t w = kWeight[rel] * chance;
                    if (k == 3 || k == 8)
                        w *= 2;
                    else if (k == 5)
                        w /= 2;
                    if (rel == 5)
                        w = 0;
                    if (game.pick.pick(game.rng, 10, w)) {
                        target = j;
                        pick_mission = k;
                        pick_a = arg_a;
                        pick_b = arg_b;
                    }
                }
            }
            if (target > 0) {
                target_empire = target;
                arg_b = pick_b;
                mission = pick_mission;
                arg_a = pick_a;
                const int rel = relation(e, target);
                if (mission > 1) {
                    bool hold = false; // the risk is not worth it with a friendly empire: 1000 paid instead
                    if (rel == 5)
                        hold = game.rng.draw(10, 1, 100) < 75;
                    else if (rel == 4)
                        hold = game.rng.draw(10, 1, 100) < 50;
                    else if (rel == 3)
                        hold = game.rng.draw(10, 1, 100) < 25;
                    if (hold) {
                        pool(e, 4) += -1000.0; // Empire_AddToBudgetPool
                        idle_path = true;
                    }
                }
            }
        }
        if (!idle_path && mission != 0) {
            // assign below
        } else {
            if (!kept) {
                if (m.at<int16_t>(S + 0xa) == 13)
                    continue;
                mission = 13; // a spy not kept goes on counter-espionage
            } else {
                if (m.at<int16_t>(S + 0xa) == 13) {
                    m.at<int16_t>(S) = 1;
                    m.at<int16_t>(S + 0xa) = 0;
                }
                continue;
            }
        }
        if (target_empire < 1 || target_empire > 8)
            continue;
        if (!kept)
            sent_other = true;
        const int32_t days = mission_int(mission, 0xc) * 50; // g_SpyMission_Days
        m.at<int16_t>(S) = 3;
        m.at<int16_t>(S + 0xa) = static_cast<int16_t>(mission);
        m.at<uint8_t>(S + 0xc) = static_cast<uint8_t>(target_empire);
        m.at<int16_t>(S + 0xe) = static_cast<int16_t>(arg_a);
        m.at<int16_t>(S + 0x10) = static_cast<int16_t>(arg_b);
        m.at<int32_t>(S + 0x14) = days;
        m.at<int32_t>(S + 0x18) = days;
        m.at<int32_t>(S + 0x1c) = game.rng.draw(10, days / 3, days - 30);
        float cost = static_cast<float>(mission_int(mission, 0x10)); // g_SpyMission_Cost
        if (mission == 1)
            cost = static_cast<float>(m.at<int32_t>(0x70a178 + static_cast<uint32_t>(arg_a) * 4)); // g_SpyTraining_Cost
        cost = static_cast<float>(static_cast<double>(cost) * m.at<float>(0x6d39fc + static_cast<uint32_t>(race(e)) * 4));
        if (mission != 13)
            pool(e, 4) += -static_cast<double>(cost);
    }
}

// CanColonizePlanet (0x51f160): a colonizer or terraformer fleet of the empire is
// already on its way there.
bool Ai::can_colonize_planet(int e, int p)
{
    for (int f = 1; f <= fleet_count(); f++) {
        uint8_t* F = game.fleet(f);
        if (field<uint8_t>(F, 0x15) == e && field<float>(F, 0x44) == static_cast<float>(p) && field<int16_t>(F, 0x40) == 1 &&
            field<int16_t>(F, 0x42) == 1 && (field<uint8_t>(F, 0x52) & 0x18))
            return true;
    }
    return false;
}

// FindNearestColonizerFleet (0x51f4a0)(x, y, e): the empire's fleet with
// colonizers (+0x4c) not already colonizing (+0x52 bit 3) nearest by 2|dx| + |dy|
// (each truncated); 0 when none.
int Ai::find_best_fleet_for_mission(int x, int y, int e)
{
    int best = 0, best_d = 99999999;
    for (int f = 1; f <= fleet_count(); f++) {
        uint8_t* F = game.fleet(f);
        if (field<uint8_t>(F, 0x15) == 0xff || field<uint8_t>(F, 0x15) != e || field<int16_t>(F, 0x4c) <= 0 ||
            (field<uint8_t>(F, 0x52) & 8))
            continue;
        const int dx = static_cast<int>(static_cast<double>(field<float>(F, 0x30)) - static_cast<float>(x));
        const int dy = static_cast<int>(static_cast<double>(field<float>(F, 0x34)) - static_cast<float>(y));
        const int d = std::abs(dy) + std::abs(dx) * 2;
        if (d < best_d) {
            best = f;
            best_d = d;
        }
    }
    return best;
}

// FindNearestTerraformerFleet (0x51f560)(x, y, e): FindNearestColonizerFleet for
// terraformers: the empire's fleet with terraformers (+0x4e) not already
// terraforming (+0x52 bit 4) nearest by 2|dx| + |dy|; 0 when none. (Named for
// transports, but it looks for terraformers.)
int Ai::find_best_terraform_fleet(int x, int y, int e)
{
    int best = 0, best_d = 99999999;
    for (int f = 1; f <= fleet_count(); f++) {
        uint8_t* F = game.fleet(f);
        if (field<uint8_t>(F, 0x15) == 0xff || field<uint8_t>(F, 0x15) != e || field<int16_t>(F, 0x4e) <= 0 ||
            (field<uint8_t>(F, 0x52) & 0x10))
            continue;
        const int dx = static_cast<int>(static_cast<double>(field<float>(F, 0x30)) - static_cast<float>(x));
        const int dy = static_cast<int>(static_cast<double>(field<float>(F, 0x34)) - static_cast<float>(y));
        const int d = std::abs(dy) + std::abs(dx) * 2;
        if (d < best_d) {
            best = f;
            best_d = d;
        }
    }
    return best;
}

// TransferUnitDesignToFleet (0x51e5b0)(ship entry, fleet): the entry moves to the
// fleet with its totals; the transfer screen and fleet panel are told.
void Ai::transfer_unit_design_to_fleet(int entry, int to)
{
    ig2::transfer_unit_design_to_fleet(game, entry, to);
}

// DispatchColonizationFleet (0x51ef10)(fleet, planet): the fleet's first colonizer
// (design +0x34) goes to colonize the planet: in a new fleet "Colonization" when
// the fleet has other ships, else the fleet itself, renamed. The fleet gets +0x52
// bit 3 and the empire one colonizer less (g_EmpireTotalColonizers). Returns the
// colonizing fleet, 0 without a colonizer.
int Ai::dispatch_colonization_fleet(int fleet, int planet)
{
    const uint32_t target = std::bit_cast<uint32_t>(static_cast<float>(planet));
    for (int i = 1; i <= m.at<int32_t>(0x990004); i++) { // g_FleetUnitCount
        uint8_t* u = game.fleet_unit(i);
        const int design = field<int16_t>(u, 2);
        if (design == 0x7fff || field<int16_t>(u, 0) != fleet)
            continue;
        uint8_t* F = game.fleet(fleet);
        const int owner = field<uint8_t>(F, 0x15);
        if (game.design(owner, design)[0x34] == 0)
            continue;
        int sent = fleet;
        if (field<int32_t>(F, 0x54) > 1) {
            sent = create_new_fleet(game, mem_cstr(m, 0x6eb514, 64), owner, 0, field<float>(F, 0x30), field<float>(F, 0x34), 0.0f);
            transfer_unit_design_to_fleet(i, sent);
        } else {
            const std::string name = mem_cstr(m, 0x6eb524, 64);
            std::memcpy(F, name.c_str(), name.size() + 1);
        }
        fleet_set_order(game, sent, 1, 1, target, 0);
        uint8_t* S = game.fleet(sent);
        field<uint8_t>(S, 0x52) |= 8;
        m.at<int32_t>(0x99c434 + static_cast<uint32_t>(field<uint8_t>(S, 0x15)) * 4)--; // g_EmpireTotalColonizers
        if (sent != fleet && field<int32_t>(game.fleet(fleet), 0x54) < 1)
            fleet_delete(game, fleet);
        return sent;
    }
    return 0;
}

// AI_ProcessColonization (0x4dc140).
void Ai::process_colonization(int e)
{
    uint8_t& wants = m.at<uint8_t>(kGlobalFlags + static_cast<uint32_t>(e));
    const bool march_2327 = m.at<int32_t>(0x990458) == 0x917 && m.at<int32_t>(0x993284) == 3;
    bool look = plan_units(e, 3, 1) > 0 || march_2327;
    if (!look) {
        if (wants)
            return;
        look = day() == 10;
    }
    if (look) {
        int best = 0;
        float best_d = 1e9f;
        wants = 0;
        for (int p = 1; p <= max_planets(); p++) {
            // Planet_CanChangeOwner (0x4b3220): owner <= 8 and record byte +0x187 clear.
            const bool changeable = owner(p) <= 8 && m.at<uint8_t>(pl(p) - 0x20 + 0x187) == 0;
            if (!(network() || changeable) || owner(p) != 0 || knowledge(p, e) < 0)
                continue;
            if (knowledge(p, e) > 0) {
                if (p != m.at<int32_t>(0xa015dc + static_cast<uint32_t>(e) * 4)) { // g_AI_ColonizeSkipPlanet
                    const int dx = static_cast<int>(static_cast<double>(static_cast<float>(E<int32_t>(kHomeX, e, 4))) - px(p));
                    const int dy = static_cast<int>(static_cast<double>(static_cast<float>(E<int32_t>(kHomeY, e, 4))) - py(p));
                    float d = static_cast<float>(dy * dy + dx * dx);
                    if (!network()) {
                        const int r = game.rng.draw(10, 0, 10);
                        d = static_cast<float>((static_cast<double>(r) * cd(0x67e488) + cd(0x67e438)) * d);
                    }
                    if ((d < best_d || best == 0) && !can_colonize_planet(e, p) &&
                        (!planet_has_info_tag(game, p, -8340) || network())) {
                        best = p;
                        best_d = d;
                    }
                }
                wants = 1;
            }
            if (m.at<int32_t>(0x99c5d4 + static_cast<uint32_t>(e) * 4) <= 5) // g_EmpirePlanetCount
                wants = 1;
        }
        if (best > 0 && plan_units(e, 3, 1) > 0) {
            const int fleet = find_best_fleet_for_mission(static_cast<int>(px(best)), static_cast<int>(py(best)), e);
            if (fleet > 0 && ai_evade_or_regroup_fleet(game, fleet, 0, 0) == 0) {
                std::array<uint8_t, 19> known{}; // who knows the fleet (+0x19 + empire)
                std::memcpy(known.data(), game.fleet(fleet) + 0x19, known.size());
                const int sent = dispatch_colonization_fleet(fleet, best);
                std::memcpy(game.fleet(sent) + 0x19, known.data(), known.size());
                if (fleet != sent && field<uint8_t>(game.fleet(fleet), 0x15) != 0xff) {
                    float dist = 0;
                    int found = 0;
                    if (ai_check_for_nearby_enemy_fleets(game, sent, px(best), py(best), 10.0f, dist, found))
                        fleet_merge(game, fleet, sent);
                }
            }
        }
    }
    if (!wants && (plan_units(e, 2, 1) > 0 || plan_queued(e, 2, 1) > 0 || plan_units(e, 3, 1) > 0 || plan_queued(e, 3, 1) > 0)) {
        // no planet wanted: the colony and outpost ships go (and those planned)
        design_delete_units(game, e, plan_design(e, 2, 1), 0, false);
        design_delete_units(game, e, plan_design(e, 3, 1), 0, false);
        process_ai_agents(game, e, false);
    }
}

// AI_PickResearch (0x4da870).
void Ai::pick_research(int e)
{
    if (controller(e) == 1)
        return;
    const int r = race(e) <= 8 ? race(e) : 1;
    int32_t& active_item = m.at<int32_t>(0x9930d0 + static_cast<uint32_t>(e) * 4); // g_EmpireActiveResearchID
    if (active_item != 0)
        return;
    int best = 0, prio = -1;
    for (int i = 1; i <= 192; i++) {
        if (item_status(i, e) != 3)
            continue;
        const uint32_t it = kItems + static_cast<uint32_t>(i) * 0x114;
        const uint32_t labs = 0x6da9a0 + static_cast<uint32_t>(e) * 16; // g_Empire_LabCounts
        const bool edit = e == player() && m.at<int32_t>(0x9a3054) != 0;  // g_Debug_ScenarioEdit
        if (!edit && !(m.at<uint8_t>(it + 0x31) <= m.at<int32_t>(labs) && m.at<uint8_t>(it + 0x32) <= m.at<int32_t>(labs + 4) &&
                       m.at<uint8_t>(it + 0x33) <= m.at<int32_t>(labs + 8)))
            continue;
        const int pr = m.at<uint8_t>(it + 0xb7 + static_cast<uint32_t>(r));
        if ((pr != 0 && (pr < prio || prio <= 0)) || (pr == 0 && prio < 0)) {
            prio = pr;
            best = i;
        }
    }
    if (best > 0) {
        active_item = best;
        item_status(best, e) = 4;
    }
}

// DispatchTerraformerFleet (0x51f080)(fleet, planet): the fleet's first terraformer
// (design +0x35) goes to terraform the planet, always in a new fleet "Terraformer"
// (even when it is the fleet's only ship; the old fleet is kept, empty or not). The
// new fleet gets +0x52 bit 4 and the empire one terraformer less
// (g_EmpireTotalTerraformers). (Named for invasions, but it sends terraformers.)
void Ai::dispatch_terraform_fleet(int fleet, int planet)
{
    for (int i = 1; i <= m.at<int32_t>(0x990004); i++) { // g_FleetUnitCount
        uint8_t* u = game.fleet_unit(i);
        const int design = field<int16_t>(u, 2);
        if (design == 0x7fff || field<int16_t>(u, 0) != fleet)
            continue;
        uint8_t* F = game.fleet(fleet);
        const int owner = field<uint8_t>(F, 0x15);
        if (game.design(owner, design)[0x35] == 0)
            continue;
        const int sent = create_new_fleet(game, mem_cstr(m, 0x6eb534, 64), owner, 0, field<float>(F, 0x30),
                                          field<float>(F, 0x34), 0.0f);
        transfer_unit_design_to_fleet(i, sent);
        fleet_set_order(game, sent, 1, 1, std::bit_cast<uint32_t>(static_cast<float>(planet)), 0);
        uint8_t* S = game.fleet(sent);
        field<uint8_t>(S, 0x52) |= 0x10;
        m.at<int32_t>(0x990ab4 + static_cast<uint32_t>(field<uint8_t>(S, 0x15)) * 4)--; // g_EmpireTotalTerraformers
        return;
    }
}

} // namespace

int find_empire_best_fleet_for_mission(Game& game, int x, int y, int empire)
{
    return Ai(game).find_best_fleet_for_mission(x, y, empire);
}

int dispatch_colonization_fleet(Game& game, int fleet, int planet)
{
    return Ai(game).dispatch_colonization_fleet(fleet, planet);
}

int dispatch_transport_fleet(Game& game, int x, int y, int empire)
{
    return Ai(game).find_best_terraform_fleet(x, y, empire);
}

void dispatch_invasion_fleet(Game& game, int fleet, int planet)
{
    Ai(game).dispatch_terraform_fleet(fleet, planet);
}

void ai_pick_research(Game& game, int empire)
{
    Ai(game).pick_research(empire);
}

void ai_daily_update(Game& game)
{
    Ai a(game);
    auto& m = a.m;
    a.pick_main_fleet_and_home();
    for (int e = 1; e <= a.empires(); e++) {
        if (!a.active(e) || a.controller(e) == 1 || !m.at<uint8_t>(0x6e12e4 + static_cast<uint32_t>(e))) // g_Empire_IsMainEmpire
            continue;
        // The main planet: the first owned planet that builds ships (else the last
        // owned), kept while it is not much worse.
        int best = 0;
        for (int p = 1; p <= a.max_planets(); p++)
            if (a.owner(p) == e && (best == 0 || a.P<int32_t>(best, 0x50) == 0))
                best = p;
        int32_t& main = a.E<int32_t>(kMainPlanet, e, 4);
        if (main != 0 && a.owner(main) == e) {
            const int32_t cap = a.P<int32_t>(main, 0x50);
            const int32_t mine = a.P<int32_t>(best, 8) / 20 + a.P<int32_t>(best, 0x50);
            if (a.P<int32_t>(main, 8) / 20 + cap + 250 < mine || cap == 0)
                main = best;
        } else {
            main = best;
        }
        // Production classes (by production percent) and the race's share of tech planets.
        std::array<int, 6> in_class{}, tech{};
        int owned = 0;
        for (int p = 1; p <= a.max_planets(); p++)
            if (a.owner(p) == e) {
                in_class[static_cast<std::size_t>(production_class(planet_get_production_percent(game, p)))]++;
                owned++;
            }
        int quota = owned * m.at<int32_t>(0x6e131c + static_cast<uint32_t>(a.race(e)) * 4) / 100; // g_AI_Race_TechPlanetPercent
        for (int k = 1; k <= 5; k++) {
            const int take = std::min(in_class[static_cast<std::size_t>(k)], quota);
            tech[static_cast<std::size_t>(k)] += take;
            quota -= take;
        }
        int ship_planets = 0, tank_planets = 0;
        for (int p = 1; p <= a.max_planets(); p++)
            if (a.owner(p) == e) {
                ship_planets += a.P<int32_t>(p, 0x50) > 0;
                tank_planets += a.P<int32_t>(p, 0x54) > 0;
            }
        const uint32_t labs = 0x990200 + static_cast<uint32_t>(e) * 16; // g_Empire_LabBuildings
        const int war = a.E<int32_t>(kWarState, e, 4);
        for (int p = 1; p <= a.max_planets(); p++) {
            if (a.owner(p) != e)
                continue;
            int& t = tech[static_cast<std::size_t>(production_class(planet_get_production_percent(game, p)))];
            uint8_t& prio = a.P<uint8_t>(p, 0x4c);
            if (t > 0) {
                prio = 3;
            } else {
                prio = 2;
                if (ship_planets > 0 && tank_planets == 0)
                    prio = 6;
            }
            if (m.at<int32_t>(labs) > 18 && m.at<int32_t>(labs + 4) > 10 && m.at<int32_t>(labs + 8) > 10)
                prio = 2;
            t--;
            a.P<uint8_t>(p, 0x4d) = war >= 3 ? 2 : 3;
            a.P<uint8_t>(p, 0x14) = m.at<int32_t>(0x996620 + static_cast<uint32_t>(p) * 4) > 0 ? 0 : 3; // g_Planet_RevoltCounter
            int n = war >= 2 ? 9 : 6;
            if (p == main)
                n = std::min(n + 2, 9);
            if (m.at<int32_t>(0x96e468 + static_cast<uint32_t>(p) * 4) < (a.P<int32_t>(p, 8) - 10000) * n / 5000) // g_Planet_DefenceFirepower
                prio = m.at<uint8_t>(0x6e1358 + static_cast<uint32_t>(a.race(e)) * 4); // g_AI_Race_MilitaryBuildMode
            if (e <= 8 && m.at<int32_t>(0x96e410 + static_cast<uint32_t>(e) * 4) < 12 && a.P<int32_t>(p, 8) > 7000 && // g_Empire_SpyCentreCount
                m.at<int32_t>(0x990cfc + static_cast<uint32_t>(e * 201 + p) * 4) == 0 && a.race(e) != 5)       // g_Empire_PlanetSpyCentres
                prio = 7;
        }
        a.process_production(e);
        if (e <= a.majors() && m.at<uint8_t>(0x9965b2)) // g_Feature_EspionageEnabled
            a.process_research_and_spying(e);
        a.process_colonization(e);
        ai_update_empire_strategy(game, e);
        a.pick_research(e);
        // The budget percentages (6 doubles from 0x96df78 + e*0x30) by the war state.
        static constexpr double kBudget[3][6] = {{0, 40, 30, 30, 10, 10}, {0, 50, 30, 20, 10, 10}, {0, 80, 10, 10, 10, 10}};
        const int w = a.E<int32_t>(kWarState, e, 4);
        const auto& b = kBudget[w == 1 ? 0 : w == 2 ? 1 : 2];
        for (int k = 0; k < 6; k++)
            m.at<double>(0x96df78 + static_cast<uint32_t>(e) * 0x30 + static_cast<uint32_t>(k) * 8) = b[k];
    }
    empire_update_budget_shares(game);
}

} // namespace ig2
