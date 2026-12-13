#include "core/designs.h"

#include "core/game.h"
#include "core/ai.h"
#include "core/commands.h"
#include "core/grwar.h"
#include "core/trade.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace ig2 {

namespace {
template <class T> T get(const uint8_t* p, uint32_t off)
{
    T v;
    std::memcpy(&v, p + off, sizeof v);
    return v;
}
template <class T> void put(uint8_t* p, uint32_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
uint32_t item(int i) { return 0x982d38 + static_cast<uint32_t>(i) * 0x114; } // g_Item_Name: item records
int race_slot_set(Memory& m, int race) { return m.at<int32_t>(0x6c7730 + static_cast<uint32_t>(race) * 4); }
uint32_t layout(Memory& m, int race, int chassis, int slot) // g_DesignSlotLayout_Base: {type, capacity}
{
    return 0x6bd988 + static_cast<uint32_t>(slot + (chassis + race_slot_set(m, race) * 0x1b) * 0xc) * 8;
}
uint32_t chassis_rec(int chassis) { return 0x6d3e70 + static_cast<uint32_t>(chassis) * 0x24; } // g_Chassis_Kind
} // namespace

uint8_t* unit_design(Game& game, int empire, int index, bool market)
{
    if (market)
        return game.mem.ptr(0x99ca88 + static_cast<uint32_t>(index) * 0x84, 0x84); // g_MarketSlots
    if (index < 1)
        return game.mem.ptr(0x96e338, 0x84); // g_DesignUI_EditDesign
    auto& list = game.unit_designs.at(static_cast<std::size_t>(empire));
    return list.at(static_cast<std::size_t>(index)).data();
}

void unit_designs_resize_arrays(Game& game)
{
    auto& m = game.mem;
    for (int e = 1; e <= 18; e++) {
        int32_t& cap = m.at<int32_t>(0x996544 + static_cast<uint32_t>(e - 1) * 4); // g_EmpireUnitDesignCapacity_E1
        const int num = m.at<int32_t>(0x9828f4 + static_cast<uint32_t>(e - 1) * 4); // g_EmpireNumUnitDesigns_E1
        if (cap != 0 && cap >= num && num + 10 >= cap)
            continue;
        // for the player also the design screen's lists (screen state, not kept)
        if (e == g::Player_EmpireID(m))
            for (uint32_t a : {0xb80098u, 0xb8009cu, 0x83158cu}) // g_Transfer_DesignCountA/B, g_DesignUI_List
                game.heap_pointer(a, true);
        game.heap_pointer(0x990a00 + static_cast<uint32_t>(e) * 4, true);
        auto& list = game.unit_designs.at(static_cast<std::size_t>(e));
        const int n = num + 10;
        std::vector<std::array<uint8_t, 0x84>> fresh(static_cast<std::size_t>(n + 2));
        if (cap > 0)
            for (int i = 0; i < std::min(cap + 1, n + 1) && i < static_cast<int>(list.size()); i++)
                fresh[static_cast<std::size_t>(i)] = list[static_cast<std::size_t>(i)];
        list = std::move(fresh);
        cap = n;
    }
}

int design_count_slots(Game& game, int race, int chassis)
{
    int n = 0;
    for (int slot = 1; slot <= 12; slot++)
        if (game.mem.at<int32_t>(layout(game.mem, race, chassis, slot)) > 0)
            n++;
    return n;
}

int design_slot_capacity(Game& game, int race, int chassis, int slot)
{
    return game.mem.at<int32_t>(layout(game.mem, race, chassis, slot) + 4);
}

bool design_item_fits_slot(Game& game, int chassis, int it, int slot, int min_status, int empire, int race)
{
    auto& m = game.mem;
    if (it > 0xa0 && it < 0xaa && m.at<uint8_t>(0x833a45)) // g_Debug_AllTankInventions
        return true;
    for (int k = 0; k < 16; k++) {
        if (m.at<uint8_t>(item(it) + 0x45 + static_cast<uint32_t>(empire)) < min_status) // research status
            return false;
        const int32_t type = m.at<int32_t>(layout(m, race, chassis, slot));
        int t = -1;
        for (int i = 0; 0x6bd150 + static_cast<uint32_t>(i) * 0x54 < 0x6be3b0; i++) // g_DesignSlotTypes
            if (m.at<int32_t>(0x6bd150 + static_cast<uint32_t>(i) * 0x54) == type) {
                t = i;
                break;
            }
        if (m.at<int32_t>(0x6bd164 + static_cast<uint32_t>(t * 0x15 + k) * 4) == it) // g_DesignSlotTypes_Items
            return true;
    }
    return false;
}

int item_build_work(Game& game, int empire, int it)
{
    auto& m = game.mem;
    if (g::Empire_Race(m, empire) == 4 && it == 0xd)
        return m.at<int32_t>(item(0xd) + 0x18) / 2;
    return m.at<int32_t>(item(it) + 0x18);
}

int item_price(Game& game, int empire, int it)
{
    auto& m = game.mem;
    const int race = g::Empire_Race(m, empire);
    const double price = static_cast<double>(m.at<int32_t>(item(it) + 0x14));
    if ((race == 4 || race == 7) && it == 0xd)
        return static_cast<int>(price * m.at<double>(0x67e920)); // colony ship x0.75
    if (race == 5 && (it <= 0x50 || it >= 0x91) && it != 0xd && it != 0xe)
        return static_cast<int>(price * m.at<double>(0x67e918)); // x0.7
    return m.at<int32_t>(item(it) + 0x14);
}

void initialize_unit_design(Game& game, int empire, int index)
{
    uint8_t* d = unit_design(game, empire, index);
    d[0x18] = 1;
    d[0x19] = 0;
    d[0x1a] = 0;
    put<int32_t>(d, 0x1c, 0);
    put<int32_t>(d, 0x6c, 0);
    d[0x70] = 0;
    put<int32_t>(d, 0x74, 0);
    put<int32_t>(d, 0x78, 0);
    put<int32_t>(d, 0x7c, 0);
    for (int i = 0; i < 13; i++) {
        d[0x50 + i] = 0;
        d[0x5d + i] = 0;
    }
    put<int32_t>(d, 0x80, 0);
}

int unit_design_allocate_slot(Game& game, int empire, int race)
{
    auto& m = game.mem;
    int32_t& num = m.at<int32_t>(0x9828f0 + static_cast<uint32_t>(empire) * 4); // g_EmpireNumUnitDesigns
    int k = 0;
    for (int i = num; i > 0; i--)
        if (get<int16_t>(unit_design(game, empire, i), 0x16) < 0)
            k = i;
    if (k == 0) {
        k = ++num;
        unit_designs_resize_arrays(game);
    }
    uint8_t* d = unit_design(game, empire, k);
    d[0] = static_cast<uint8_t>(m.at<uint8_t>(0xa9d4b0)); // g_Str_Empty_a9d4b0: ""
    initialize_unit_design(game, empire, k);
    d[0x18] = 1;
    put<int16_t>(d, 0x40, static_cast<int16_t>(race > 0 ? race : g::Empire_Race(m, empire)));
    return k;
}

void tutorial_signal_event(Game& game, int event)
{
    auto& m = game.mem;
    if (g::Tutorial_WaitEvent(m) != event)
        return;
    g::Tutorial_WaitEvent(m) = 0;
    if (g::TutorialWaitClickFlag(m)) {
        game.not_ported("Tutorial_SignalEvent: release of the camera and key queues");
        g::TutorialWaitClickFlag(m) = 0;
        g::TutorialEventActive(m) = 1;
        g::Key_ShiftDown(m) = 0;
    }
}

void unit_design_fit_best_equipment(Game& game, int empire, int index, bool tank_prefs)
{
    auto& m = game.mem;
    uint8_t* d = unit_design(game, empire, index);
    const int chassis = get<int32_t>(d, 0x44);
    // per race (+9 for tank preferences): may this race use items 0x31-0x36 /
    // 0x41-0x43 / 0x44-0x45 (else -100)
    static constexpr uint8_t kA[18] = {0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 0, 0, 0};
    static constexpr uint8_t kB[18] = {0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 1, 1, 0, 0, 0, 1, 0, 1};
    static constexpr uint8_t kC[18] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 0};
    const int race = g::Empire_Race(m, empire) < 9 ? g::Empire_Race(m, empire) : 1;
    const int hull_item = m.at<int32_t>(chassis_rec(chassis) + 0xc);
    for (int slot = 1; slot <= design_count_slots(game, get<int16_t>(d, 0x40), get<int32_t>(d, 0x44)); slot++) {
        int best = 0, best_score = -1000;
        d[0x50 + slot] = 0;
        for (int it = 1; it <= 0xc0; it++) {
            if (m.at<uint8_t>(item(it) + 0x45 + static_cast<uint32_t>(empire)) != 5)
                continue;
            if (empire == g::Player_EmpireID(m) && it == 0x12 && hull_item == 5)
                tutorial_signal_event(game, 0xb);
            int score = m.at<uint8_t>(item(it) + 0x3c + static_cast<uint32_t>(race)) + 100;
            if (hull_item >= 0x91 && hull_item <= 0x95 && tank_prefs)
                score = m.at<uint8_t>(0x6a1bb8 + static_cast<uint32_t>(race + it * 9)) + 100;
            if (!tank_prefs && it >= 0x1a && it <= 0x1d)
                score -= 100;
            const int r = race + (tank_prefs ? 9 : 0);
            if (!kA[r] && it >= 0x31 && it <= 0x36)
                score -= 100;
            if (!kB[r] && it >= 0x41 && it <= 0x43)
                score -= 100;
            if (!kC[r] && it >= 0x44 && it <= 0x45)
                score -= 100;
            if (score > 0 &&
                design_item_fits_slot(game, get<int32_t>(d, 0x44), it, slot, 5, empire, get<int16_t>(d, 0x40)) &&
                score >= best_score) {
                best_score = score;
                best = it;
            }
        }
        if (best > 0)
            d[0x50 + slot] = static_cast<uint8_t>(best);
        int amount = m.at<uint8_t>(item(d[0x50 + slot]) + 0x24); // g_Item_MaxPerSlot
        const int cap = design_slot_capacity(game, get<int16_t>(d, 0x40), get<int32_t>(d, 0x44), slot);
        if (cap < amount)
            amount = cap;
        d[0x5d + slot] = static_cast<uint8_t>(amount);
    }
}

