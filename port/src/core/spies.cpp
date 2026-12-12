#include "core/spies.h"

#include "core/game.h"

#include <cstring>

namespace ig2 {

namespace {
constexpr uint32_t kRecords = 0x993f30;   // g_Spy_Records
constexpr uint32_t kSlotCount = 0x99036c; // g_Empire_SpySlotCount[empire]
constexpr uint32_t kRaceTemplates = 0x6d34f8;
constexpr uint32_t kRankMin = 0x6d396c, kRankMax = 0x6d3970; // [rank] experience range
constexpr uint32_t kSkillPerRank = 0x6d39c0;                 // int per spy race

uint32_t record(int empire, int slot) { return kRecords + static_cast<uint32_t>(slot + empire * 13) * 0x4c; }

const char* const kNames[] = {"Drake",    "Raven",    "Ryan",    "Quinn",   "Kilroy",   "Troian",   "Dane",     "Shanarri",
                              "Zarek",    "The Boar", "Stash",   "IX-42",   "Astranat", "Zeroman",  "Phreaky",  "Meziah",
                              "Iredans",  "Preygod",  "Phoenix", "Warsiks", "Devlin",   "Ramslay",  "Aikens",   "Sneakers",
                              "Synchron", "Lynnsted", "Maiane",  "Merlian", "Blisters", "Flynnian", "Avesion",  "Waynex",
                              "Stridell", "Garnier",  "Lydoniac", "Nilaya", "Azmodan"};
} // namespace

int create_new_spy(Game& game, int empire)
{
    auto& m = game.mem;
    auto& rng = game.rng;
    int32_t& slots = m.at<int32_t>(kSlotCount + static_cast<uint32_t>(empire) * 4);
    int slot = 1;
    while (slot <= slots && m.at<int16_t>(record(empire, slot) + 0x10) > 0)
        slot++;
    if (slot > slots) {
        if (slots >= 12)
            return -1;
        slot = ++slots;
    }
    int race = rng.draw(4, 1, 14);
    while (race == 5 || race == 9 || race == 10 || race == 12 || race == 11)
        race = rng.draw(4, 1, 14);
    const uint32_t rec = record(empire, slot);
    std::memcpy(m.ptr(rec, 0x4c), m.ptr(kRaceTemplates + static_cast<uint32_t>(race) * 0x4c, 0x4c), 0x4c);

    constexpr int kLast = static_cast<int>(sizeof kNames / sizeof kNames[0]) - 1;
    int name = 0;
    for (bool free_name = false; !free_name;) {
        name = rng.draw(4, 0, kLast);
        free_name = true;
        for (int s = 1; s <= slots; s++) {
            const uint32_t other = record(empire, s);
            if (m.at<int16_t>(other + 0x10) > 0 &&
                std::strcmp(kNames[name], reinterpret_cast<const char*>(m.ptr(other, 0x10))) == 0)
                free_name = false;
        }
    }
    std::memcpy(m.ptr(rec, 0x10), kNames[name], std::strlen(kNames[name]) + 1);
    m.at<int16_t>(rec + 0x10) = 1;
    m.at<uint8_t>(rec + 0x12) = static_cast<uint8_t>(race);

    unsigned best = 0;
    for (int s = 1; s <= slots; s++) {
        const uint32_t other = record(empire, s);
        if (m.at<int16_t>(other + 0x10) > 0 && m.at<int16_t>(other + 0x16) == 0 && best <= m.at<uint8_t>(other + 0x40))
            best = m.at<uint8_t>(other + 0x40);
    }
    if (slots < 1 || best <= 1)
        best = 2;
    int rank = rng.draw(4, 1, static_cast<int>(best) + 1);
    if (rng.draw(4, 1, 20) == 1)
        rank += 2;
    if (slots < 2 && !g::IsNetworkGame(m) && g::Difficulty(m) == 1 && g::EmpireControllerType(m, empire) == 1)
        rank += 2;
    if (rank > 20)
        rank = 20;
    m.at<uint8_t>(rec + 0x40) = static_cast<uint8_t>(rank);
    m.at<int32_t>(rec + 0x3c) =
        rng.draw(4, m.at<int32_t>(kRankMin + static_cast<uint32_t>(rank) * 4), m.at<int32_t>(kRankMax + static_cast<uint32_t>(rank) * 4));
    if (g::Empire_Race(m, empire) == race)
        m.at<uint8_t>(rec + 0x34) = static_cast<uint8_t>(m.at<uint8_t>(rec + 0x34) + 2);
    const int points = (rank - 1) * m.at<int32_t>(kSkillPerRank + static_cast<uint32_t>(race) * 4);
    for (int i = 1; i <= points; i++) {
        const int k = rng.draw(4, 1, 4);
        m.at<uint8_t>(rec + 0x30 + static_cast<uint32_t>(k)) = static_cast<uint8_t>(m.at<uint8_t>(rec + 0x30 + static_cast<uint32_t>(k)) + 1);
    }
    return slot;
}

} // namespace ig2
