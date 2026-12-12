#include "core/random.h"

#include <cstdlib>

namespace ig2 {

void RandomTable::init(uint32_t seed, CrtRand& crt)
{
    crt.srand(seed);
    steps_ = 0;
    for (auto& s : table_) {
        // The original masks with 0x80007fff and sign-extends a negative value;
        // rand() is never negative, so the value is stored as it is.
        s = static_cast<uint32_t>(crt.rand());
    }
}

int RandomTable::draw(int stream, int32_t lo, int32_t hi)
{
    const uint32_t v = step_stream(stream);
    if (hi < lo)
        return lo;
    // ((int)v >> 16) & 0x7fff, then a 64-bit signed remainder by (hi - lo + 1)
    // computed in 32 bits (it wraps for ranges wider than 2^31, as in the original;
    // a range of exactly 2^32 divides by zero there).
    const int64_t bits = static_cast<int64_t>((v >> 16) & 0x7fff);
    const int32_t span = static_cast<int32_t>(static_cast<uint32_t>(hi) - static_cast<uint32_t>(lo) + 1u);
    if (span == 0)
        std::abort(); // the original's idiv faults: the game crashes
    const int64_t r = bits % static_cast<int64_t>(span);
    return static_cast<int>(static_cast<uint32_t>(r) + static_cast<uint32_t>(lo)); // wraps like the original's add
}

uint32_t RandomTable::step_stream(int stream)
{
    auto& s = table_[static_cast<std::size_t>(stream)];
    s = step(s);
    steps_++;
    return s;
}

} // namespace ig2