void unit_design_recalc_stats(Game& game, int empire, int index, bool market, bool with_price)
{
    auto& m = game.mem;
    uint8_t* d = unit_design(game, empire, index, market);
    const int chassis = get<int32_t>(d, 0x44);
    const uint32_t c = chassis_rec(chassis);
    const int hull_item = m.at<int32_t>(c + 0xc);
    put<int16_t>(d, 0x16, m.at<int16_t>(c));
    put<int32_t>(d, 0x48, hull_item);
    put<int32_t>(d, 0x4c, design_count_slots(game, get<int16_t>(d, 0x40), chassis));
    for (uint32_t k = 0; k < 6; k++)
        d[0x34 + k] = m.at<uint8_t>(c + 2 + k);
    put<int32_t>(d, 0x20, item_build_work(game, empire, hull_item));
    if (with_price)
        put<int32_t>(d, 0x24, item_price(game, empire, hull_item));
    put<int32_t>(d, 0x2c, m.at<int32_t>(0x6a18b4 + static_cast<uint32_t>(hull_item) * 4)); // g_Item_Firepower
    put<int32_t>(d, 0x30, m.at<int32_t>(item(hull_item) + 0x20));                          // hull
    d[0x28] = m.at<uint8_t>(item(hull_item) + 0x25);                                         // tank capacity
    d[0x70] = 0;
    if (get<int16_t>(d, 0x16) <= 1)
        put<uint32_t>(d, 0x3c, 0x3d75c28f); // 0.06f
    else
        put<float>(d, 0x3c, static_cast<float>(m.at<float>(0x6acc58 + static_cast<uint32_t>(get<int32_t>(d, 0x48)) * 4) / 100.0));
    d[0x6a] = 0;
    d[0x6b] = 0;
    const int slots = get<int32_t>(d, 0x4c);
    for (int s = 1; s <= slots; s++) {
        const int it = d[0x50 + s];
        if (it == 0)
            continue;
        const int n = d[0x5d + s];
        put<int32_t>(d, 0x20, get<int32_t>(d, 0x20) + item_build_work(game, empire, it) * n);
        put<int32_t>(d, 0x24, get<int32_t>(d, 0x24) + item_price(game, empire, it) * n);
        d[0x28] = static_cast<uint8_t>(d[0x28] + m.at<uint8_t>(item(it) + 0x25) * n);
        if ((it < 0x31 || it > 0x36) && it != 0x25) {
            put<int32_t>(d, 0x2c, get<int32_t>(d, 0x2c) + m.at<int32_t>(0x6a18b4 + static_cast<uint32_t>(it) * 4) * n);
            put<int32_t>(d, 0x30, get<int32_t>(d, 0x30) + m.at<int32_t>(item(it) + 0x20) * n);
        }
        if (it >= 0x39 && it < 0x3e)
            put<float>(d, 0x3c, static_cast<float>(static_cast<double>(it - 0x38) * 0.02 + 0.06));
        if (it >= 0x21 && it < 0x25)
            d[0x6a] = static_cast<uint8_t>(it - 0x20);
        if (it == 0x38)
            d[0x6b] = 1;
    }
    const double fire = get<int32_t>(d, 0x2c), hull = get<int32_t>(d, 0x30);
    // armour: hull += hull before armour * factor (item 0x36: * 1); item 0x25: firepower
    static constexpr uint32_t kFactor[6] = {0x67e5b8, 0x67e4d0, 0x67f020, 0x67e720, 0x67e548, 0};
    for (int s = 1; s <= slots; s++) {
        const int it = d[0x50 + s];
        if (it >= 0x31 && it <= 0x35)
            put<int32_t>(d, 0x30, static_cast<int>(hull * m.at<double>(kFactor[it - 0x31]) + static_cast<double>(get<int32_t>(d, 0x30))));
        else if (it == 0x36)
            put<int32_t>(d, 0x30, static_cast<int>(static_cast<double>(get<int32_t>(d, 0x30)) + hull));
        else if (it == 0x25)
            put<int32_t>(d, 0x2c, static_cast<int>(fire * m.at<double>(0x67e388) + static_cast<double>(get<int32_t>(d, 0x2c))));
    }
    if (g::Empire_Race(m, empire) == 2 && get<int16_t>(d, 0x16) == 1)
        put<float>(d, 0x3c, static_cast<float>(static_cast<double>(get<float>(d, 0x3c)) + 0.02));
}

