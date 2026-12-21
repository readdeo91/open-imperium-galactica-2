#include "core/notify.h"
#include "core/economy.h"

#include "core/ai_daily.h"
#include "core/buildings.h"
#include "core/campaign.h"
#include "core/game.h"
#include "core/globals.h"
#include "core/planets.h"
#include "core/story.h"
#include "core/trade.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace ig2 {

namespace {

constexpr uint32_t kRecords = 0x96f520; // planet records, 0x188 bytes (+0x20 = owner)
constexpr uint32_t kTypes = 0x6a2288;   // g_BuildingTypeData, 0x24 bytes per type
constexpr int kMaxType = 0x37;          // the stack tables hold types 1..0x37

int ftol(double v) { return static_cast<int>(static_cast<int64_t>(v)); }

uint32_t rec(int p) { return kRecords + static_cast<uint32_t>(p) * 0x188; }
uint32_t type_rec(int t) { return kTypes + static_cast<uint32_t>(t) * 0x24; }

// A problem curve (g_ProblemCurve_*, 0x6daad0 + k*0x18: ints A, B, C, D, rate,
// weight; k 0 = morale, 1..19 the planet problems): C * (A/C)^((x*100/D)^-B),
// truncated. `x` is the ratio the caller divided out.
int problem_curve(const Memory& m, int k, double x)
{
    const uint32_t c = 0x6daad0 + static_cast<uint32_t>(k) * 0x18;
    const int32_t A = m.at<int32_t>(c), B = m.at<int32_t>(c + 4), C = m.at<int32_t>(c + 8), D = m.at<int32_t>(c + 12);
    const double t = x * 100.0 / static_cast<double>(D);
    const double e = std::pow(t, static_cast<double>(-B));
    const double r = std::pow(static_cast<double>(A) / static_cast<double>(C), e);
    return ftol(static_cast<double>(C) * r);
}

// num/den through the curve: 0 when num is 0, C when den is 0.
int problem_of(const Memory& m, int k, int num, int den)
{
    if (num == 0)
        return 0;
    if (den == 0)
        return m.at<int32_t>(0x6daad0 + static_cast<uint32_t>(k) * 0x18 + 8);
    return problem_curve(m, k, static_cast<double>(num) / static_cast<double>(den));
}

// exp(log((float)x) * 1.5) for x > 0, else 0 (the problems' weight into morale). log()
// comes back on the x87 stack in extended precision and only the product is stored as a
// double; the truncated sum shows it when x is a square (3600: 216000.00000000003, a
// double log gives 215999.99999999962). Long doubles truncate as the original's own code
// does for every x to 40,000, and for the inverse below to 4,000,000 (where long double
// is the x87's; elsewhere 65 and 29 of them are one off).
double weigh(int x)
{
    if (x <= 0)
        return 0.0;
    return static_cast<double>(std::exp(static_cast<long double>(static_cast<double>(std::log(static_cast<long double>(static_cast<float>(x))) * 1.5L))));
}

// The morale curve over a weighted problem sum: (100 - curve) * 10.
int morale_of(const Memory& m, int sum)
{
    const double d = sum == 0 ? 0.0
                              : static_cast<double>(std::exp(static_cast<long double>(
                                    static_cast<double>(std::log(static_cast<long double>(static_cast<float>(sum))) / 1.5L))));
    const int v = ftol(d) + 10000;
    const int c = v == 0 ? 0 : problem_curve(m, 0, static_cast<double>(v) / 10000.0);
    return (100 - c) * 10;
}

// Workers or energy shared out by category: the highest categories lose first
// what exceeds `limit`.
void trim_to(std::array<int32_t, 7>& by_cat, int total, int limit)
{
    int left = total;
    for (int c = 6; c >= 0; c--) {
        if (limit < left) {
            if (by_cat[c] < left - limit) {
                left -= by_cat[c];
                by_cat[c] = 0;
            } else {
                by_cat[c] = limit - left + by_cat[c];
                left = limit;
            }
        }
    }
}

// Planet weather (0x789b10 + (p-1)*0x8ec: +0 weather, +4 colony background):
// surface 2 and 5 planets have rain (2) half the time (always with info tag
// 0x776), surface 7 planets snow (1) half the time. The background moves 1..20
// steps on from the shared cursor, each step to the next background that shares a
// weather with the planet's surface.
void roll_weather(Game& game)
{
    auto& m = game.mem;
    const int n = m.at<int32_t>(0x6d2cf4); // g_MaxPlanets_Global
    for (int p = 1; p <= n; p++) {
        if (p == m.at<int32_t>(0x982960) && m.at<int32_t>(0x999f5c) == 1) // the planet on screen
            continue;
        const uint32_t w = 0x789b10 + static_cast<uint32_t>(p - 1) * 0x8ec;
        m.at<int32_t>(w) = 0;
        const uint8_t surface = m.at<uint8_t>(rec(p) + 0x22);
        if (surface == 2 || surface == 5)
            m.at<int32_t>(w) = (game.crt.rand() % 2 == 0 || planet_has_info_tag(game, p, 0x776)) ? 2 : 0;
        else if (surface == 7)
            m.at<int32_t>(w) = game.crt.rand() % 2 == 0 ? 1 : 0;
        const int map = m.at<uint8_t>(rec(p) + 0x23);
        if (map >= g::NumColonySurfaces(m))
            continue;
        const auto& surf = game.colony_surfaces.at(static_cast<std::size_t>(map));
        const int nw = surf.raw[8];
        const uint32_t nb = static_cast<uint32_t>(g::NumColonyBackgrounds(m));
        int steps = game.crt.rand() % 20 + 1;
        uint32_t c = m.at<uint32_t>(0x8304f4); // g_ColonyBackground_Cursor
        for (; steps > 0; steps--) {
            if (++c == nb)
                c = 0;
            int wraps = 0;
            for (;;) {
                const auto& bg = game.colony_backgrounds.at(c);
                const int cnt = bg.raw[0x2c];
                bool shared = false;
                for (int i = 0; i < nw; i++)
                    for (int j = 0; j < cnt; j++)
                        if (surf.weathers.at(static_cast<std::size_t>(i)) == bg.weathers.at(static_cast<std::size_t>(j)))
                            shared = true;
                if (shared)
                    break;
                if (++c == nb) {
                    c = 0;
                    wraps++;
                }
                if (wraps > 2)
                    throw std::logic_error("RecalculateEmpireEconomy: no colony background fits the surface");
            }
        }
        m.at<uint32_t>(0x8304f4) = c;
        m.at<uint32_t>(w + 4) = c;
    }
}

// Building_FinishConstruction (0x433680)(slot, planet): the planet's ground groups
// standing on the slot lose their "under construction" bit; the rest is the colony
// view's models.
void building_finish_construction(Game& game, int slot, int planet)
{
    reset_planet_unit_states(game, planet, slot);
    if (planet == game.mem.at<int32_t>(0x982960) && game.mem.at<int32_t>(0x99c008) == 3 && // g_CurrentViewMode
        game.mem.at<uint8_t>(0x96e40c) == 0)                                                 // g_UI_AnimInProgress
    {
        if (game.building_finished)
            game.building_finished(slot);
        else
            game.not_ported("Building_FinishConstruction: the colony view");
    }
}

} // namespace

