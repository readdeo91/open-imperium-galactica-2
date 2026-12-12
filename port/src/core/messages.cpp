#include "core/messages.h"

#include "core/campaign.h"
#include "core/game.h"

#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace ig2 {

void reset_message_system(Game& game)
{
    auto& m = game.mem;
    m.at<int32_t>(0x9f3abc) = 0; // g_MsgIndex_Count
    for (uint32_t p = 0x9e311b; p < 0x9f3abb; p += 0x44) {
        m.at<uint8_t>(p - 0x14) = 0;
        m.at<uint8_t>(p) = 0;
    }
    const auto bytes = game.data.read("uzenetek\\uzenetek.txt");
    if (!bytes)
        throw std::runtime_error("data file not found: uzenetek\\uzenetek.txt");
    const auto& b = *bytes;
    const int size = static_cast<int>(b.size());
    auto at = [&](int i) -> uint8_t { return i >= 0 && i < size ? b[static_cast<std::size_t>(i)] : 0; };
    const std::string yes = mem_cstr(m, 0x6e111c, 4); // "II"
    int count = 0;
    uint32_t rec = 0x9e3107; // g_MsgIndex_Sender
    for (int i = 0; i < size; i += 2) {
        if (at(i) < '0' || at(i) > '9') {
            for (uint8_t c = at(i); c != '\r' && i < size; i++)
                c = at(i + 1);
            continue;
        }
        char id[6] = {static_cast<char>(at(i)), static_cast<char>(at(i + 1)), static_cast<char>(at(i + 2)),
                      static_cast<char>(at(i + 3)), static_cast<char>(at(i + 4)), 0};
        // (a line shorter than 0x39 or longer than 0x4d chars is logged)
        m.at<int32_t>(rec - 7) = crt_atoi(id);
        int sp = 0;
        while (sp < 6 && at(i + sp) != ' ')
            sp++;
        const int pos = i + sp + 1;
        const char f1[3] = {static_cast<char>(at(pos)), static_cast<char>(at(pos + 1)), 0};
        const char f2[3] = {static_cast<char>(at(pos + 3)), static_cast<char>(at(pos + 4)), 0};
        const char f3[3] = {static_cast<char>(at(pos + 6)), static_cast<char>(at(pos + 7)), 0};
        for (uint32_t k = 0; k < 20; k++) {
            m.at<uint8_t>(rec + k) = at(pos + 9 + static_cast<int>(k));
            m.at<uint8_t>(rec + 0x14 + k) = at(pos + 0x1e + static_cast<int>(k));
            m.at<uint8_t>(rec + 0x28 + k) = 0;
        }
        i = pos + 0x33;
        int n = 0;
        for (uint8_t c = at(i); c != '\r' && i < size; i++, n++) {
            if (n < 20)
                m.at<uint8_t>(rec + 0x28 + static_cast<uint32_t>(n)) = c;
            c = at(i + 1);
        }
        m.at<uint8_t>(rec - 3) = std::strncmp(f1, yes.c_str(), 2) == 0;
        m.at<uint8_t>(rec - 2) = std::strncmp(f2, yes.c_str(), 2) == 0;
        m.at<uint8_t>(rec - 1) = std::strncmp(f3, yes.c_str(), 2) == 0;
        if (n > 0x1e)
            m.at<int32_t>(0x9fb3e8)++; // g_MsgList_LongLineCount_NeverRead
        count++;
        rec += 0x44;
    }
    m.at<int32_t>(0x9f3abc) = count;
}

void init_message_animations(Game& game)
{
    auto& m = game.mem;
    m.at<int32_t>(0x9f6018) = 0;  // g_MessageUI_ListScroll
    for (uint32_t a : {0x9f3d08u, 0x9f62c8u, 0x9f3afcu, 0x9e30d4u, 0x9f8c10u, 0x9f5e00u, 0x9f6004u, 0x9f3d20u, 0x9f3ae0u, 0x9f3af8u})
        m.at<int32_t>(a) = -1;
    m.at<uint8_t>(0x9fb3bc) = 1; // g_MessageUI_DisplayEnabled
    m.at<uint8_t>(0x9f8a1c) = 1; // g_MessageUI_IsActive
    m.at<uint8_t>(0x9fb3b0) = 0;
    m.at<uint8_t>(0x9fb3b1) = 0;
    m.at<int32_t>(0x9f8a28) = 0;
    reset_message_system(game);
    const int p = g::Player_EmpireID(m);
    char name[64];
    std::snprintf(name, sizeof name, mem_cstr(m, 0x6e0934, 40).c_str(), (p == 1 || p == 3 || p == 5) ? p : 1);
    const auto bytes = game.data.read(name);
    game.message_animations = bytes ? *bytes : std::vector<uint8_t>();
    game.heap_pointer(0x9fb3d4, true); // g_MessageAnimations_Buffer
    m.at<int32_t>(0x9fb3d8) = bytes ? static_cast<int32_t>(bytes->size()) : -1; // (-1 asserts)
    m.at<uint8_t>(0x9fb3e1) = 0; // g_MessagesUI_Opened
}

} // namespace ig2