namespace {

// The owner of a tank stack's holder: a fleet's (+0x15), or for -planet the planet's.
int stack_owner(Game& game, int holder)
{
    if (holder < 1)
        return game.mem.at<uint8_t>(0x96f540 + static_cast<uint32_t>(-holder) * 0x188); // g_PlanetOwnerIDs
    return game.fleet(holder)[0x15];
}

int32_t design_i32(Game& game, int empire, int i, uint32_t off)
{
    int32_t v;
    std::memcpy(&v, game.design(empire, i) + off, 4);
    return v;
}

// Calls `f(design, units, value_ref)` for each unit Design_CountUnits counts; `units`
// is 1 for ships and orbit units, the stack's size for tanks. `rewrite` gives the
// design slot so FinalizeDesignProcess can change it.
template <class F> void for_design_units(Game& game, int empire, int holder, int design, bool replaced_only, F f)
{
    auto& m = game.mem;
    const auto matches = [&](int d) {
        return (!replaced_only && d == design) || design_i32(game, empire, d, 0x1c) == design;
    };
    for (int i = 1; i <= m.at<int32_t>(0x990004); i++) { // g_FleetUnitCount
        uint8_t* u = game.fleet_unit(i);
        int16_t fleet, d;
        std::memcpy(&fleet, u, 2);
        std::memcpy(&d, u + 2, 2);
        if (d == 0x7fff || game.fleet(fleet)[0x15] != empire || !matches(d) || (holder != 0 && fleet != holder))
            continue;
        f(d, 1, [u](int16_t nd) { std::memcpy(u + 2, &nd, 2); });
    }
    for (int s = 1; s <= m.at<int32_t>(0x96df60); s++) { // g_TankStackCount
        const uint32_t S = 0x999fa0 + static_cast<uint32_t>(s) * 8;
        const int16_t d = m.at<int16_t>(S + 2);
        if (d == 0x7fff)
            continue;
        const int h = m.at<int16_t>(S);
        if (stack_owner(game, h) != empire || !matches(d) || (holder != 0 && h != holder))
            continue;
        f(d, m.at<int32_t>(S + 4), [&m, S](int16_t nd) { m.at<int16_t>(S + 2) = nd; });
    }
    if (holder != 0)
        return;
    for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) { // g_MaxPlanets_Global
        const uint32_t R = 0x96f520 + static_cast<uint32_t>(p) * 0x188;
        if (m.at<uint8_t>(R + 0x20) != empire)
            continue;
        for (int k = 0; k < m.at<int32_t>(R + 0x114); k++) { // the orbit list: shorts at +0x100
            const uint32_t a = R + 0x100 + static_cast<uint32_t>(k) * 2;
            const int16_t d = m.at<int16_t>(a);
            if (!matches(d))
                continue;
            f(d, 1, [&m, a](int16_t nd) { m.at<int16_t>(a) = nd; });
        }
    }
}

} // namespace