int item_get_price(Game& game, int empire, int item)
{
    auto& m = game.mem;
    const uint8_t race = m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(empire)); // g_Empire_Race
    const auto price = [&](int i) { return m.at<int32_t>(0x982d4c + static_cast<uint32_t>(i) * 0x114); }; // g_Item_Price
    if ((race == 4 || race == 7) && item == 0xd)
        return ftol(static_cast<double>(price(0xd)) * 0.75);
    if (race == 5 && (item <= 0x50 || item >= 0x91) && item != 0xd && item != 0xe)
        return ftol(static_cast<double>(price(item)) * 0.7000001);
    return price(item);
}

int planet_find_info_tag_in_range(Game& game, int planet, int lo, int hi)
{
    for (int k = 1; k <= 5; k++) {
        const int16_t t = game.mem.at<int16_t>(rec(planet) + 0x168 + static_cast<uint32_t>(k) * 2); // g_Planet_InfoTags
        if (t >= lo && t <= hi)
            return t;
    }
    return 0;
}

void recalculate_empire_economy(Game& game, bool full, int only)
{
    auto& m = game.mem;
    const int max_planets = m.at<int32_t>(0x6d2cf4);
    const int player = m.at<int32_t>(0x6d2c68);
    const bool network = m.at<uint8_t>(0x99c582) != 0;
    const int year = m.at<int32_t>(0x990458), month = m.at<int32_t>(0x993284), day = m.at<int32_t>(0x993f08);

    // The best auto-build per empire 1..18: building type, score, planet.
    std::array<int32_t, 19> ab_type{}, ab_score{}, ab_planet{};
    // What the whole recalculation found last time (read by the auto-build).
    std::array<std::array<int32_t, 3>, 19> old_labs{};
    std::array<int32_t, 9> old_spy_centres{}, old_trade_ports{};

    if (full)
        roll_weather(game);

    const bool first_day = day == 1 && full && only == 0;
    m.at<int32_t>(0x824bb4) = day; // g_Economy_LastRunDay (never read)
    if (first_day)
        for (uint32_t i = 0; i < 18; i++) {
            m.at<int32_t>(0x999b7c + i * 4) = 0; // g_Empire_TaxIncomeTotal[1..18]
            m.at<int32_t>(0x992c78 + i * 4) = 0; // g_Empire_PopPointsTotal[1..18]
        }

    if (only == 0) {
        for (int e = 1; e <= 18; e++)
            for (int i = 0; i < 3; i++) {
                const uint32_t o = static_cast<uint32_t>(e) * 16 + static_cast<uint32_t>(i) * 4;
                old_labs[e][i] = m.at<int32_t>(0x990200 + o); // g_Empire_LabBuildings
                // g_Empire_LabCounts: the player starts from the story's lab bonus
                m.at<int32_t>(0x6da9a0 + o) = (e == player && !network) ? m.at<int32_t>(0xba1434 + static_cast<uint32_t>(i) * 4) : 0;
                m.at<int32_t>(0x990200 + o) = 0;
            }
        for (uint32_t e = 1; e <= 8; e++)
            m.at<int32_t>(0x9965e4 + e * 4) = 1; // g_Empire_SpyLimit
        for (uint32_t e = 1; e <= 8; e++) {
            old_spy_centres[e] = m.at<int32_t>(0x96e410 + e * 4); // g_Empire_SpyCentreCount
            m.at<int32_t>(0x96e410 + e * 4) = 1;
        }
        for (uint32_t e = 1; e <= 8; e++) {
            old_trade_ports[e] = m.at<int32_t>(0x98ffcc + e * 4); // g_Empire_TradePortCount
            m.at<int32_t>(0x98ffcc + e * 4) = 0;
        }
        for (uint32_t p = 1; p <= 200; p++) {
            m.at<int32_t>(0x992d48 + p * 4) = 1; // g_Planet_RepairRate
            m.at<int32_t>(0x996968 + p * 4) = 0; // g_Planet_GunStrength
            m.at<int32_t>(0x96e468 + p * 4) = 0; // g_Planet_DefenceFirepower
            m.at<int32_t>(0x99c10c + p * 4) = 0; // g_Planet_FortressStrength
        }
        // The global morale penalty fades towards 0 by its step.
        int32_t& g = m.at<int32_t>(0x9939c4);
        const int32_t step = m.at<int32_t>(0x996590);
        if (g >= 1) {
            g -= step;
            if (g < 0)
                g = 0;
        } else if (g < 0) {
            g += step;
            if (g >= 1)
                g = 0;
        }
    }

    for (int p = 1; p <= max_planets; p++) {
        const uint32_t R = rec(p);
        int owner = m.at<uint8_t>(R + 0x20);
        if (owner == 0 || (only != 0 && only != p))
            continue;
        auto& list = game.buildings.at(static_cast<std::size_t>(p));
        const auto used = [&] { return m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(p) * 4); }; // g_Planet_BuildingSlotsUsed
        const auto bt = [&](int t, uint32_t off) { return m.at<int32_t>(type_rec(t) + off); };
        const auto cat = [&](int t) { return m.at<uint8_t>(type_rec(t) + 2); };

        std::array<int32_t, 7> energy{}, workers{};
        int buildings = 0;
        int32_t& count = m.at<int32_t>(0x99dfac + static_cast<uint32_t>(p) * 4); // g_Planet_BuildingCount
        count = 0;
        // Pass 1: the built, undamaged buildings that are not switched off want
        // their workers and energy.
        for (int s = 1; s <= used(); s++) {
            auto& b = list.at(static_cast<std::size_t>(s));
            const int t = b.type();
            uint8_t& fl = b.raw[0x19];
            if (t == 0) {
                fl &= 0xfe;
                continue;
            }
            buildings++;
            count++;
            if (b.get<int16_t>(8) != 0) {
                fl &= 0xfe;
                continue;
            }
            if (m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(owner)) != 1) // a computer's buildings are never off
                fl &= 0xdf;
            const bool damaged = !(b.get<int32_t>(4) * 2 <= bt(t, 8) || (t > 0x1b && t < 0x2c));
            const uint8_t old = fl;
            if (!damaged && !(old & 0x20)) {
                energy[cat(t)] += bt(t, 0xc);
                workers[cat(t)] += bt(t, 0x10);
                fl = static_cast<uint8_t>((old & 0xfb) | 1);
            } else {
                fl = static_cast<uint8_t>((damaged ? 4 : 0) | (old & 0xfa));
            }
        }
        int total_workers = 0;
        for (int c = 0; c < 7; c++)
            total_workers += workers[c];
        const int pop = m.at<int32_t>(R + 0x28);
        trim_to(workers, total_workers, pop);
        m.at<int32_t>(R + 0x50) = total_workers; // g_Planet_WorkersNeeded
        // Pass 2: workers (info tag -1651 stops types 0x13..0x16).
        const bool stopped = planet_has_info_tag(game, p, -1651);
        for (int s = 1; s <= used(); s++) {
            auto& b = list.at(static_cast<std::size_t>(s));
            const int t = b.type();
            uint8_t& fl = b.raw[0x19];
            if (stopped && t > 0x12 && t < 0x17)
                fl &= 0xfe;
            const uint8_t old = fl;
            fl = old & 0xb7;
            if (t != 0 && (old & 1)) {
                if (workers[cat(t)] < bt(t, 0x10))
                    fl = static_cast<uint8_t>((old & 0xb6) | 0x40);
                else
                    workers[cat(t)] -= bt(t, 0x10);
            }
        }
        // Energy from the working power plants (0x34..0x37) and the colony hub (1).
        int produced = 0;
        for (int s = 1; s <= used(); s++) {
            const auto& b = list.at(static_cast<std::size_t>(s));
            const int t = b.type();
            if (t > 0 && (b.raw[0x19] & 1) && ((t >= 0x34 && t <= 0x37) || t == 1)) {
                const int hp = bt(t, 8);
                const int32_t x = static_cast<int32_t>(static_cast<uint32_t>(hp - b.get<int32_t>(4)) * b.raw[0x18] *
                                                       static_cast<uint32_t>(bt(t, 0x14)));
                produced += x / hp;
            }
        }
        int demand = 0;
        for (int c = 0; c < 7; c++)
            demand += energy[c];
        trim_to(energy, demand, produced);
        m.at<int32_t>(R + 0x48) = produced; // g_Planet_EnergyProduced
        m.at<int32_t>(R + 0x4c) = demand;   // g_Planet_EnergyDemand
        // Pass 3: energy.
        for (int s = 1; s <= used(); s++) {
            auto& b = list.at(static_cast<std::size_t>(s));
            const int t = b.type();
            uint8_t& fl = b.raw[0x19];
            if (t != 0 && (fl & 1)) {
                if (energy[cat(t)] < bt(t, 0xc)) {
                    fl = static_cast<uint8_t>((fl & 0xfe) | 8);
                } else {
                    energy[cat(t)] -= bt(t, 0xc);
                    fl &= 0xf7;
                }
            }
        }
        // Pass 4: counts by type: idle (incl. unbuilt), working, unbuilt, output.
        std::array<int32_t, kMaxType + 1> idle{}, working{}, unbuilt{}, out{};
        for (int s = 1; s <= used(); s++) {
            auto& b = list.at(static_cast<std::size_t>(s));
            const int t = b.type();
            if (t == 0)
                continue;
            if (t > kMaxType)
                throw std::logic_error("RecalculateEmpireEconomy: building type past the stack tables");
            const bool scaled = m.at<uint8_t>(type_rec(t) + 0x20) != 0; // OutputScaled
            if (b.raw[0x19] & 1) {
                const int hp = bt(t, 8);
                b.set<int16_t>(0x1c, static_cast<int16_t>(bt(t, 0x10)));
                b.set<int16_t>(0x1a, static_cast<int16_t>(bt(t, 0xc)));
                const int16_t health = static_cast<int16_t>(((hp - b.get<int32_t>(4)) << 8) / hp);
                b.set<int16_t>(0x1e, health);
                if (scaled) {
                    const int32_t x = static_cast<int32_t>(b.raw[0x18]) * bt(t, 0x14) * health;
                    out[t] += (x + ((x >> 31) & 0xff)) >> 8;
                } else {
                    out[t]++;
                }
                working[t]++;
            } else {
                const int16_t left = b.get<int16_t>(8);
                if (left == 0 && m.at<uint8_t>(type_rec(t) + 0x21) != 0) { // WorksUnpowered
                    if (scaled) {
                        const int32_t x = static_cast<int32_t>(b.get<int16_t>(0x1e)) * b.raw[0x18] * bt(t, 0x14);
                        out[t] += (x + ((x >> 31) & 0xff)) >> 8;
                    } else {
                        out[t]++;
                    }
                }
                idle[t]++;
                if (left != 0)
                    unbuilt[t]++;
            }
        }

        if (full) {
            // Revolts: g_Planet_RevoltCounter rises below morale 200, falls above 299.
            const int morale_was = m.at<int32_t>(R + 0x30);
            const bool can_revolt = owner <= 8 && m.at<uint8_t>(R + 0x186) == 0; // Planet_CanRevolt
            if (can_revolt && (network || m.at<uint8_t>(R + 0x64) == 0)) {
                int32_t& revolt = m.at<int32_t>(0x996620 + static_cast<uint32_t>(p) * 4);
                if (morale_was < 100)
                    revolt++;
                if (morale_was < 200)
                    revolt++;
                if (morale_was > 299)
                    revolt--;
                if (morale_was > 399)
                    revolt = 0;
                if (morale_was < 200) {
                    if (revolt < 30 && revolt % 5 == 0 && owner == player)
                        add_game_message(game, 9, planet_name(game, p), true, false);
                    if (revolt > 30) {
                        if (owner == player)
                            add_game_message(game, 8, planet_name(game, p), true, true);
                        const int r = planet_resolve_revolt(game, p, 0, true);
                        if (r == 2)
                            story_trigger_special(game, 0x15, p);
                        else if (r == 3)
                            story_trigger_special(game, 0x16, p);
                    }
                }
            }
            // Construction: 300 + 900 per colony hub output each time.
            const int hub = out[1];
            for (int s = 1; s <= used(); s++) {
                auto& b = list.at(static_cast<std::size_t>(s));
                const uint16_t left = b.get<uint16_t>(8);
                if (b.type() == 0 || left == 0)
                    continue;
                const int v = static_cast<int>(left) - hub * 900 - 300;
                b.set<uint16_t>(8, static_cast<uint16_t>(v < 1 ? 0 : v));
                if (v < 1) {
                    building_finish_construction(game, s, p);
                    recalculate_empire_economy(game, false, p);
                }
            }

            // A revolt gives the planet to another empire: from here on the original
            // reads the owner again at each use (its auto-build and taxes are the new one's).
            owner = m.at<uint8_t>(R + 0x20);

            // The planet's problems 1..19 (0 where nothing feeds them).
            std::array<int32_t, 20> val{};
            val[1] = demand == 0 ? 0 : (produced == 0 ? m.at<int32_t>(0x6daaf0) : problem_curve(m, 1, static_cast<double>(demand) / produced));
            // Food: farms' output + 5000; info tags 200..204 export part of it.
            const int food = out[5] + 5000 + out[4];
            float keep = 1.0f, ship = 0.0f;
            const int tag = planet_find_info_tag_in_range(game, p, 200, 204);
            if (tag != 0) {
                static constexpr float kKeep[5] = {0.9f, 0.85f, 0.75f, 0.65f, 0.5f};
                keep = kKeep[tag - 200];
                ship = static_cast<float>(1.0f - static_cast<double>(keep));
            }
            if (planet_has_info_tag(game, p, 0x5d3) || m.at<int32_t>(0xba13b8) == p) { // g_Food_HalvedPlanetID
                keep = static_cast<float>(static_cast<double>(keep) * 0.5);
                ship = static_cast<float>(static_cast<double>(ship) * 0.5);
            }
            if (pop != 0) {
                const float cap = static_cast<float>(static_cast<double>(static_cast<float>(food)) * keep);
                val[2] = cap == 0.0f ? m.at<int32_t>(0x6dab08) : problem_curve(m, 2, static_cast<double>(pop) / static_cast<double>(cap));
            }
            if (tag != 0) {
                const float sent = static_cast<float>(static_cast<double>(static_cast<float>(food)) * ship);
                int32_t& exported = m.at<int32_t>(0xba13c4); // g_Story_FoodExportTotal
                exported = ftol(static_cast<double>(static_cast<float>(exported)) + static_cast<double>(sent));
            }
            val[3] = problem_of(m, 3, pop, out[3] * 12000 + 5000 + out[2] * 7000); // living space
            // Hospitals; a virus halves their room and counts its days down.
            const int beds = (out[6] * 5 + 5) * 1500;
            int16_t& virus = m.at<int16_t>(R + 0xb8);
            if (virus == 0) {
                val[4] = problem_of(m, 4, pop, beds);
                if (m.at<int32_t>(0xba13c8) != 0) { // g_StoryManager_HasVirus: tag 0x65, too few beds
                    if (beds / 2 > pop)
                        planet_add_info_tag(game, p, 0x65, false);
                    else
                        planet_remove_info_tag(game, p, 0x65, true);
                }
            } else {
                const int half = beds / 2;
                val[4] = problem_of(m, 4, pop, half);
                const int r = game.rng.draw(3, 1, 100);
                const int whole = half / pop;
                const double frac = (static_cast<double>(static_cast<float>(half)) / static_cast<float>(pop) -
                                     static_cast<float>(whole)) * 100.0;
                const int cut = whole + (frac > static_cast<float>(r) ? 1 : 0);
                virus = static_cast<int16_t>(virus - cut);
                if (virus <= 0) {
                    planet_remove_info_tag(game, p, 100, false);
                    virus = 0;
                    planet_cure_virus(game, p);
                }
            }
            // Families held hostage (g_Empire_HostageKind -> g_Morale_CapturedFamilyTable).
            const int hostage = owner <= 8 ? m.at<int32_t>(0x9965c0 + static_cast<uint32_t>(owner) * 4) : 0;
            val[6] = m.at<int32_t>(0x6d3a74 + static_cast<uint32_t>(hostage) * 4);
            // Recreation: each kind of building adds less the more there are.
            const auto room = [&](int n, double w) {
                return (2.0 - 2.0 / (static_cast<double>(static_cast<float>(n)) + 1.0)) * w;
            };
            double fun = room(out[0xd], 30000.0);
            fun = fun + room(out[0xc], 14000.0);
            fun = fun + room(out[0xb], 8000.0);
            fun = fun + room(out[0xa], 4000.0);
            const int fun_room = ftol(fun + 3000.0);
            val[10] = problem_of(m, 10, pop, fun_room);
            // Fear of the self-destruct device (type 0x2b), by race.
            if (out[0x2b] > 0) {
                int v = game.rng.draw(3, -1, 1);
                const int fear = m.at<int32_t>(0x6d3c14 + static_cast<uint32_t>(m.at<uint8_t>(R + 0x21)) * 4);
                if (v > fear)
                    v = fear;
                if (v < fear / 2)
                    v = fear / 2;
                val[11] = v;
            }
            // No colony hub working: 10..20.
            if (hub == 0) {
                int v = game.rng.draw(3, -1, 1);
                if (v > 20)
                    v = 20;
                else if (v < 10)
                    v = 10;
                val[12] = v;
            }
            if (out[0xd] == 0 && pop != 0) // stadium
                val[13] = problem_curve(m, 13, static_cast<double>(pop) / 30000.0);
            val[16] = problem_of(m, 16, pop, out[7] + 10000); // criminals
            int dirt = 0;
            for (int t = 0x13; t <= 0x18; t++)
                dirt += out[t];
            val[18] = problem_of(m, 18, dirt, out[0xa] * 8000 + 5000); // contamination
            // Taxes.
            static constexpr int kTax[8] = {0, 6, 10, 15, 21, 27, 35, 43};
            const uint8_t level = m.at<uint8_t>(R + 0x34);
            const int tax = level <= 7 ? kTax[level] : 0; // past 7: the slot's previous value, 0 here
            val[19] = ((pop + 250000) / 250000) * tax - 3 + ((month + year + p) * 3) % 7;
            if (val[19] < 0)
                val[19] = 0;
            if (virus == 0) {
                m.at<int32_t>(0x6dab40) = 10; // g_ProblemCurve_Hospital_Rate / _Weight
                m.at<int32_t>(0x6dab44) = 100;
            } else {
                m.at<int32_t>(0x6dab40) = 200;
                m.at<int32_t>(0x6dab44) = 400;
            }
            // The problem levels move towards val*10000; the weighted levels make the
            // morale, the weighted targets the target morale.
            int now_sum = 0, target_sum = 0;
            for (int k = 1; k <= 19; k++) {
                const uint32_t cv = 0x6daad0 + static_cast<uint32_t>(k) * 0x18;
                const int32_t rate = m.at<int32_t>(cv + 0x10), weight = m.at<int32_t>(cv + 0x14);
                const int target = val[k] * 10000;
                val[k] = target;
                int32_t& lv = m.at<int32_t>(R + 0x11c + static_cast<uint32_t>(k - 1) * 4); // g_Planet_ProblemLevels
                const float ratio = static_cast<float>(static_cast<double>(static_cast<float>(lv)) / static_cast<float>(target + 1));
                int step = 50;
                if (ratio > 1.5 || ratio < 0.66)
                    step = 250;
                if (ratio > 2.0f || ratio < 0.5)
                    step *= 5;
                if (target > lv)
                    lv += std::min(step * rate, target - lv);
                else
                    lv -= std::min(step * rate, lv - target);
                now_sum = ftol(static_cast<double>(now_sum) + weigh(lv * weight / 10000));
                target_sum = ftol(static_cast<double>(target_sum) + weigh(target * weight / 10000));
            }
            if (now_sum < 0)
                throw std::logic_error("RecalculateEmpireEconomy: negative problem sum");
            int morale = morale_of(m, now_sum);
            int target_morale = morale_of(m, target_sum);
            target_morale = target_morale < 0 ? 0 : (target_morale > 999 ? 999 : target_morale);
            m.at<int32_t>(0x99621c + static_cast<uint32_t>(p) * 4) = target_morale; // g_Planet_TargetMorale
            if (!network) {
                const int goal = planet_has_info_tag(game, p, 0x91b) ? 200 : 0;
                int32_t& pen = m.at<int32_t>(R + 0x174);          // g_Planet_MoralePenalty
                const int32_t pstep = m.at<int32_t>(R + 0x178); // g_Planet_MoralePenaltyStep
                if (pen > goal) {
                    pen -= pstep;
                    if (pen < goal)
                        pen = goal;
                }
                if (pen < goal) {
                    pen += pstep;
                    if (pen > goal)
                        pen = goal;
                }
                morale -= pen + m.at<int32_t>(0x9939c4);
                if (planet_has_info_tag(game, p, -8060) && morale > 200)
                    morale = 190;
                else
                    morale = morale < 0 ? 0 : (morale > 999 ? 999 : morale);
            }
            m.at<int32_t>(R + 0x30) = morale; // g_Planet_Morale

            // Population growth, once a month.
            int32_t& people = m.at<int32_t>(R + 0x28);
            int32_t& change = m.at<int32_t>(R + 0x2c); // g_Planet_PopulationChange
            if (first_day) {
                const int mor = morale - morale % 100;
                const uint8_t race = m.at<uint8_t>(R + 0x21), surface = m.at<uint8_t>(R + 0x22);
                const int32_t rate = m.at<int32_t>(0x6d3c50 + (static_cast<uint32_t>(race) * 9 + surface) * 4); // g_RacePlanetTypeGrowthRate
                float g = static_cast<float>(static_cast<double>(static_cast<float>(rate)) / 100.0f);
                if (out[9] > 0)
                    g = static_cast<float>(static_cast<double>(g) + 0.1);
                if (mor < 400)
                    g = 1.0f;
                const int a = ftol(static_cast<double>(static_cast<float>(mor / 10 - 40)) * g * 300.0 / 50.0);
                const int b = ftol(static_cast<double>(g) * 300.0 / 5.0);
                const int hi = ftol(static_cast<double>(b) * 1.5);
                int32_t& delta = m.at<int32_t>(0x809ab0); // g_Population_Delta
                if (a > 0)
                    delta = game.rng.draw(3, b / 2, hi) + change;
                else
                    delta = change - game.rng.draw(3, b / 2, hi);
                if (std::abs(delta) > std::abs(a))
                    delta = game.rng.draw(3, -30, 30) + a;
                if (hub == 0 && delta > 0)
                    delta = 0;
                const int old = people;
                if (!planet_has_info_tag(game, p, -8010) || network)
                    people = people + game.rng.draw(3, -10, 10) + delta;
                if (people < 1100)
                    people = game.rng.draw(3, 0, 100) + 1100;
                change = people - old;
            }
            // Taxes, every sixth day; paid out on the first of the month.
            if (day % 6 == 1) {
                int v = people / 500;
                if (planet_has_info_tag(game, p, 0xc30))
                    v = ftol(static_cast<double>(v) * 1.1);
                if (!planet_has_info_tag(game, p, -3140)) {
                    m.at<int32_t>(R + 0x38) += v;                                       // g_Planet_PopPointsAccrued
                    m.at<int32_t>(R + 0x40) += m.at<uint8_t>(R + 0x34) * v * 5;          // g_Planet_TaxAccrued
                }
                if (first_day) {
                    const int32_t taxes = m.at<int32_t>(R + 0x40), points = m.at<int32_t>(R + 0x38);
                    m.at<int32_t>(0x999b78 + static_cast<uint32_t>(owner) * 4) += taxes;  // g_Empire_TaxIncomeTotal
                    m.at<int32_t>(0x992c74 + static_cast<uint32_t>(owner) * 4) += points; // g_Empire_PopPointsTotal
                    add_empire_money(game, owner, 0, static_cast<double>(taxes));        // AddEmpireMoney_Logged
                    m.at<int32_t>(R + 0x3c) = points;
                    m.at<int32_t>(R + 0x44) = taxes;
                    m.at<int32_t>(R + 0x38) = 0;
                    m.at<int32_t>(R + 0x40) = 0;
                }
            }
            int32_t& wait = m.at<int32_t>(R + 0x68); // g_Planet_AutoBuildWait
            if (++wait > 100)
                wait = 100;

            // The auto-build: the empire's best candidate building over its planets.
            const uint8_t mode = m.at<uint8_t>(R + 0x6c), prio = m.at<uint8_t>(R + 0x6d);
            if (!(year == 2327 && month == 3) && mode > 0 && prio > 0) {
                const auto slot_best = [&](int s) -> int32_t& { return m.at<int32_t>(0x808ef8 + static_cast<uint32_t>(s) * 4); };
                const auto first = [&](int s) { return m.at<int32_t>(0x6aeb6c + static_cast<uint32_t>(s) * 4); };
                const auto last = [&](int s) { return m.at<int32_t>(0x6aebe0 + static_cast<uint32_t>(s) * 4); };
                const auto plan = [&](int i) { return m.at<int32_t>(0x776180 + (static_cast<uint32_t>(mode) * 51 + static_cast<uint32_t>(i)) * 4); };
                if (working[1] < 1) {
                    if (idle[1] == 0) { // no colony hub: build one first
                        ab_type[owner] = 1;
                        ab_score[owner] = 2000000000;
                        ab_planet[owner] = p;
                    }
                } else {
                    // The newest researched type of each of the 28 slots.
                    for (int s = 0; s < 28; s++) {
                        int best = 0;
                        for (int t = first(s); t <= last(s); t++)
                            if (m.at<uint8_t>(0x982d7d + static_cast<uint32_t>(m.at<uint8_t>(type_rec(t))) * 0x114 + static_cast<uint32_t>(owner)) == 5)
                                best = t;
                        slot_best(s) = best;
                    }
                    std::array<int32_t, 17> have{}, want{};
                    for (int s = 0; s < 16; s++)
                        for (int t = first(s); t <= last(s); t++)
                            have[s + 1] += idle[t] + working[t];
                    // Walk the mode's build list until a slot is wanted more than there is.
                    int i = 1, v = 0;
                    do {
                        v = plan(i);
                        if (v < 0 || v > 16)
                            throw std::logic_error("RecalculateEmpireEconomy: auto-build list entry out of range");
                        if (v > 0)
                            want[v]++;
                        i++;
                        if (v == 0x10 && owner <= 8 && old_trade_ports[owner] >= 1)
                            v = 0;
                    } while (i <= 50 && plan(i) > 0 && (want[v] <= have[v] || m.at<int32_t>(0x808ef4 + static_cast<uint32_t>(v) * 4) == 0));
                    const int listed = plan(i - 1);
                    int chosen = 0;
                    if (want[listed] > have[listed]) {
                        chosen = listed;
                        if (listed >= 5 && listed <= 7) { // labs: the kind the empire has fewest of
                            const auto& L = old_labs[owner];
                            chosen = 5;
                            if (L[1] * 18 < L[0] * 10)
                                chosen = 6;
                            if (L[2] * 18 < L[0] * 10 && L[2] * 10 < L[1] * 10)
                                chosen = 7;
                        } else if (listed == 0xd && owner <= 8 && old_spy_centres[owner] >= 12) {
                            chosen = 0;
                        }
                    }
                    int best_slot = 0, best_val = 0;
                    if (demand < produced) {
                        int thr = m.at<int32_t>(0x7fa9fc + static_cast<uint32_t>(mode) * 4); // g_AutoBuild_ProblemThreshold
                        if (prio == 1)
                            thr = ftol(static_cast<double>(thr) * 1.5);
                        if (prio == 3)
                            thr = ftol(static_cast<double>(thr) * 0.66);
                        for (int s = 0; s < 28; s++) {
                            const int idx = s + 1;
                            const int prob = m.at<int32_t>(0x6aeaf8 + static_cast<uint32_t>(s) * 4); // g_AutoBuild_SlotProblem
                            const int t = slot_best(s);
                            if (prob < 0 || t <= 0)
                                continue;
                            const int32_t level_now = m.at<int32_t>(R + 0x118 + static_cast<uint32_t>(prob) * 4);
                            if (prob != 0) {
                                if (level_now < thr * 10000 || val.at(static_cast<std::size_t>(prob)) < thr * 10000)
                                    continue;
                            } else if (bt(t, 0x10) + m.at<int32_t>(R + 0x50) > people || idx != chosen) {
                                // (the population now, after the month's growth above, not `pop`)
                                continue;
                            }
                            if (idle[t] != 0)
                                continue;
                            int sum = 0;
                            if (prob == 10)
                                sum = idle[0xa] + idle[0xb] + idle[0xc] + idle[0xd];
                            else
                                for (int u = first(s); u <= last(s); u++)
                                    sum += idle[u];
                            for (int u = 1; u <= 0x33; u++)
                                sum += unbuilt[u];
                            if (sum != 0)
                                continue;
                            if (prob == 10 && out[t] >= 4)
                                continue;
                            if (thr == 0)
                                throw std::logic_error("RecalculateEmpireEconomy: auto-build threshold 0");
                            int value = level_now / thr;
                            if (prob == 0)
                                value = m.at<int32_t>(0x824c54 + static_cast<uint32_t>(mode) * 4) * 10000 / 10; // g_AutoBuild_PriorityPercent
                            if (prob == 10)
                                value = ftol(static_cast<double>(static_cast<float>(value)) /
                                             (3.0 - 2.0 / (static_cast<double>(static_cast<float>(out[t])) + 1.0)));
                            if (value > best_val) {
                                best_val = value;
                                best_slot = idx;
                            }
                        }
                    } else { // short of energy: a power plant
                        best_slot = 1;
                        best_val = 1000000;
                    }
                    if (best_slot == 0 || idle[m.at<int32_t>(0x808ef4 + static_cast<uint32_t>(best_slot) * 4)] > 0)
                        best_val = 0;
                    const int score = (wait / 20 + (prio + 2) * 10) * best_val;
                    if (score > ab_score[owner]) {
                        ab_score[owner] = score;
                        ab_planet[owner] = p;
                        ab_type[owner] = m.at<int32_t>(0x808ef4 + static_cast<uint32_t>(best_slot) * 4);
                    }
                }
            }

            // Planetary defences (types 0x1c..0x1f) shoot down other empires'
            // satellites (+0xc4 + empire: 1 satellite, 2 spy satellite).
            int defence = working[0x1c] > 0 ? 1 : 0;
            if (working[0x1d] > 0)
                defence = 2;
            if (working[0x1e] > 0)
                defence = 3;
            if (working[0x1f] > 0)
                defence = 4;
            static constexpr int32_t kOdds[15] = {0, 0, 0, 0, 0, -1, 120, 90, 60, 30, -1, 1440, 720, 540, 360};
            if (defence != 0)
                for (int e = 1; e <= m.at<int32_t>(0x6d2cfc); e++) { // g_EmpireCount
                    uint8_t& sat = m.at<uint8_t>(R + 0xc4 + static_cast<uint32_t>(e));
                    if (sat == 0)
                        continue;
                    if (sat > 2)
                        throw std::logic_error("RecalculateEmpireEconomy: satellite level past the odds table");
                    if (game.rng.draw(3, 1, kOdds[defence + sat * 5] / 6) == 1) {
                        sat = 0;
                        if (e == player)
                            add_game_message(game, 0xd, planet_name(game, p), false, false);
                    }
                }
        }

        // Production capacities.
        const int pct = planet_get_production_percent(game, p);
        m.at<int32_t>(R + 0x70) = pct * (out[0x13] + out[0x14]) / 100; // g_Planet_ShipProductionCapacity
        const int pct2 = planet_get_production_percent(game, p);
        m.at<int32_t>(R + 0x74) = pct2 * (out[0x15] + out[0x16]) / 100; // g_Planet_TankProductionCapacity
        if (out[0x19] > 0) {
            m.at<int32_t>(R + 0x70) = ftol(static_cast<double>(m.at<int32_t>(R + 0x70)) * 1.5);
            m.at<int32_t>(R + 0x74) = ftol(static_cast<double>(m.at<int32_t>(R + 0x74)) * 1.5);
        }
        if (only == 0) {
            for (int i = 0; i < 3; i++) { // labs 0xe..0x10
                const uint32_t o = static_cast<uint32_t>(owner) * 16 + static_cast<uint32_t>(i) * 4;
                if (m.at<int32_t>(0xba13bc) == owner && !network) // g_Story_LabShareEmpire: the player gets its lab output
                    m.at<int32_t>(0x6da9a0 + static_cast<uint32_t>(player) * 16 + static_cast<uint32_t>(i) * 4) += out[0xe + i];
                m.at<int32_t>(0x6da9a0 + o) += out[0xe + i];
                m.at<int32_t>(0x990200 + o) += idle[0xe + i] + working[0xe + i];
            }
            const uint32_t P4 = static_cast<uint32_t>(p) * 4;
            const auto kind = [&](int t) { return static_cast<uint32_t>(m.at<uint8_t>(type_rec(t))); };
            for (int t = 0x1c; t <= 0x2b; t++)
                m.at<int32_t>(0x96e468 + P4) += (idle[t] + working[t]) * m.at<int32_t>(0x6a18b4 + kind(t) * 4); // g_Item_Firepower
            for (int t = 0x20; t <= 0x23; t++)
                m.at<int32_t>(0x99c10c + P4) += m.at<int32_t>(0x993670 + kind(t) * 4) * working[t];
            for (int t = 0x1c; t <= 0x1f; t++)
                m.at<int32_t>(0x996968 + P4) += m.at<int32_t>(0x993670 + kind(t) * 4) * working[t];
            m.at<int32_t>(0x992d48 + P4) = working[8] * 8 + 1;
            if (owner <= 8) {
                const uint32_t O4 = static_cast<uint32_t>(owner) * 4;
                int32_t& limit = m.at<int32_t>(0x9965e4 + O4);
                limit += out[0x1a];
                if (limit > 12)
                    limit = 12;
                const int centres = idle[0x1a] + working[0x1a];
                m.at<int32_t>(0x96e410 + O4) += centres;
                m.at<int32_t>(0x990cfc + (static_cast<uint32_t>(p) + static_cast<uint32_t>(owner) * 201) * 4) += centres; // g_Empire_PlanetSpyCentres
                m.at<int32_t>(0x98ffcc + O4) += working[0x32] + idle[0x32];
            }
        }
        // A colony without a single building is lost.
        if (full && buildings == 0 && m.at<uint8_t>(R + 0x64) == 0) {
            if (ab_planet[owner] == p) {
                ab_type[owner] = 0;
                ab_score[owner] = 0;
                ab_planet[owner] = 0;
            }
            if (owner == player)
                add_game_message(game, 5, planet_name(game, p), true, false);
            throw std::logic_error("Planet_ChangeOwner is not ported yet");
        }
    }

    if (full && only == 0)
        for (int e = 1; e <= 18; e++) {
            double& limit = m.at<double>(0x993320 + static_cast<uint32_t>(e - 1) * 0x30); // pool 2's limit
            if (ab_score[e] < 1) {
                limit = 0.0;
                continue;
            }
            const int t = ab_type[e], pl = ab_planet[e];
            const int item = m.at<uint8_t>(type_rec(t));
            const double money = get_empire_money(game, e, 2);
            const int price = item_get_price(game, e, item);
            if (money < static_cast<double>(price)) {
                limit = static_cast<double>(item_get_price(game, e, item) + 100);
                continue;
            }
            if (place_building_on_planet(game, pl, t, false, 0) == 0) {
                m.at<int32_t>(rec(pl) + 0x68) = -1000;
            } else {
                add_empire_money(game, e, 2, static_cast<double>(-item_get_price(game, e, item))); // AddEmpireMoney_Logged
                // (cheat mode: a notice for the player's builds)
                m.at<int32_t>(rec(pl) + 0x68) = 0;
                if (t == 0x32)
                    m.at<int32_t>(0x98ffcc + static_cast<uint32_t>(m.at<uint8_t>(rec(pl) + 0x20)) * 4)++;
            }
            limit = 0.0;
        }

    if (first_day)
        for (uint32_t i = 0; i < 18; i++) {
            int32_t& year_tax = m.at<int32_t>(0x99c0c4 + i * 4);
            year_tax += m.at<int32_t>(0x999b7c + i * 4);
            if (month == 1) {
                m.at<int32_t>(0x99bef4 + i * 4) = year_tax;
                m.at<int32_t>(0x99000c + i * 4) = m.at<int32_t>(0x992cec + i * 4);
                year_tax = 0;
                m.at<int32_t>(0x992cec + i * 4) = 0;
                if (static_cast<int>(i) + 1 == player) {
                    if (m.at<int32_t>(0x99bef4 + i * 4) > 0)
                        add_game_message(game, 0x14, std::to_string(m.at<int32_t>(0x99bef4 + i * 4)), false, false);
                    if (m.at<int32_t>(0x99000c + i * 4) > 0)
                        add_game_message(game, 0x15, std::to_string(m.at<int32_t>(0x99000c + i * 4)), false, false);
                }
            }
        }

    // Empires with a satellite over a planet (and empire 7 always) learn its buildings.
    if (full && only == 0)
        for (int p = 1; p <= max_planets; p++) {
            const uint32_t R = rec(p);
            const uint8_t owner = m.at<uint8_t>(R + 0x20);
            if (owner == 0)
                continue;
            for (int e = 1; e < 19; e++) {
                const uint32_t E = static_cast<uint32_t>(e);
                if (!((e == 7 && m.at<uint8_t>(R + 0xcb) == 0) || m.at<uint8_t>(R + 0xc4 + E) != 0))
                    continue;
                const int used = m.at<int32_t>(0x99e2d0 + static_cast<uint32_t>(p) * 4);
                for (int s = 1; s <= used; s++) {
                    const int t = game.buildings.at(static_cast<std::size_t>(p)).at(static_cast<std::size_t>(s)).type();
                    if (t != 0)
                        m.at<uint8_t>(0x982df8 + static_cast<uint32_t>(m.at<uint8_t>(type_rec(t))) * 0x114 + E * 9 + owner) = 1;
                }
            }
        }
}

