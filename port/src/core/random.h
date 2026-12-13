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
#include <vector>
#include <cstddef>
#include <cstdint>

namespace ig2 {

// The MSVC C runtime's rand(): holdrand = holdrand * 214013 + 2531011, the result is
// bits 16..30. srand(seed) sets holdrand to the seed.
class CrtRand {
public:
    CrtRand() = default;
    CrtRand(const CrtRand&) = delete;
    CrtRand& operator=(const CrtRand&) = delete;
    // Keep the state at `holdrand` (the game's g_CRT_holdrand in its memory image).
    void bind(uint32_t* holdrand) { holdrand_ = holdrand; }
    void srand(uint32_t seed) { *holdrand_ = seed; }
    int rand()
    {
        *holdrand_ = *holdrand_ * 214013u + 2531011u;
        return static_cast<int>((*holdrand_ >> 16) & 0x7fff);
    }
    // n calls whose values only the screen uses (particles, sounds): the state moves on
    void skip(int n)
    {
        for (int i = 0; i < n; i++)
            rand();
    }
    uint32_t state() const { return *holdrand_; }
    void set_state(uint32_t s) { *holdrand_ = s; }

private:
    uint32_t own_ = 1; // the runtime's start value
    uint32_t* holdrand_ = &own_;
};

class RandomTable {
public:
    static constexpr int kStreams = 21;

    RandomTable() = default;
    RandomTable(const RandomTable&) = delete;
    RandomTable& operator=(const RandomTable&) = delete;
    // Keep the streams at `table` (21 u32: the game's g_RandomTable in its memory
    // image) instead of in this object.
    void bind(uint32_t* table) { table_ = table; }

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

    uint32_t state(int stream) const { return table_[stream]; }
    // Steps made since init (draws and inline steps): for checking against recordings.
    uint64_t steps() const { return steps_; }
    void set_state(int stream, uint32_t s) { table_[stream] = s; }
    // When set, the stream of every step is appended (for finding where a run
    // leaves a recording).
    std::vector<uint8_t>* trace = nullptr;
    // When set, each step's stream and the state before it.
    struct Step {
        uint8_t stream;
        uint32_t state_before;
        // a draw's range, or a weighted pick's weight and total (lo, hi), as the
        // recorder writes them; set by draw() and WeightedPick::pick
        int32_t lo = 0, hi = 0;
        bool ranged = false;
    };
    std::vector<Step>* log = nullptr;

private:
    std::array<uint32_t, kStreams> own_{};
    uint32_t* table_ = own_.data();
    uint64_t steps_ = 0;
};

// Random_WeightedPick (0x5252b0) and Random_WeightedPick_Reset (0x5252a0, was
// ResetRandomGenerator): one pick among candidates, each kept with chance
// weight / (total weight so far) (reservoir sampling). The two counters are
// globals of the game (g_WeightedPick_Count, g_WeightedPick_TotalWeight).
struct WeightedPick {
    int32_t* count;
    int32_t* total;
    void reset() { *count = *total = 0; }
    // Steps `stream`; true when this candidate is the pick so far.
    bool pick(RandomTable& rng, int stream, int32_t weight);
};

} // namespace ig2
