#include "core/diplomacy.h"

#include "core/campaign.h"
#include "core/game.h"
#include "core/globals.h"

#include <stdexcept>
#include <cstring>

namespace ig2 {

void diplomacy_load_specials(Game& game)
{
    auto& m = game.mem;
    m.at<int32_t>(0x8a7700) = 0; // g_DiploSpecialActive_Count
    if (m.at<int32_t>(0x8ab5b8) != 0) // g_DiploSpecial_Loaded
        return;
    int32_t& count = m.at<int32_t>(0x83451c); // g_DiploSpecial_Count
    count = 0;
    m.at<int32_t>(0x8ab5b8) = 1;
    game.diplo_specials.clear();
    int state = 0, n = 0, k = 0;
    for (std::string line : read_text_lines(game, "diplomac\\special.eng")) {
        if (line.size() > 999)
            line.resize(999);
        line = line.substr(0, std::strlen(line.c_str()));
        while (!line.empty() && static_cast<signed char>(line.back()) <= 0x1f)
            line.pop_back();
        if (line.empty() || line[0] == ';')
            continue;
        const uint32_t rec = 0x8a78c0 + static_cast<uint32_t>(count) * 0x48;
        bool ok = false;
        if (state == 0) {
            const auto slash = line.find('/');
            if (line[0] == '#' && slash != std::string::npos) {
                m.at<int32_t>(rec) = crt_atoi(line.substr(1, slash - 1).c_str());
                n = crt_atoi(line.c_str() + slash + 1);
                if (n > 0 && n < 6) {
                    if (static_cast<int>(game.diplo_specials.size()) <= count)
                        game.diplo_specials.resize(static_cast<std::size_t>(count + 1));
                    auto& sp = game.diplo_specials[static_cast<std::size_t>(count)];
                    sp.lines1.assign(static_cast<std::size_t>(n), std::string());
                    sp.lines2.assign(static_cast<std::size_t>(n), std::string());
                    game.heap_pointer(rec + 0x40, true);
                    game.heap_pointer(rec + 0x44, true);
                    k = 0;
                    ok = true;
                }
            }
        } else if (line.size() > 1 && line[0] == '-') {
            auto& sp = game.diplo_specials[static_cast<std::size_t>(count)];
            const std::string text = line.substr(2 <= line.size() ? 2 : line.size());
            if (state == 1)
                std::memcpy(m.ptr(rec + 4, static_cast<uint32_t>(text.size() + 1)), text.c_str(), text.size() + 1);
            else if (state == 2) {
                sp.text38 = text;
                game.heap_pointer(rec + 0x38, true);
            } else if (state == 3) {
                sp.text3c = text;
                game.heap_pointer(rec + 0x3c, true);
            } else if (state == 4)
                sp.lines1[static_cast<std::size_t>(k)] = text;
            else {
                sp.lines2[static_cast<std::size_t>(k)] = text;
                if (++k < n)
                    state = 3;
            }
            ok = true;
        }
        if (!ok)
            continue; // LogError "Error in special file"
        if (++state == 6) {
            count++;
            state = 0;
        }
    }
}

void init_message_system(Game& game)
{
    auto& m = game.mem;
    diplomacy_load_specials(game);
    m.at<int32_t>(0x834504) = 0; // g_NumDiplomaticEvents
    for (uint32_t a = 0x8aa640; a < 0x8ab590; a += 0xc4) {
        m.at<int32_t>(a - 8) = 0;
        m.at<int32_t>(a) = 0;
        m.at<uint8_t>(a + 4) = 0;
        m.at<int32_t>(a + 8) = 0;
        m.at<uint8_t>(a + 0xc) = 1;
        m.at<uint8_t>(a + 0xe) = 0;
        m.at<uint8_t>(a + 0xf) = 0;
        m.at<uint8_t>(a + 0x10) = 0;
        m.at<uint8_t>(a + 0xd) = 0;
        m.at<uint8_t>(a + 0x11) = 0;
        m.at<int32_t>(a + 0x14) = -1;
        m.at<int32_t>(a + 0x18) = -1;
        m.at<int32_t>(a + 0x1c) = -1;
    }
    m.at<uint8_t>(0x8ab59c) = 1; // g_Diplomacy_MessageSystemReady
    game.crt.srand(game.wall_clock());
    for (uint32_t e = 0; e < 18; e++) {
        m.at<int32_t>(0x834530 + e * 4) = game.crt.rand() % 10;     // unused
        m.at<int32_t>(0x8a7720 + e * 4) = game.crt.rand() % 10;     // unused
        m.at<int32_t>(0x8a9714 + e * 4) = game.crt.rand() % 12 + 1; // g_Diplo_BirthdayMonth
        m.at<int32_t>(0x8a779c + e * 4) = game.crt.rand() % 10;     // unused
        const int age = game.crt.rand() % 10 + 30;
        m.at<uint8_t>(0x8a9d61 + e) = 0;          // g_Diplo_BirthdaySent
        m.at<int32_t>(0x8a9d14 + e * 4) = age;    // g_Diplo_EmperorAge
    }
    m.at<int32_t>(0x8a6a90) = -1; // g_Diplomacy_LastUpdateDay
    m.at<uint8_t>(0x8ab5a0) = 0;  // g_DiplomacyUI_Opened
}

void process_diplomacy_ai(Game& game)
{
    auto& m = game.mem;
    const bool net = m.at<uint8_t>(0x99c582) != 0; // g_IsNetworkGame
    if (m.at<int32_t>(0x9a301c) != 0 || (!m.at<uint8_t>(0x9965b3) && !net)) // g_Debug_AIDisabled, g_Feature_DiplomacyEnabled
        return;
    const int n = m.at<int32_t>(0x6d2cf8); // g_MajorEmpireCount
    // g_Diplomacy_DaysSinceAIMessage: rows of 9 from empire 1, columns 1..n
    for (int a = 1; a <= n; a++)
        for (int b = 1; b <= n; b++)
            m.at<int32_t>(0x9fc00c + static_cast<uint32_t>(b + a * 9) * 4)++;
    const bool cheat = m.at<uint8_t>(0x99c68c) != 0; // g_CheatMode
    for (int a = 1; a <= m.at<int32_t>(0x6d2cf8); a++) {
        if (m.at<uint8_t>(0x992d34 + static_cast<uint32_t>(a)) == 1) // g_EmpireControllerType: human
            continue;
        for (int b = 1; b <= m.at<int32_t>(0x6d2cf8); b++) {
            if (a == b || !m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(a)) || !m.at<uint8_t>(0x99c620 + static_cast<uint32_t>(b)) ||
                a == 5 || b == 5 || !m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(b + a * 19)))
                continue;
            const int days = m.at<int32_t>(0x9fc00c + static_cast<uint32_t>(b + a * 9) * 4);
            if (days > 300 || (days > 30 && cheat && !net))
                throw std::logic_error("ProcessDiplomacyAI: an empire's diplomatic move (not ported)");
        }
    }
}

