// The generator against values worked out by hand (a Python model of the original's
// code); tools/rng_check.cpp checks it against a recording's draws.
#include "core/random.h"

#include <cstdio>

static int failures = 0;

#define CHECK_EQ(a, b)                                                                     \
    do {                                                                                   \
        const auto va = (a);                                                               \
        const auto vb = (b);                                                               \
        if (va != vb) {                                                                    \
            std::printf("%s:%d: %s is %lld, expected %lld\n", __FILE__, __LINE__, #a,     \
                        static_cast<long long>(va), static_cast<long long>(vb));           \
            failures++;                                                                    \
        }                                                                                  \
    } while (0)

int main()
{
    // The MSVC runtime's rand() after srand(1).
    ig2::CrtRand crt;
    crt.srand(1);
    CHECK_EQ(crt.rand(), 41);
    CHECK_EQ(crt.rand(), 18467);
    CHECK_EQ(crt.rand(), 6334);
    CHECK_EQ(crt.rand(), 26500);

    // InitRandomTable(12345): one rand() per stream.
    ig2::RandomTable t;
    t.init(12345, crt);
    CHECK_EQ(t.state(0), 7584u);
    CHECK_EQ(t.state(1), 19164u);
    CHECK_EQ(t.state(2), 25795u);
    CHECK_EQ(t.state(20), 10218u);

    // Draws on stream 2, including a one-value range and hi < lo (returns lo, but
    // the stream is stepped).
    CHECK_EQ(t.draw(2, 0, 4), 3);
    CHECK_EQ(t.draw(2, 400, 600), 438);
    CHECK_EQ(t.draw(2, 0, 99), 30);
    CHECK_EQ(t.draw(2, 5, 5), 5);
    CHECK_EQ(t.draw(2, 7, 3), 7);
    CHECK_EQ(t.state(2), 0xf72fab9au);

    // One step from a state seen in a recording (slot 2, tick 93,974).
    CHECK_EQ(ig2::RandomTable::step(0x8c9d9a31u), 0x8600babau);

    if (failures)
        std::printf("%d failure(s)\n", failures);
    else
        std::printf("random: all checks passed\n");
    return failures ? 1 : 0;
}
