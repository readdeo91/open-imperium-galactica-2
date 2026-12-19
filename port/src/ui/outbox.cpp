#include "ui/outbox.h"

#include "core/commands.h"
#include "core/game.h"
#include "core/memory.h"

#include <cstdio>

namespace ig2::ui {

namespace {

std::vector<uint8_t> g_buffer; // the outgoing buffer (Multiplayer_AddDataToBuffer)

void put16(int v)
{
    g_buffer.push_back(static_cast<uint8_t>(v & 0xff));
    g_buffer.push_back(static_cast<uint8_t>((v >> 8) & 0xff));
}

} // namespace

void sync_multiplayer_state(Game& game, int type, int empire, std::initializer_list<CommandArg> args)
{
    if (!game.mem.at<uint8_t>(0x99c581)) { // g_Multiplayer_GameActiveFlag
        // "MS: call before GameStart" (LogError 3)
        std::fprintf(stderr, "MS: call before GameStart, type %d empire %d\n", type, empire);
        return;
    }
    put16(type);
    put16(empire);
    for (const CommandArg& a : args) {
        put16(static_cast<int>(a.bytes.size()));
        g_buffer.insert(g_buffer.end(), a.bytes.begin(), a.bytes.end());
    }
    put16(0);
}

void sync_multiplayer_command(Game& game, int type, int empire, const std::vector<std::vector<uint8_t>>& args)
{
    if (!game.mem.at<uint8_t>(0x99c581)) {
        std::fprintf(stderr, "MS: call before GameStart, type %d empire %d\n", type, empire);
        return;
    }
    put16(type);
    put16(empire);
    for (const auto& a : args) {
        put16(static_cast<int>(a.size()));
        g_buffer.insert(g_buffer.end(), a.begin(), a.end());
    }
    put16(0);
}

void take_outbox(StepCommands& commands)
{
    commands.add(g_buffer.data(), g_buffer.size());
    g_buffer.clear();
}

} // namespace ig2::ui
