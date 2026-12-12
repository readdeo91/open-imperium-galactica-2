#include "core/colonies.h"

#include "core/buildings.h"
#include "core/game.h"
#include "core/planets.h"
#include "core/story.h"

#include <stdexcept>

namespace ig2 {

namespace {
uint8_t status(Memory& m, int item, int empire) { return m.at<uint8_t>(0x982d7d + static_cast<uint32_t>(item) * 0x114 + static_cast<uint32_t>(empire)); }
int building_item(Memory& m, int type) { return m.at<uint8_t>(0x6a2288 + static_cast<uint32_t>(type) * 0x24); }
bool player_knows(Memory& m, int planet) { return g::Planet_Knowledge(m, planet, g::Player_EmpireID(m)) >= 0; }
} // namespace

int story_resolve_planet(Game& game, int id, int mode)
{
    auto& m = game.mem;
    if (id >= 1) {
        const int p = story_planet_of(m, id);
        return p; // (0 when unknown; the original logs it unless mode 1)
    }
    const int maxp = g::MaxPlanets_Global(m);
    int count = 0;
    for (int p = 1; p <= maxp; p++)
        if (g::Planet_Owner(m, p) == -id && player_knows(m, p))
            count++;
    if (count == 0 && id == 0 && mode != 1)
        throw std::runtime_error("Story_ResolvePlanet: no planet of the player (the original throws)");
    const int pick = game.rng.draw(mode == 2 ? 2 : 5, 1, count);
    int found = maxp + 1;
    count = 0;
    for (int p = 1; p <= maxp; p++)
        if (g::Planet_Owner(m, p) == -id && player_knows(m, p) && ++count == pick)
            found = p;
    return found > maxp ? 0 : found;
}

int get_nearest_object(Game& game, int x, int y, int owner)
{
    auto& m = game.mem;
    int best = 0, best_d = 0;
    for (int p = 1; p <= g::MaxPlanets_Global(m); p++) {
        if (!player_knows(m, p))
            continue;
        const int o = g::Planet_Owner(m, p);
        if (!(owner == o || (owner == -1 && o != 0xff)))
            continue;
        const int dx = static_cast<int>(static_cast<float>(x) - g::Planet_X(m, p));
        const int dy = static_cast<int>(static_cast<float>(y) - g::Planet_Y(m, p));
        const int d = dx * dx + dy * dy;
        if (best != 0 && best_d <= d)
            continue;
        best = p;
        best_d = d;
    }
    return best;
}

void colony_add_civilian_buildings(Game& game, int planet)
{
    auto& m = game.mem;
    auto& rng = game.rng;
    const int pop = g::Planet_Population(m, planet);
    const int owner = g::Planet_Owner(m, planet);
    int n[15] = {};
    for (int i = 1; i <= g::Planet_BuildingSlotsUsed(m, planet); i++) {
        const int t = game.buildings[static_cast<std::size_t>(planet)][static_cast<std::size_t>(i)].type();
        if (t != 0 && t < 15)
            n[t]++;
    }
    auto place = [&](int type) { place_building_on_planet(game, planet, type, true, 0); };
    while (n[2] * 7000 + 5000 + n[3] * 12000 < pop) {
        const int t = status(m, 83, owner) == 5 ? rng.draw(5, 2, 3) : 2; // story.cpp line 0x1068
        n[t]++;
        place(t);
    }
    while (n[4] * 9000 + 5000 + n[5] * 18000 < pop) {
        const int t = status(m, 85, owner) == 5 ? rng.draw(5, 4, 5) : 4; // line 0x106f
        n[t]++;
        place(t);
    }
    for (; n[6] * 7500 + 7500 < pop; n[6]++)
        place(6);
    for (; n[7] * 10000 + 10000 < pop; n[7]++)
        place(7);
    if (pop > 20000 && n[8] == 0)
        place(8);
    if (status(m, building_item(m, 13), owner) == 5)
        for (; n[13] * 30000 + 25000 < pop; n[13]++)
            place(13);
    while (n[10] * 4000 + 3000 + n[11] * 8000 + n[12] * 14000 + n[13] * 30000 < pop) {
        int t = 10, total = 0;
        for (int k = 10; k < 14; k++)
            if (status(m, building_item(m, k), owner) == 5) {
                total += k - 9;
                if (rng.draw(5, 1, total) <= k - 9) // Random_Range
                    t = k;
            }
        place(t);
        n[t]++;
    }
}

void colony_add_power_plants(Game& game, int planet)
{
    auto& m = game.mem;
    const int owner = g::Planet_Owner(m, planet);
    int energy = 0;
    for (int i = 1; i <= g::Planet_BuildingSlotsUsed(m, planet); i++) {
        const int t = game.buildings[static_cast<std::size_t>(planet)][static_cast<std::size_t>(i)].type();
        const uint32_t rec = 0x6a2288 + static_cast<uint32_t>(t) * 0x24;
        if ((t >= 0x34 && t <= 0x37) || t == 1)
            energy += m.at<int32_t>(rec + 0x14) * 100;
        else
            energy -= m.at<int32_t>(rec + 0xc);
    }
    while (energy < 0) {
        int t = 0x34, total = 0;
        for (int k = 0x34; k < 0x38; k++)
            if (status(m, building_item(m, k), owner) == 5) {
                total += k - 0x33;
                if (game.rng.draw(5, 1, total) <= k - 0x33)
                    t = k;
            }
        place_building_on_planet(game, planet, t, true, 0);
        energy += m.at<int32_t>(0x6a229c + static_cast<uint32_t>(t) * 0x24) * 100;
    }
}

void initialize_empires(Game& game)
{
    auto& m = game.mem;
    auto& rng = game.rng;
    int base[6] = {12000, 3500, 8500, 15000, 23000, 18000};
    int colonies = 1;
    const int level = m.at<int32_t>(0x993a34); // g_StartingPopulationLevel
    const int maxp = g::MaxPlanets_Global(m);
    if (level == 1) {
        colonies = 1;
        if (maxp > 30)
            colonies = 2;
        if (maxp > 60)
            colonies++;
    } else if (level == 2) {
        base[0] = 24000;
        colonies = maxp / 15;
        base[1] = 14000;
        base[2] = 21000;
    } else if (level == 3) {
        base[0] = 51000;
        base[1] = 14000;
        base[2] = 21000;
        colonies = maxp / (g::NumAIPlayers(m) + 3);
    }
    for (int e = 1; e <= 8; e++) {
        if (!g::EmpireActiveFlags(m, e))
            continue;
        const int home = story_resolve_planet(game, -e, 2);
        if (home == 0)
            throw std::runtime_error("InitializeEmpires: an empire without a planet (main.cpp line 0x9ee)");
        // without item 93 a planet holds at most about 32000
        auto set_population = [&](int planet, int pop, int line) {
            g::Planet_Population(m, planet) = pop;
            if (status(m, 93, e) != 5 && pop > 32000)
                g::Planet_Population(m, planet) = rng.draw(1, 0, 600) + 31700; // line
            (void)line;
        };
        set_population(home, rng.draw(1, 0, 600) - 300 + base[0], 0x9f2); // line 0x9f0
        colony_add_civilian_buildings(game, home);
        colony_add_power_plants(game, home);
        for (int i = 1; i < colonies; i++) {
            const int planet = get_nearest_object(game, static_cast<int>(g::Planet_X(m, home)),
                                                  static_cast<int>(g::Planet_Y(m, home)), 0);
            planet_colonize(game, planet, e, e, 1, false, 0, 0);
            int pop;
            if (colonies < 3)
                pop = rng.draw(1, 0, 600) - 300 + base[colonies]; // line 0x9fa
            else
                pop = rng.draw(1, 0x50, 0x78) * base[i % 3 + 3] / 100;
            set_population(planet, pop, 0x9fc);
            colony_add_civilian_buildings(game, planet);
            colony_add_power_plants(game, planet);
        }
    }
}

int find_empire_home_planet(Game& game, int empire)
{
    auto& m = game.mem;
    auto unowned = [&](int p) { return p != 0 && g::Planet_Owner(m, p) == 0; };
    int planet = 0;
    if (empire == g::Player_EmpireID(m)) {
        planet = story_resolve_planet(game, 0x2711, 0);
        if (!unowned(planet))
            planet = story_resolve_planet(game, 0x2712, 0);
        if (!unowned(planet))
            planet = story_resolve_planet(game, 0x2713, 0);
    }
    if (empire != g::Player_EmpireID(m) || !unowned(planet)) {
        const int base = story_resolve_planet(game, -empire, 0);
        const int x = static_cast<int>(g::Planet_X(m, base)), y = static_cast<int>(g::Planet_Y(m, base));
        planet = get_nearest_object(game, x, y, 0);
    }
    planet_colonize(game, planet, empire, g::Empire_Race(m, empire), 1, false, 0, 0);
    return planet;
}

} // namespace ig2