bool unit_design_is_same(const uint8_t* a, const uint8_t* b)
{
    const auto i16 = [](const uint8_t* p) { int16_t v; std::memcpy(&v, p, 2); return v; };
    const auto i32 = [](const uint8_t* p) { int32_t v; std::memcpy(&v, p, 4); return v; };
    if (i16(a + 0x16) != i16(b + 0x16) || i16(a + 0x40) != i16(b + 0x40) || i32(a + 0x44) != i32(b + 0x44) ||
        i32(a + 0x48) != i32(b + 0x48) || i32(a + 0x4c) != i32(b + 0x4c))
        return false;
    for (int i = 1; i <= i32(a + 0x4c); i++)
        if (a[0x50 + i] != b[0x50 + i] || a[0x5d + i] != b[0x5d + i])
            return false;
    return true;
}

int design_count_units(Game& game, int empire, int holder, int design)
{
    int n = 0;
    for_design_units(game, empire, holder, design, false, [&](int, int units, auto) { n += units; });
    return n;
}

int design_sum_unit_value(Game& game, int empire, int holder, int design)
{
    int sum = 0;
    for_design_units(game, empire, holder, design, false,
                     [&](int d, int units, auto) { sum += design_i32(game, empire, d, 0x24) * units; });
    return sum;
}

