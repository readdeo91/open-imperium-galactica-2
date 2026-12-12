#include "core/ai.h"

#include "core/designs.h"
#include "core/empires.h"
#include "core/fleets.h"
#include "core/game.h"
#include "core/globals.h"

#include <cstring>

namespace ig2 {

namespace {

constexpr uint32_t kEmpireCount = 0x6d2cfc;     // g_EmpireCount
constexpr uint32_t kNumDesigns = 0x9828f0;      // g_EmpireNumUnitDesigns
constexpr uint32_t kPrimary = 0x9fbbbc;         // g_AI_DesignTarget_Primary
constexpr uint32_t kSecondary = 0xa01674;       // g_AI_DesignTarget_Secondary
constexpr uint32_t kRedesignTimer = 0xa01544;   // g_AI_RedesignTimer
constexpr uint32_t kChassis = 0x6d3e70;         // g_Chassis_Kind, 0x24-byte records
constexpr uint32_t kItems = 0x982d38;           // g_Item_Name, 0x114-byte records

uint8_t* design_of(Game& game, int empire, int design)
{
    return game.unit_designs.at(static_cast<std::size_t>(empire)).at(static_cast<std::size_t>(design)).data();
}

template <class T> T& field(uint8_t* rec, int off) { return *reinterpret_cast<T*>(rec + off); }

// planets of the empire building the design: work left += new - old (not below 0)
void adjust_production(Game& game, int empire, int design, int old_work, int new_work)
{
    auto& m = game.mem;
    const int planets = m.at<int32_t>(0x6d2cf4); // g_MaxPlanets_Global
    for (int p = 1; p <= planets; p++) {
        const uint32_t rec = g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize;
        if (m.at<uint8_t>(rec + 0x20) != empire)
            continue;
        for (uint32_t j = 0; j < 2; j++)
            if (m.at<int16_t>(rec + 0x78 + j * 8) == design) {
                int32_t& left = m.at<int32_t>(rec + 0xa0 + j * 4); // g_Planet_ProductionWorkLeft
                const int32_t v = new_work - old_work + left;
                left = v < 0 ? 0 : v;
            }
    }
}

} // namespace

void unit_design_make_race_name(Game& game, int race, int chassis, uint8_t* design, int secondary)
{
    const int id = secondary + (chassis + race * 100) * 10;
    std::string name = game.keyed.get(0x3b, id);
    if (name.empty() && secondary)
        name = game.keyed.get(0x3b, id - 1);
    if (name.empty())
        name = game.keyed.get(0x3b, chassis * 10);
    if (name.empty()) {
        const int32_t hull = game.mem.at<int32_t>(kChassis + static_cast<uint32_t>(chassis) * 0x24 + 0xc);
        name = mem_cstr(game.mem, kItems + static_cast<uint32_t>(hull) * 0x114, 0x114);
    }
    if (name.size() > 51)
        name.resize(51); // (a 52-byte buffer in the original, unchecked)
    std::memcpy(design, name.c_str(), std::min<std::size_t>(name.size() + 1, 0x84));
}

void process_ai_agents(Game& game, int e, bool all)
{
    auto& m = game.mem;
    const uint32_t ue = static_cast<uint32_t>(e);
    if (m.at<uint8_t>(0x992d34 + ue) == 1 || m.at<int32_t>(0x9a301c) != 0) // human, g_Debug_AIDisabled
        return;
    const bool net = m.at<uint8_t>(0x99c582) != 0;
    const bool ai_flag = m.at<uint8_t>(0x9ff780 + ue) != 0; // g_AI_GlobalFlags
    for (int c = 1; c <= 24; c++) {
        const uint32_t ch = kChassis + static_cast<uint32_t>(c) * 0x24;
        const int32_t hull = m.at<int32_t>(ch + 0xc);
        for (int k = 0; k < 2; k++) {
            if (net && k != 0)
                continue;
            if (!ai_flag && (c == 13 || c == 14) && !all)
                continue;
            const uint32_t slot = static_cast<uint32_t>(c + e * 25) * 2;
            if (k != 0 && (m.at<uint8_t>(kItems + static_cast<uint32_t>(hull) * 0x114 + 0x26) != 0 || m.at<uint8_t>(ch + 5) ||
                           m.at<uint8_t>(ch + 6) || m.at<uint8_t>(ch + 4) || m.at<uint8_t>(ch + 2) || m.at<uint8_t>(ch + 3))) {
                m.at<int16_t>(kSecondary + slot) = 0;
                continue;
            }
            bool redo = m.at<int32_t>(kRedesignTimer + ue * 4) == 0;
            const int n = m.at<int32_t>(kNumDesigns + ue * 4);
            int16_t& prim = m.at<int16_t>(kPrimary + slot);
            int16_t& sec = m.at<int16_t>(kSecondary + slot);
            if (n < prim)
                prim = 0;
            if (n < sec)
                sec = 0;
            int d = k == 0 ? prim : sec;
            bool fail = false;
            if (d == 0) {
                if (m.at<uint8_t>(kItems + static_cast<uint32_t>(hull) * 0x114 + 0x45 + ue) != 5)
                    continue; // hull not researched
                if (n >= 0x29)
                    for (int i = 0x29; i <= n; i++) {
                        uint8_t* ds = design_of(game, e, i);
                        if (k == 0 && field<int16_t>(ds, 0x16) >= 0 && ds[0x18] && !ds[0x19] && field<int32_t>(ds, 0x44) == c)
                            d = i;
                    }
                if (d == 0) {
                    d = unit_design_allocate_slot(game, e, 0);
                    redo = true;
                    fail = d == 0;
                }
                if (fail || d < 0)
                    continue;
                if (redo)
                    initialize_unit_design(game, e, d);
                uint8_t* ds = design_of(game, e, d);
                field<int32_t>(ds, 0x44) = c;
                std::memset(ds, 0, 0x15);
                if (!net)
                    unit_design_make_race_name(game, e, c, ds, k);
                else {
                    const std::string nm = mem_cstr(m, kItems + static_cast<uint32_t>(hull) * 0x114, 0x114);
                    std::memcpy(ds, nm.c_str(), std::min<std::size_t>(nm.size() + 1, 0x84));
                }
                (k == 0 ? prim : sec) = static_cast<int16_t>(d);
                field<int32_t>(ds, 0x20) = 0;
            }
            if (d < 0)
                continue;
            const int old_work = field<int32_t>(design_of(game, e, d), 0x20);
            if (redo)
                unit_design_fit_best_equipment(game, e, d, k != 0);
            unit_design_recalc_stats(game, e, d, false, true);
            const int new_work = field<int32_t>(design_of(game, e, d), 0x20);
            if (old_work > 0)
                adjust_production(game, e, d, old_work, new_work);
        }
    }
    if (m.at<int32_t>(kRedesignTimer + ue * 4) == 0 && m.at<int32_t>(kNumDesigns + ue * 4) > 0x28) {
        for (int i = 0x29; i <= m.at<int32_t>(kNumDesigns + ue * 4); i++) {
            uint8_t* ds = design_of(game, e, i);
            if (field<int16_t>(ds, 0x16) < 0 || !ds[0x18])
                continue;
            bool unused = true;
            for (uint32_t c = 0; c < 24; c++)
                if (m.at<int16_t>(0x9fbbbe + ue * 0x32 + c * 2) == i || m.at<int16_t>(0xa01676 + ue * 0x32 + c * 2) == i)
                    unused = false;
            if (!unused)
                continue;
            const int old_work = field<int32_t>(ds, 0x20);
            unit_design_fit_best_equipment(game, e, i, false);
            unit_design_recalc_stats(game, e, i, false, true);
            adjust_production(game, e, i, old_work, field<int32_t>(design_of(game, e, i), 0x20));
        }
    }
    cleanup_game_resources(game);
}

void cleanup_game_resources(Game& game)
{
    auto& m = game.mem;
    const int fleets = m.at<int32_t>(0x993a58);
    for (int f = 1; f <= fleets; f++) {
        uint8_t* r = game.fleets.at(static_cast<std::size_t>(f)).data();
        if (r[0x15] == 0xff)
            continue;
        for (int off : {0x78, 0x54, 0x60, 0x6c, 0x58, 0x64, 0x70, 0x5c, 0x68, 0x74})
            field<int32_t>(r, off) = 0;
        field<int16_t>(r, 0x4c) = 0;
        field<int16_t>(r, 0x4e) = 0;
    }
    const int planets = m.at<int32_t>(0x6d2cf4);
    for (int p = 1; p <= planets; p++) {
        const uint32_t rec = g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize;
        m.at<int32_t>(rec + 0x58) = 0;
        m.at<int32_t>(rec + 0x5c) = 0;
        m.at<int32_t>(rec + 0x60) = 0;
    }
    std::memset(m.ptr(0x990ab8, 0x48), 0, 0x48); // g_EmpireTotalTerraformers_E1 (empires 1-18)
    std::memset(m.ptr(0x99c438, 0x48), 0, 0x48); // g_EmpireTotalColonizers_E1 (empires 1-18)
    const int units = m.at<int32_t>(0x990004);
    for (int i = 1; i <= units; i++) {
        uint8_t* u = game.fleet_units.at(static_cast<std::size_t>(i)).data();
        if (field<int16_t>(u, 2) != 0x7fff && fleets < field<int16_t>(u, 0))
            field<int16_t>(u, 2) = 0x7fff;
    }
    const int stacks = m.at<int32_t>(0x96df60);
    for (int i = 1; i <= stacks; i++) {
        const uint32_t s = 0x999fa0 + static_cast<uint32_t>(i) * 8;
        if (m.at<int16_t>(s + 2) != 0x7fff && fleets < m.at<int16_t>(s))
            m.at<int16_t>(s + 2) = 0x7fff;
    }
    for (int i = 1; i <= m.at<int32_t>(0x990004); i++) {
        uint8_t* u = game.fleet_units.at(static_cast<std::size_t>(i)).data();
        if (field<int16_t>(u, 2) != 0x7fff)
            fleet_totals_add_ships(game, field<int16_t>(u, 0), field<int16_t>(u, 2), 1);
    }
    for (int i = 1; i <= m.at<int32_t>(0x96df60); i++) {
        const uint32_t s = 0x999fa0 + static_cast<uint32_t>(i) * 8;
        if (m.at<int16_t>(s + 2) != 0x7fff)
            unit_totals_add(game, m.at<int16_t>(s), m.at<int16_t>(s + 2), m.at<int32_t>(s + 4));
    }
}

void init_task_queue(Game& game)
{
    auto& m = game.mem;
    for (int i = 0; i + 1 <= m.at<int32_t>(kEmpireCount); i++) {
        const uint32_t ui = static_cast<uint32_t>(i);
        m.at<uint8_t>(0x9ff781 + ui) = 0;                                   // g_AI_GlobalFlags
        std::memset(m.ptr(0xa01be5 + ui * 0x1b9, 0x1b9), 0, 0x1b9);          // g_AI_SectorGrid
        m.at<uint8_t>(0x99c621 + ui) = 1;                                   // g_EmpireActiveFlags
        std::memset(m.ptr(0x9fbbf0 + ui * 0x32, 0x30), 0, 0x30);
        std::memset(m.ptr(0xa016a8 + ui * 0x32, 0x30), 0, 0x30);
        m.at<int32_t>(0x99c638 + ui * 4) = 100; // g_Empire_NoPlanetDaysLeft
        for (uint32_t a : {0xa01594u, 0x9ff798u, 0xa015e0u, 0xa0162cu, 0x9fbf78u, 0xa01548u, 0x9ff6ecu, 0x9ff738u})
            m.at<int32_t>(a + ui * 4) = 0;
        m.at<int32_t>(0xa03aec + ui * 4) = 1; // g_AI_WarState
        if (m.at<uint8_t>(0x6e12e5 + ui))     // g_Empire_IsMainEmpire
            process_ai_agents(game, i + 1, true);
    }
    const int n = m.at<int32_t>(kEmpireCount);
    for (int a = 0; a < n; a++) {
        const uint32_t ua = static_cast<uint32_t>(a);
        std::memset(m.ptr(0x9fc034 + ua * 0x24, static_cast<uint32_t>(n) * 4), 0, static_cast<std::size_t>(n) * 4);
        for (int b = 0; b < n; b++) {
            const uint32_t r = 0x9fc452 + ua * 0x2d2 + static_cast<uint32_t>(b) * 0x26; // g_DiplomacyMatrix_Grudge
            for (int off : {0x18, 0x0, -0xa, -0x8, -0x6, -0x4, -0x2, 0x2, 0x4, 0x6, 0x8, 0xa, 0xc, 0xe, 0x10, 0x12, 0x14, 0x16})
                m.at<int16_t>(r + static_cast<uint32_t>(off)) = 0;
            for (int off : {0x18, -0x8, -0x6, -0x4, 0x2, 0x4, 0x6, 0x12, 0x14})
                m.at<int16_t>(r + static_cast<uint32_t>(off)) = 5000;
            m.at<uint8_t>(r + 0x1b) = 3;
            m.at<uint8_t>(r + 0x1a) = 0;
        }
    }
    empire_daily_update(game);
    for (int e = 1; e <= n; e++)
        if (m.at<int32_t>(0x99c5d8 + static_cast<uint32_t>(e - 1) * 4) == 0) // g_EmpirePlanetCount
            m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e)) = 0;
    for (int e = 0; e < n; e++)
        for (uint32_t k = 0; k < 10; k++) {
            const uint32_t q = 0x9ff9ac + static_cast<uint32_t>(e) * 0x18c + k * 0x24; // g_AI_ProdPlan
            m.at<int32_t>(q - 0x10) = 0;
            m.at<int32_t>(q) = 0;
            m.at<int16_t>(q - 0x1a) = 0;
            m.at<int32_t>(q - 0xc) = 0;
            m.at<int32_t>(q + 4) = 0;
            m.at<int16_t>(q - 0x18) = 0;
            m.at<int32_t>(q - 8) = 0;
        }
}

} // namespace ig2