void diplomacy_daily_update(Game& game)
{
    auto& m = game.mem;
    int32_t& last = m.at<int32_t>(0x8a6a90); // g_Diplomacy_LastUpdateDay
    const int32_t day = m.at<int32_t>(0x993f08);
    if (last != day) {
        last = day;
        if (m.at<int32_t>(0x993284) == 1 && day == 1) { // a new year: the emperors' birthdays
            std::memset(&m.at<uint8_t>(0x8a9d61), 0, 18); // g_Diplo_BirthdaySent
            for (uint32_t a = 0x8a9d14; a < 0x8a9d59; a += 4)
                m.at<int32_t>(a)++; // g_Diplo_EmperorAge
        }
    }
    if (!m.at<uint8_t>(0x8ab59c)) // g_Diplomacy_MessageSystemReady
        return;
    m.at<int32_t>(0x8a9fd4) = m.at<int32_t>(0x993a14) / 100; // g_DiplomacyUI_ClockHundreds_Unused (g_Game_Clock / 100)
    const int n = m.at<int32_t>(0x834504);                    // g_NumDiplomaticEvents
    m.at<int32_t>(0x834918) = n;                              // g_DiplomacyUI_ShownEventCount
    auto rel = [&](int a, int b) { return m.at<uint8_t>(0x9fc175 + static_cast<uint32_t>(a * 19 + b) * 0x26); };
    auto hostage = [&](int e) { return m.at<int32_t>(0x9965c0 + static_cast<uint32_t>(e) * 4); }; // g_Empire_HostageKind
    auto owner = [&](int p) { return static_cast<int>(m.at<uint8_t>(g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize + 0x20)); };
    for (int k = 0; k < m.at<int32_t>(0x834918); k++) {
        // the event record (0xc4 bytes from g_DiplomaticEvents_ID_Array 0x8aa638):
        // +0x17 pending, +0x38 from, +0x3c to, +0x40 kind, +0x44 / +0x4c the two
        // offers, +0x48 / +0x50 their planets, +0x58 cancelled
        const uint32_t E = 0x8aa638 + static_cast<uint32_t>(k) * 0xc4;
        auto v = [&](uint32_t off) { return m.at<int32_t>(E + off); };
        if (m.at<uint8_t>(E + 0x58) || !m.at<uint8_t>(E + 0x17))
            continue;
        const int from = v(0x38), to = v(0x3c), kind = v(0x40), give = v(0x44), take = v(0x4c);
        bool cancel = false;
        if (kind == 0 && give == 5 && rel(from, to) == 5)
            cancel = true;
        if (kind == 1) {
            if (give == 4 && hostage(to) == 0)
                cancel = true;
            if (give == 2 && owner(v(0x48)) != from)
                cancel = true;
            if (give == 5 && rel(v(0x48), from) == 1)
                cancel = true;
            if (take == 4 && hostage(from) == 0)
                cancel = true;
            if (take == 2 && owner(v(0x50)) != to)
                cancel = true;
            if (take == 5 && rel(v(0x50), to) == 1)
                cancel = true;
        }
        if (kind == 2) {
            if (give == 4 && hostage(from) == 0)
                cancel = true;
            if (give == 2 && owner(v(0x48)) != to)
                cancel = true;
            if (give == 5 && rel(v(0x48), to) == 1)
                cancel = true;
        }
        if (kind == 3) {
            if (give == 4 && hostage(to) == 0)
                cancel = true;
            if (give == 2 && owner(v(0x48)) != from)
                cancel = true;
            if (give == 5 && rel(v(0x48), from) == 1)
                cancel = true;
        }
        if (!cancel)
            continue;
        m.at<uint8_t>(E + 0x58) = 1;
        m.at<uint8_t>(E + 0x17) = 0;
        if (m.at<uint8_t>(0x99c581)) // g_Multiplayer_GameActiveFlag
            game.not_ported("Diplomacy_DailyUpdate: SyncMultiplayerState 0x41");
    }
}

} // namespace ig2