void finalize_design_process(Game& game, int empire, int holder, int design)
{
    for_design_units(game, empire, holder, design, true,
                     [&](int, int, auto rewrite) { rewrite(static_cast<int16_t>(design)); });
    cleanup_game_resources(game);
}

// Command 0x33 (mode, slot, the 0x84-byte design, replace): the design screen's
// design arrives.
// - Mode 3 without `replace`: the design is rewritten in place. The empire pays
//   twice (units of it x new price - their designs' prices), at least 0, if it has
//   the money (or it costs nothing); then the slot is written, units whose design was
//   replaced by it take it (FinalizeDesignProcess), and its ground units take its
//   weapons. Without the money nothing is written.
// - Mode 3 with `replace`: the design goes to a new slot; the old one is marked
//   replaced (+0x18 0, +0x19 1, +0x1a 1, +0x1c new) and designs replaced by the old
//   one now point at the new one.
// - Both: on each of the empire's planets the two production queues whose design is
//   the slot, or one replaced by the new index (0 when nothing was written: empty
//   queue entries, design 0, match then), keep the share of work done at the new
//   price: left = clamp(total - (total - left) x old price / new price, 0, total);
//   with `replace` the queued design ids move to the new slot.
// - Another mode: the design goes to a new slot.
// The design screen's list (DesignUI_BuildDesignList) is screen state, not ported.
void design_commands(Game& game, StepCommands& cmds)
{
    auto& m = game.mem;
    const int player = m.at<int32_t>(0x6d2c68);
    const auto design_screen = [&](int e) {
        return e == player && m.at<int32_t>(0x99c008) == 5 && m.at<int32_t>(0x833a38) == 0 && !m.at<uint8_t>(0x833a20);
    };
    for (int t; (t = cmds.next_in_range(0x33, 0x3b)) > 0;) {
        Command& c = *cmds.take(t);
        if (t != 0x33) {
            char w[64];
            std::snprintf(w, sizeof w, "command 0x%x from empire %d", t, c.empire);
            game.not_ported(w);
            continue;
        }
        const int e = c.empire, mode = c.arg<int32_t>(0), slot = c.arg<int32_t>(1);
        uint8_t design[0x84] = {};
        if (c.args.size() > 2)
            std::memcpy(design, c.args[2].data(), std::min<std::size_t>(sizeof design, c.args[2].size()));
        const bool replace = c.arg<uint8_t>(3) != 0;
        const auto write_slot = [&](int i) { std::memcpy(game.design(e, i), design, sizeof design); }; // UnitDesign_WriteSlot
        if (mode != 3) {
            write_slot(unit_design_allocate_slot(game, e, 0));
            if (design_screen(e))
                game.not_ported("DesignUI_BuildDesignList (the design screen's list)");
            continue;
        }
        int32_t new_price_i;
        std::memcpy(&new_price_i, design + 0x24, 4);
        const float old_price = static_cast<float>(design_i32(game, e, slot, 0x24));
        const float new_price = static_cast<float>(new_price_i);
        int now = 0; // the slot the design now is in (0: not written)
        if (!replace) {
            int32_t cost = static_cast<int32_t>(
                (static_cast<uint32_t>(design_count_units(game, e, 0, slot)) * static_cast<uint32_t>(new_price_i) -
                 static_cast<uint32_t>(design_sum_unit_value(game, e, 0, slot))) * 2u);
            if (cost < 0)
                cost = 0;
            if (!(get_empire_money(game, e, 0) < static_cast<double>(cost)) || cost <= 0) {
                add_empire_money(game, e, 0, static_cast<double>(-cost)); // AddEmpireMoney_Logged
                write_slot(slot);
                if (design_screen(e))
                    game.not_ported("DesignUI_BuildDesignList (the design screen's list)");
                finalize_design_process(game, e, 0, slot);
                now = slot;
                if (slot > 0)
                    grwar_refresh_design_units(game, e, slot);
            }
        } else {
            now = unit_design_allocate_slot(game, e, 0);
            write_slot(now);
            uint8_t* old = game.design(e, slot);
            old[0x18] = 0;
            old[0x19] = 1;
            old[0x1a] = 1;
            std::memcpy(old + 0x1c, &now, 4);
            for (int i = 1; i <= m.at<int32_t>(0x9828f0 + static_cast<uint32_t>(e) * 4); i++) { // g_EmpireNumUnitDesigns
                uint8_t* d = game.design(e, i);
                int16_t kind;
                std::memcpy(&kind, d + 0x16, 2);
                if (kind >= 0 && design_i32(game, e, i, 0x1c) == slot)
                    std::memcpy(d + 0x1c, &now, 4);
            }
            if (design_screen(e))
                game.not_ported("DesignUI_BuildDesignList (the design screen's list)");
        }
        for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) { // g_MaxPlanets_Global
            const uint32_t R = 0x96f520 + static_cast<uint32_t>(p) * 0x188;
            if (m.at<uint8_t>(R + 0x20) != e)
                continue;
            const int32_t total = design_i32(game, e, slot, 0x20);
            const auto hit = [&](int16_t id) { return id == slot || design_i32(game, e, id, 0x1c) == now; };
            for (uint32_t j = 0; j < 2; j++) {
                const uint32_t q = R + 0x78 + j * 8; // g_PlanetUnitDesignIDs: queue j, 4 shorts
                if (hit(m.at<int16_t>(q))) {
                    int32_t& left = m.at<int32_t>(R + 0xa0 + j * 4); // g_Planet_ProductionWorkLeft
                    const float a = static_cast<float>(total);
                    const float done = static_cast<float>(total - left);
                    const float x = static_cast<float>(static_cast<double>(a) -
                                                       static_cast<double>(done) * static_cast<double>(old_price) /
                                                           static_cast<double>(new_price));
                    const float lo = x >= 0.0f ? x : 0.0f;
                    const float r = a < lo ? a : (x >= 0.0f ? x : 0.0f);
                    left = static_cast<int32_t>(r);
                }
                if (replace)
                    for (uint32_t k = 0; k < 4; k++)
                        if (hit(m.at<int16_t>(q + k * 2)))
                            m.at<int16_t>(q + k * 2) = static_cast<int16_t>(now);
            }
        }
    }
}


} // namespace ig2
