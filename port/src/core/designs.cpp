#include "core/designs.h"

#include "core/game.h"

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

} // namespace ig2
