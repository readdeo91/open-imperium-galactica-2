#include "core/charts.h"

#include "core/game.h"
#include "core/globals.h"

#include <cmath>
#include <cstring>

namespace ig2 {
namespace {

constexpr uint32_t kHistory = 0x967150;  // g_InfoUI_ChartHistory: float [set][kind * 8 + empire][55]
constexpr uint32_t kSmoothed = 0x9620e0; // g_InfoUI_ChartSmoothed: the same layout
constexpr int kSeries = 0x37;            // 55 samples, the newest last

int32_t ftol(double v)
{
    return static_cast<int32_t>(static_cast<int64_t>(v));
}

// InfoUI_AddChartSample (0x4a97d0)(kind, empire index 0..7, set, value): the value
// becomes the series' last sample, and the smoothed series is rebuilt: entry k + 1
// = (h[k] + 2 h[k+1] + 4 h[k+2] + 5 h[k+3] + 5 h[k+4] + 4 h[k+5] + 2 h[k+6] + h[k+7])
// / 24 for k = 0..46, negative terms taken as 0. The window never reaches the new
// sample (index 54).
void add_chart_sample(Game& game, int kind, int empire, int set, int32_t value)
{
    auto& m = game.mem;
    const uint32_t base = static_cast<uint32_t>(set + (empire + kind * 8) * kSeries) * 4;
    m.at<float>(kHistory + base + 0xd8) = static_cast<float>(value);
    static constexpr float kWeight[8] = {1, 2, 4, 5, 5, 4, 2, 1};
    for (uint32_t k = 0; k < 47; k++) {
        float w[8];
        for (uint32_t j = 0; j < 8; j++) {
            const float h = m.at<float>(kHistory + base + (k + j) * 4);
            // h + h for the doubled terms, h * 4.0f / 5.0f for the others: each a float
            w[j] = kWeight[j] == 1 ? h : kWeight[j] == 2 ? static_cast<float>(h + h) : static_cast<float>(h * kWeight[j]);
            if (w[j] < 0.0f)
                w[j] = 0.0f;
        }
        // summed from the last term to the first, then divided by 24.0f
        double sum = w[7];
        for (int j = 6; j >= 0; j--)
            sum += w[j];
        m.at<float>(kSmoothed + base + k * 4) = static_cast<float>(sum / 24.0);
    }
}

// sqrt(+0x30 * +0x2c) of a unit design, the strength the charts use
double design_strength(Game& game, int empire, int design)
{
    const uint8_t* d = game.design(empire, design);
    int32_t a = 0, b = 0;
    std::memcpy(&a, d + 0x30, 4);
    std::memcpy(&b, d + 0x2c, 4);
    return std::sqrt(static_cast<double>(a * b));
}

} // namespace

int fleet_get_space_power(Game& game, int fleet)
{
    auto& m = game.mem;
    const int owner = game.fleet(fleet)[0x15];
    int32_t power = 0;
    for (int u = 1; u <= m.at<int32_t>(0x990004); u++) { // g_FleetUnitCount
        const uint8_t* U = game.fleet_unit(u);
        int16_t f = 0, design = 0;
        std::memcpy(&f, U, 2);
        std::memcpy(&design, U + 2, 2);
        if (f == fleet && design != 0x7fff)
            power = ftol(design_strength(game, owner, design) + static_cast<double>(power));
    }
    for (int s = 1; s <= m.at<int32_t>(0x96df60); s++) { // g_TankStackCount
        const uint32_t S = 0x999fa0 + static_cast<uint32_t>(s) * 8;
        const int16_t design = m.at<int16_t>(S + 2);
        if (m.at<int16_t>(S) != fleet || design == 0x7fff || !game.design(owner, design)[0x36])
            continue;
        power = ftol(design_strength(game, owner, design) * static_cast<double>(m.at<int32_t>(S + 4)) +
                     static_cast<double>(power));
    }
    return power;
}

void info_take_chart_samples(Game& game, int set)
{
    auto& m = game.mem;
    const int max_planets = m.at<int32_t>(0x6d2cf4);
    const int fleets = m.at<int32_t>(0x993a58); // g_FleetCount
    const auto rec = [](int p) { return g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize; };
    for (int i = 0; i < 8; i++) {
        const int e = i + 1;
        for (int kind = 0; kind < 10; kind++) {
            const uint32_t s = kHistory + static_cast<uint32_t>(set + (i + kind * 8) * kSeries) * 4;
            std::memmove(m.ptr(s, 0x36 * 4), m.ptr(s + 4, 0x36 * 4), 0x36 * 4);
        }
        if (!m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(e))) { // g_EmpireActiveFlags
            for (int kind = 0; kind < 10; kind++)
                add_chart_sample(game, kind, i, set, -1);
            continue;
        }
        int32_t tax = 0, pop = 0, planets = 0;
        for (int p = 1; p <= max_planets; p++)
            if (m.at<uint8_t>(rec(p) + 0x20) == e)
                tax += m.at<int32_t>(rec(p) + 0x44); // g_Planet_TaxLastMonth
        add_chart_sample(game, 0, i, set, tax);
        for (int p = 1; p <= max_planets; p++)
            if (m.at<uint8_t>(rec(p) + 0x20) == e)
                pop += m.at<int32_t>(rec(p) + 0x28); // g_Planet_Population
        add_chart_sample(game, 1, i, set, pop);
        for (int p = 1; p <= max_planets; p++)
            if (m.at<uint8_t>(rec(p) + 0x20) == e)
                planets++;
        add_chart_sample(game, 2, i, set, planets);
        int32_t space = 0;
        for (int f = 1; f <= fleets; f++)
            if (game.fleet(f)[0x15] == e)
                space += fleet_get_space_power(game, f);
        add_chart_sample(game, 3, i, set, space);

        // Ground power: the tank stacks of designs without +0x36 in its fleets, then
        // on its planets (all 200 slots, stack owner -planet).
        int32_t ground = 0;
        const auto add_stacks = [&](int holder) {
            for (int st = 1; st <= m.at<int32_t>(0x96df60); st++) {
                const uint32_t S = 0x999fa0 + static_cast<uint32_t>(st) * 8;
                const int16_t design = m.at<int16_t>(S + 2);
                if (m.at<int16_t>(S) != holder || design == 0x7fff || game.design(e, design)[0x36])
                    continue;
                ground = ftol(design_strength(game, e, design) * static_cast<double>(m.at<int32_t>(S + 4)) +
                              static_cast<double>(ground));
            }
        };
        for (int f = 1; f <= fleets; f++)
            if (game.fleet(f)[0x15] == e)
                add_stacks(f);
        for (int p = 1; p <= 200; p++)
            if (m.at<uint8_t>(rec(p) + 0x20) == e)
                add_stacks(-p);
        add_chart_sample(game, 4, i, set, ground);

        int32_t researched = 0;
        for (uint32_t item = 1; item <= 0xc0; item++)
            if (m.at<uint8_t>(0x982d7d + item * 0x114 + static_cast<uint32_t>(e)) == 5)
                researched++;
        add_chart_sample(game, 5, i, set, researched);
        int32_t spies = 0;
        const int slots = m.at<int32_t>(0x990370 + static_cast<uint32_t>(i) * 4); // g_Empire_SpySlotCount_E1
        for (int k = 0; k < slots; k++) {
            const uint32_t R = 0x994368 + static_cast<uint32_t>(i) * 0x3dc + static_cast<uint32_t>(k) * 0x4c;
            if (m.at<int16_t>(R + 6) == 0 && m.at<int16_t>(R) > 0)
                spies += m.at<uint8_t>(R + 0x30);
        }
        add_chart_sample(game, 6, i, set, spies);
        const int32_t won = m.at<int32_t>(0x962084 + static_cast<uint32_t>(i) * 4); // g_Empire_BattlesWon
        add_chart_sample(game, 7, i, set, won);
        int32_t attitude = 0;
        for (int c = 1; c <= 18; c++)
            if (m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(c))) {
                attitude += m.at<int16_t>(0x9fc172 + static_cast<uint32_t>(e * 19 + c) * 0x26); // g_DiplomacyMatrix_Attitude
                if (attitude < 0)
                    attitude = 0;
            }
        add_chart_sample(game, 8, i, set, attitude);
        double total = (static_cast<double>(spies) + static_cast<double>(researched)) * 10.0 +
                       static_cast<double>(planets) * 100.0;
        total += static_cast<double>(pop) / 100.0;
        total += static_cast<double>(tax) / 10.0;
        total += static_cast<double>(ground);
        total += static_cast<double>(space);
        total = total / 10.0 + static_cast<double>(won * 10);
        add_chart_sample(game, 9, i, set, ftol(total));
    }
}

void info_sample_charts_monthly(Game& game)
{
    auto& m = game.mem;
    const int32_t month = m.at<int32_t>(0x993284); // g_Game_CurrentMonth
    if (m.at<int32_t>(0x9620cc) != month) {        // g_InfoUI_ChartSampleMonth
        info_take_chart_samples(game, 0);
        m.at<int32_t>(0x9620cc) = month;
    }
}

} // namespace ig2
