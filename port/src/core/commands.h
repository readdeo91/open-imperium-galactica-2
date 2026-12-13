// The commands of one step (player actions; see docs/network-and-saves.md in
// ig2source, "Every action is a command").
//
// In the original the UI appends each action to the outgoing buffer
// (SyncMultiplayerState): type:2 empire:2 (size:2 data:size)* 0:2. At its step,
// Net_AdvanceStep indexes the step's commands (Multiplayer_FullData_IndexCommands)
// and runs the processors, each of which polls for its own type range:
// GetMultiplayerMessageByID (0x4e6820) returns the type of the first command not yet
// taken whose type lies in [first, last], GetMultiplayerMessage (0x4e6880) takes the
// first command of a type (marks it -1) and copies its arguments out.
#pragma once

#include "core/game_fwd.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace ig2 {

struct Command {
    int type = 0, empire = 0;
    std::vector<std::vector<uint8_t>> args;
    bool taken = false;

    // argument i as T (the bytes the sender gave; missing bytes read as 0)
    template <class T> T arg(std::size_t i) const
    {
        T v{};
        if (i < args.size())
            std::memcpy(&v, args[i].data(), std::min(sizeof v, args[i].size()));
        return v;
    }
};

struct StepCommands {
    std::vector<Command> list;

    // Appends one machine's commands for the step (the buffer as sent). Returns false
    // when the buffer does not parse; what parsed is kept.
    bool add(const uint8_t* data, std::size_t size);

    // GetMultiplayerMessageByID: the type of the first command not taken in
    // [first, last], -1 when none.
    int next_in_range(int first, int last) const;

    // GetMultiplayerMessage: the first command of the type not taken, now taken;
    // nullptr when none.
    Command* take(int type);

    bool empty() const { return list.empty(); }
};

} // namespace ig2
