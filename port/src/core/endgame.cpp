#include "core/endgame.h"

#include "core/game.h"
#include "core/memory.h"
#include "core/text.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>

namespace ig2 {

namespace {

// Registry_ReadNumber (0x4e9600): atoi of the string value
bool read_number(Game& game, const std::string& name, int& out)
{
    std::string v;
    if (!game.registry.read(name, v))
        return false;
    out = std::atoi(v.c_str());
    return true;
}

// Checksum_XorBytesIntoRing (0x52a767)(3, &at, ring, bytes, n): each byte XORed into the
// ring's next int
void xor_into_ring(int ring[3], int& at, const uint8_t* bytes, std::size_t n)
{
    for (std::size_t i = 0; i < n; i++) {
        ring[at] ^= bytes[i];
        at = (at + 1) % 3;
    }
}

// the crc of ten scores and names: each score's four bytes, then the name's
// characters (the CString's length), into one ring; ring[0] + ring[1] * 0x100 +
// ring[2] * 0x10000
int high_score_crc(const HighScores& h)
{
    int ring[3] = {0, 0, 0};
    int at = 0;
    for (int i = 0; i < 10; i++) {
        uint8_t b[4];
        std::memcpy(b, &h.scores[i], 4);
        xor_into_ring(ring, at, b, 4);
        xor_into_ring(ring, at, reinterpret_cast<const uint8_t*>(h.names[i].data()), h.names[i].size());
    }
    return ring[0] + ring[1] * 0x100 + ring[2] * 0x10000;
}

std::string key(const std::string& scenario, const char* what, int i)
{
    char n[16];
    std::snprintf(n, sizeof n, "%02d", i);
    return scenario + what + n;
}

} // namespace

void net_exit_to_main_screen(Game& game)
{
    Memory& m = game.mem;
    // (the log lines "ExitToMainScreen"; the info socket is never opened here)
    if (m.at<uint8_t>(0x99c582)) // g_IsNetworkGame
        game.not_ported("Net_ExitToMainScreen: the network game's sockets");
    m.at<uint8_t>(0x99c582) = 0;
    m.at<uint8_t>(0x99c583) = 0;  // g_Net_SessionOpen
    m.at<uint8_t>(0x99c581) = 0;  // g_Multiplayer_GameActiveFlag
    m.at<int32_t>(0x9a2f04) = 0;  // g_Desync_FailedEmpire
    m.at<uint8_t>(0xbc8198) = 0;  // g_TutorialWaitClickFlag
    m.at<uint8_t>(0xbc806c) = 0;  // g_TutorialEventActive
    m.at<uint8_t>(0xa08978) = 0;  // g_Net_WaitTimedOut
}

void game_win(Game& game, bool videos)
{
    Memory& m = game.mem;
    if (!m.at<uint8_t>(0x99c581)) // g_Multiplayer_GameActiveFlag
        return;
    net_exit_to_main_screen(game);
    const int player = m.at<int32_t>(0x6d2c68);
    if (videos && m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(player)) < 9) // g_Empire_Race
        game.not_ported("Game_Win: PlayVideo (the race's win video, then end_campaign_win.bik or end_victory.bik)");
    m.at<int32_t>(0x98fd50) = 0xf; // g_RequestedViewMode: the main menu
    const int start = m.at<int32_t>(0x996608); // g_Scenario_StartTicks
    const char* file = reinterpret_cast<const char*>(m.ptr(0x996594, 0x1e)); // g_Scenario_FileName
    const int clock = m.at<int32_t>(0x993a14);                                // g_Game_Clock
    if (start != 0 && file[0] != 0 && start < clock) {
        const std::string name(file, strnlen(file, 0x1e));
        if (high_score_qualifies(game, name, clock - start)) {
            m.at<int32_t>(0x99ec44) = clock - start; // g_HighScore_Time
            m.at<int32_t>(0x99ec40) = 1;             // g_HighScore_Pending
        }
    }
}

void game_lose(Game& game)
{
    Memory& m = game.mem;
    net_exit_to_main_screen(game);
    const int player = m.at<int32_t>(0x6d2c68);
    if (m.at<uint8_t>(0x96e438 + static_cast<uint32_t>(player)) < 9) // g_Empire_Race
        game.not_ported("HandleEmpireDefeat: PlayVideo (the race's lose video, then end_gameover.bik)");
    m.at<int32_t>(0x98fd50) = 0xf; // g_RequestedViewMode: the main menu
}

void load_high_scores(Game& game, const std::string& scenario, HighScores& out)
{
    bool reset = true;
    int crc = 0;
    if (read_number(game, scenario + "crc", crc)) {
        int i = 0;
        for (; i < 10; i++) {
            if (!read_number(game, key(scenario, "point", i), out.scores[i]))
                break;
            std::string v;
            if (!game.registry.read(key(scenario, "name", i), v))
                break;
            out.names[i] = v;
        }
        if (i > 9) {
            const int c = high_score_crc(out);
            if (c == crc)
                reset = false;
            else
                std::fprintf(stderr, "CRC failed - scenario name: %s, read: %d, calculated: %d\n", scenario.c_str(), crc,
                             c); // LogError(5, ...)
        }
    }
    if (!reset)
        return;
    for (int i = 0; i < 10; i++) {
        out.scores[i] = 0;
        out.names[i].clear();
    }
    // text\fabscr.txt: "scenario/name:score" (more than ten matching lines would run
    // past the ten places in the original; the port stops at ten)
    auto bytes = game.data.read("text\\fabscr.txt");
    if (!bytes)
        return;
    int k = 0;
    for (const std::string& line : split_text_lines(*bytes)) {
        const auto p1 = line.find('/'), p2 = line.find(':');
        if (p1 == std::string::npos || p2 == std::string::npos || p1 == 0 || p2 == 0 || p2 < p1)
            continue;
        const int score = std::atoi(line.c_str() + p2 + 1);
        if (0 < score && strcasecmp(line.substr(0, p1).c_str(), scenario.c_str()) == 0 && k < 10) {
            out.scores[k] = score * 0x32;
            out.names[k] = line.substr(p1 + 1, p2 - p1 - 1);
            k++;
        }
    }
}

void save_high_scores(Game& game, const std::string& scenario, const HighScores& in)
{
    for (int i = 0; i < 10; i++) {
        game.registry.write(key(scenario, "point", i), std::to_string(in.scores[i])); // WriteConfigInt
        game.registry.write(key(scenario, "name", i), in.names[i]);                   // Registry_WriteString
    }
    game.registry.write(scenario + "crc", std::to_string(high_score_crc(in)));
}

bool high_score_qualifies(Game& game, const std::string& scenario, int ticks)
{
    HighScores h;
    load_high_scores(game, scenario, h);
    int i = 0;
    while (i < 10 && h.scores[i] != 0 && h.scores[i] <= ticks)
        i++;
    return i < 10;
}

void high_score_add(Game& game, const std::string& scenario, const std::string& player, int ticks)
{
    HighScores h;
    load_high_scores(game, scenario, h);
    int i = 0;
    while (i < 10 && h.scores[i] != 0 && h.scores[i] <= ticks)
        i++;
    if (i < 10) {
        for (int j = 9; i < j; j--) {
            h.scores[j] = h.scores[j - 1];
            h.names[j] = h.names[j - 1];
        }
        h.names[i] = player;
        h.scores[i] = ticks;
    }
    save_high_scores(game, scenario, h);
}

} // namespace ig2
