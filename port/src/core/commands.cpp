#include "core/commands.h"

namespace ig2 {

bool StepCommands::add(const uint8_t* data, std::size_t size)
{
    const auto i16 = [&](std::size_t at) { return static_cast<int16_t>(data[at] | data[at + 1] << 8); };
    std::size_t at = 0;
    while (at + 4 <= size) {
        Command c;
        c.type = i16(at);
        c.empire = i16(at + 2);
        at += 4;
        for (;;) {
            if (at + 2 > size)
                return false;
            const int n = i16(at);
            at += 2;
            if (n == 0)
                break;
            if (n < 0 || at + static_cast<std::size_t>(n) > size)
                return false;
            c.args.emplace_back(data + at, data + at + n);
            at += static_cast<std::size_t>(n);
        }
        list.push_back(std::move(c));
    }
    return at == size;
}

int StepCommands::next_in_range(int first, int last) const
{
    for (const auto& c : list)
        if (!c.taken && c.type >= first && c.type <= last)
            return c.type;
    return -1;
}

Command* StepCommands::take(int type)
{
    for (auto& c : list)
        if (!c.taken && c.type == type) {
            c.taken = true;
            return &c;
        }
    return nullptr;
}

} // namespace ig2
