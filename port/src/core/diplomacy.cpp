#include "core/diplomacy.h"

#include "core/campaign.h"
#include "core/game.h"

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

} // namespace ig2
