// The game's random numbers.
//
// The original has two generators:
// - its own table of 21 streams (g_RandomTable, 0x993eac), stepped by GetRandom
//   (0x525170), Random_Range (0x525110) and copies of the step compiled into other
//   functions (revolts, viruses, Random_WeightedPick). The simulation draws from it;
//   stream 12 is drawing's own.
// - the C runtime's rand() (MSVC: one 32-bit state, `holdrand`), which
//   InitRandomTable seeds and reads the table from, and which screen code and some
//   set-up code call directly.
//
// Both are part of the game state: a port must step them exactly as the original
// does, draw for draw, or the game goes another way.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace ig2 {

// The MSVC C runtime's rand(): holdrand = holdrand * 214013 + 2531011, the result is
// bits 16..30. srand(seed) sets holdrand to the seed.
class CrtRand {
public:
    void srand(uint32_t seed) { holdrand_ = seed; }
    int rand()
    {
        holdrand_ = holdrand_ * 214013u + 2531011u;
        return static_cast<int>((holdrand_ >> 16) & 0x7fff);
    }
    uint32_t state() const { return holdrand_; }
    void set_state(uint32_t s) { holdrand_ = s; }

private:
    uint32_t holdrand_ = 1; // the runtime's start value
};

class RandomTable {
public:
    static constexpr int kStreams = 21;

    // InitRandomTable(seed) (0x5250d0): srand(seed), then one rand() per stream.
    void init(uint32_t seed, CrtRand& crt);

    // One step of a stream, as every draw does it: an LCG step, then the 32-bit
    // value rotated right by 11.
    static uint32_t step(uint32_t state)
    {
        uint32_t v = state * 0x343fdu + 0x269ec3u;
        return (v >> 11) | (v << 21);
    }

    // GetRandom(stream, lo, hi, file, line) (0x525170) and Random_Range(stream, lo,
    // hi) (0x525110): step the stream, then lo + (bits 16..30) % (hi - lo + 1); lo
    // when hi < lo (the stream is stepped anyway). GetRandom also writes a log line
    // (not for stream 0 or 12); the draw itself is the same.
    int draw(int stream, int32_t lo, int32_t hi);

    // A copy of the step compiled into another function: steps the stream and
    // returns the new state (each caller uses it its own way).
    uint32_t step_stream(int stream);

    uint32_t state(int stream) const { return table_[static_cast<std::size_t>(stream)]; }
    // Steps made since init (draws and inline steps): for checking against recordings.
    uint64_t steps() const { return steps_; }
    void set_state(int stream, uint32_t s) { table_[static_cast<std::size_t>(stream)] = s; }

private:
    std::array<uint32_t, kStreams> table_{};
    uint64_t steps_ = 0;
};

} // namespace ig2
