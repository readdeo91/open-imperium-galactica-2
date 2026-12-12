#include "core/ui_init.h"

#include "core/campaign.h"
#include "core/game.h"

#include <cstring>
#include <stdexcept>

namespace ig2 {

namespace {
void put_cstr(Memory& m, uint32_t addr, const std::string& s)
{
    std::memcpy(m.ptr(addr, static_cast<uint32_t>(s.size() + 1)), s.c_str(), s.size() + 1);
}
} // namespace

void init_trade(Game& game)
{
    auto& m = game.mem;
    m.at<int32_t>(0xba48b0) = 0; // g_TradeUI_TickerQueueCount
    m.at<int32_t>(0xba44b8) = 0;
    put_cstr(m, 0xba4468, game.text.get(8, 4, 1)); // g_TradeUI_TickerTexts
    m.at<int32_t>(0x719ccc) = -1; // g_LastTradeUpdateMonth
    m.at<int32_t>(0xba4998) = -1; // g_LastTradeUpdateDay
    std::memset(m.ptr(0xba4834, 18 * 4), 0, 18 * 4); // g_TradeRecordCounts_Array
    m.at<uint8_t>(0xbc8029) = 0; // g_TradeUI_Opened
}

void design_load_slot_type_names(Game& game)
{
    auto& m = game.mem;
    m.at<uint8_t>(0x833a69) = 0; // g_DesignUI_Opened
    for (uint32_t p = 0x6bd150; p < 0x6be3b1; p += 0x54) { // g_DesignSlotTypes
        const int type = m.at<int32_t>(p);
        if (type <= 0)
            continue;
        const std::string& name = type < 0x33 ? game.text.get(0x13, 1, type) : game.text.get(0x13, 2, type - 0x32);
        mem_strncpy(m, p + 4, name.c_str(), 0xe);
    }
}

void init_colony_view(Game& game)
{
    auto& m = game.mem;
    const auto lines = read_text_lines(game, "maffia.txt");
    game.mafia_names.clear();
    std::size_t i = 0;
    for (uint32_t p = 0x7faa28; p < 0x7fab28; p += 4, i++) { // g_MafiaBuildingNames
        std::string s = i < lines.size() ? lines[i] : std::string();
        if (s.size() > 499)
            s.resize(499);
        const auto q = s.find_first_of(std::string("\"\0", 2));
        if (q != std::string::npos)
            s.resize(q);
        game.mafia_names.push_back(s);
        game.heap_pointer(p, true);
    }
    m.at<int32_t>(0x809ac4) = 0; // g_Earthquake_StartedPlanetID
    m.at<int32_t>(0x7f9a54) = 0; // g_Earthquake_PlanetID
    m.at<int32_t>(0x826f48) = 0; // g_Earthquake_StartTick
}

static void load_research_info_text(Game& game)
{
    auto& m = game.mem;
    const auto bytes = game.data.read("text\\res_info.txt");
    if (!bytes)
        throw std::runtime_error("data file not found: text\\res_info.txt");
    const auto& b = *bytes;
    const int size = static_cast<int>(b.size());
    auto line = [&](int& pos, uint32_t dst) {
        int n = 0;
        while (pos + n < size && b[static_cast<std::size_t>(pos + n)] != '\r') {
            m.at<uint8_t>(dst + static_cast<uint32_t>(n)) = b[static_cast<std::size_t>(pos + n)];
            n++;
        }
        m.at<uint8_t>(dst + static_cast<uint32_t>(n)) = 0;
        pos += n + 2;
    };
    int pos = 0;
    for (uint32_t rec = 0xa12dac; pos < size && rec <= 0xa2bc57; rec += 0x21c) { // g_ResearchInfoText
        line(pos, rec);
        line(pos, rec);
        line(pos, rec + 0xb4);
        line(pos, rec + 0x168);
    }
}

void research_ui_init_state(Game& game)
{
    auto& m = game.mem;
    m.at<int32_t>(0x6e8a48) = -1; // g_ResearchUI_PressedButton
    m.at<int32_t>(0x6e8a4c) = -1;
    m.at<int32_t>(0x6e8a50) = -1;
    std::memcpy(m.ptr(0x6e8084, 0xd * 4), m.ptr(0x6e8050, 0xd * 4), 0xd * 4); // page last items from their defaults
    m.at<int32_t>(0x99bf3c) = 3; // g_ResearchUI_Page
    m.at<int32_t>(0x6e8044) = 3; // g_ResearchUI_WheelFrontPage
    m.at<int32_t>(0xa2d4e8) = m.at<int32_t>(0x6e80c4); // g_ResearchUI_PageState
    m.at<uint8_t>(0xa2d655) = 0;
    m.at<uint8_t>(0xa2d656) = 0;
    m.at<int32_t>(0x992c68) = 0x21; // g_Research_SelectedTechIndex
    // per item 1..192 (8 bytes from 0xa12588): the player's research status, two flags
    for (uint32_t k = 0; k < 0xc0; k++) {
        const uint32_t p = 0xa12588 + k * 8;
        m.at<int32_t>(p) = m.at<uint8_t>(0x982e91 + k * 0x114 + static_cast<uint32_t>(g::Player_EmpireID(m)));
        m.at<uint8_t>(p + 4) = 0; // g_ResearchUI_ItemJustDone
        m.at<uint8_t>(p + 5) = 0;
    }
    m.at<int32_t>(0xa2d2a0) = 0;   // g_ResearchUI_InfoLine_Start
    m.at<int32_t>(0xa2d35c) = -20; // ..1
    m.at<int32_t>(0xa2d418) = -40; // ..2
    m.at<int32_t>(0xa2d4d4) = -60; // ..3
    m.at<uint8_t>(0xa12124) = 0;   // g_ResearchUI_PlayerResearching
    m.at<uint8_t>(0xa2d5c5) = 0;   // g_ResearchUI_Opened
    load_research_info_text(game);
}

void sync_game_state(Game& game)
{
    auto& m = game.mem;
    game.heap_pointer(0xa9d468, true); // g_GameInfo_Active: 100 entries of 0xc bytes
    m.at<int32_t>(0xa9d46c) = 0;       // g_GameInfo_ActiveCount
    m.at<int32_t>(0xa9d470) = 100;     // g_GameInfo_ActiveMax
}

} // namespace ig2