void autobuild_load_lists(Game& game)
{
    auto& m = game.mem;
    std::vector<std::string> names;
    for (uint32_t a = 0x6aec54; a < 0x6aec91; a += 4) // g_AutoBuild_KeywordNames
        names.emplace_back(reinterpret_cast<const char*>(m.ptr(m.at<uint32_t>(a), 1)));
    for (uint32_t mode = 1; mode <= 10; mode++) {
        std::memset(m.ptr(0x776184 + mode * 0xcc, 50 * 4), 0, 50 * 4);
        const auto lines = read_text_lines(game, "autobld" + std::to_string(mode) + ".txt");
        std::size_t at = 0;
        // the next line starting with ':', without the ':' (the original reads on
        // past the end for ever; a shipped file always has its lines)
        const auto next = [&]() -> std::string {
            while (at < lines.size())
                if (const auto& l = lines[at++]; !l.empty() && l[0] == ':')
                    return l.substr(1);
            throw std::runtime_error("autobld" + std::to_string(mode) + ".txt: a ':' line is missing");
        };
        next(); // the first ':' line is not read
        m.at<int32_t>(0x7fa9fc + mode * 4) = crt_atoi(next().c_str()); // g_AutoBuild_ProblemThreshold
        m.at<int32_t>(0x824c54 + mode * 4) = crt_atoi(next().c_str()); // g_AutoBuild_PriorityPercent
        uint32_t count = 0;
        std::string word;
        do {
            word = next();
            for (std::size_t k = 0; k < names.size(); k++)
                if (word == names[k])
                    m.at<int32_t>(0x776184 + mode * 0xcc + count++ * 4) = static_cast<int32_t>(k + 1);
        } while (word != "END" && count < 50);
    }
}

} // namespace ig2
