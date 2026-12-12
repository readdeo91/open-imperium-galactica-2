#include "core/infotext.h"

#include "core/campaign.h"
#include "core/game.h"

#include <cstring>

namespace ig2 {

void load_info_strings(Game& game)
{
    auto& m = game.mem;
    int32_t& count = m.at<int32_t>(0x99ec3c); // g_InfoStr_Count
    if (count != 0)
        return;
    for (std::string line : read_text_lines(game, "infostr.txt")) {
        if (line.size() > 255)
            line.resize(255);
        line = line.substr(0, std::strlen(line.c_str()));
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
            line.pop_back();
        if (line.empty() || line[0] == ';')
            continue;
        std::size_t i = 0;
        while (i < line.size() && (line[i] == '-' || line[i] == ' ' || line[i] == '\t' || (line[i] > '/' && line[i] < ':')))
            i++;
        if (i == 0 || (line[i - 1] != ' ' && line[i - 1] != '\t') || line.size() - i <= 3)
            return; // LogError "InfoStr error in file"
        bool blinks;
        if (line[i] == 'I' && line[i + 1] == 'I')
            blinks = true;
        else if (line[i] == 'N' && line[i + 1] == 'N')
            blinks = false;
        else
            return; // LogError "II or NN expected"
        if (count > 999)
            return;
        const uint32_t rec = 0x996c90 + static_cast<uint32_t>(count) * 0xc;
        m.at<int16_t>(rec) = static_cast<int16_t>(crt_atoi(line.substr(0, i - 1).c_str()));
        if (static_cast<int>(game.info_strings.size()) <= count)
            game.info_strings.resize(static_cast<std::size_t>(count + 1));
        game.info_strings[static_cast<std::size_t>(count)] = line.substr(i + 3);
        game.heap_pointer(rec + 4, true);
        m.at<uint8_t>(rec + 8) = blinks;
        count++;
    }
}

void load_game_info_strings(Game& game)
{
    auto& m = game.mem;
    game.game_info_texts.assign(100, {0, std::string()});
    game.heap_pointer(0xa9d460, true); // g_GameInfo_Texts
    int32_t& n = m.at<int32_t>(0xa9d464); // g_NumGameInfoEntries
    n = 0;
    for (std::string line : read_text_lines(game, "gameinfo.txt")) {
        line = line.substr(0, std::strlen(line.c_str()));
        const auto sp = line.find(' ');
        if (sp == std::string::npos)
            continue;
        // (more than 100 lines would write past the array)
        auto& e = game.game_info_texts.at(static_cast<std::size_t>(n));
        e.first = crt_atoi(line.substr(0, sp).c_str());
        e.second = line.substr(sp + 1);
        n++;
    }
}

} // namespace ig2
