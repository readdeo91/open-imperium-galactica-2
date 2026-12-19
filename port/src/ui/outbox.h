// The player's commands on their way to the simulation.
//
// SyncMultiplayerState (0x4e5fd0)(type, empire, (size, pointer)..., 0) appends a
// command to the outgoing buffer: type:2 empire:2 (size:2 data:size)* 0:2. In a
// single-player game too, a command is not acted on where it is given: it runs in
// Net_AdvanceStep's command processors (the core's net_step_commands) at the next
// step. The main loop takes the buffer at each game tick.
#pragma once

#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <utility>
#include <vector>

namespace ig2 {
struct Game;
struct StepCommands;
} // namespace ig2

namespace ig2::ui {

// An argument: its size and its bytes (an int32 is the usual one).
struct CommandArg {
    std::vector<uint8_t> bytes;
    CommandArg(int32_t v) : bytes(4) { std::memcpy(bytes.data(), &v, 4); }
    CommandArg(float v) : bytes(4) { std::memcpy(bytes.data(), &v, 4); }
    CommandArg(double v) : bytes(8) { std::memcpy(bytes.data(), &v, 8); } // size 8 (the budget's 0x5b, 0x5c)
    CommandArg(std::vector<uint8_t> b) : bytes(std::move(b)) {} // a record (the design's 0x84 bytes)
    // a one-byte argument (size 1)
    struct Byte {
        uint8_t v;
    };
    CommandArg(Byte b) : bytes(1, b.v) {}
};

void sync_multiplayer_state(Game& game, int type, int empire, std::initializer_list<CommandArg> args);
// the same with the arguments as byte strings (Game::send_command)
void sync_multiplayer_command(Game& game, int type, int empire, const std::vector<std::vector<uint8_t>>& args);

// The buffer so far, as one step's commands; the buffer is emptied.
void take_outbox(StepCommands& commands);

} // namespace ig2::ui
