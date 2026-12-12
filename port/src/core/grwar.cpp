#include "core/grwar.h"

#include "core/game.h"
#include "core/globals.h"
#include "core/trade.h"

namespace ig2 {

int grwar_get_winner(Game& game, int planet)
{
    auto& m = game.mem;
    const uint32_t b = grwar_battle(planet);
    const int p = m.at<int32_t>(b + 0x18c);
    bool selected = false;
    if (m.at<int32_t>(0xba13d8) == p) // g_Temp_SelectedID_or_InvalidID
        selected = count_units_of_type_on_planet(game, p, 14, false) || count_units_of_type_on_planet(game, p, 15, false) ||
                   count_units_of_type_on_planet(game, p, 16, false);
    auto owner = [&] { return static_cast<int>(m.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize + 0x20)); };
    if (m.at<int32_t>(b + 0x148) != -1 && !m.at<uint8_t>(0x99c582))
        return -1;
    if (m.at<uint8_t>(b + 0x8cc)) {
        const int c = m.at<int32_t>(b + 0x8c8);
        if (c == owner() || !selected || c == -10)
            return c;
        return -1;
    }
    const bool player_had_units = m.at<uint8_t>(b + 0x8b1 + static_cast<uint32_t>(m.at<int32_t>(0x6d2c68))) != 0;
    for (uint32_t i = 0; i < 18; i++) {
        m.at<uint8_t>(b + 0x8b2 + i) = 0;
        m.at<uint8_t>(b + 0x8d9 + i) = 0;
    }
    int w = -10;
    if (m.at<int32_t>(b + 0x180) > 0)
        game.not_ported("GrWar_GetWinner with ground units");
    if (!m.at<uint8_t>(0x99c582) && m.at<int32_t>(b + 0x8c8) == -1 && w != -1 &&
        (owner() == m.at<int32_t>(0x6d2c68) || player_had_units) && !m.at<uint8_t>(b + 0x88c)) {
        if (selected)
            return -1;
        m.at<int32_t>(b + 0x8c8) = w;
        m.at<uint8_t>(b + 0x8cc) = 1;
        m.at<int32_t>(b + 0x148) = 0x50;
        return w;
    }
    m.at<int32_t>(b + 0x8c8) = w;
    m.at<uint8_t>(b + 0x8cc) = 1;
    if (w != owner() && selected && w != -10)
        return -1;
    return w;
}

void update_global_combat_status(Game& game)
{
    auto& m = game.mem;
    for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++) {
        const uint32_t rec = g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize;
        if (m.at<uint8_t>(rec + 0x20) == 0) {
            m.at<uint8_t>(rec + 0x64) = 0;
            continue;
        }
        const int w = grwar_get_winner(game, p);
        const bool on = w != -10 && w == -1;
        m.at<uint8_t>(rec + 0x64) = on;
        if (on && m.at<int32_t>(grwar_battle(p) + 0x180) > 0)
            game.not_ported("UpdateGlobalCombatStatus: fleets of ground war units");
    }
}

} // namespace ig2
