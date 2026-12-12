// Runs the port's new-game set-up from a recording's seed and compares the result
// with what the original made.
//
//   tools/ig2rec.py setup-vectors REC -o setup.txt
//   build/port/setup_check setup.txt
//
// Checks so far: GeneratePlanetPositions (every planet's x and y, and that it made
// as many stream 1 draws as the original: stream 1's state afterwards is the one
// the next step's first draw found).
#include "core/galaxy.h"
#include "core/random.h"

#include <cstdio>
#include <vector>

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s SETUP.txt\n", argv[0]);
        return 2;
    }
    std::FILE* f = std::fopen(argv[1], "r");
    if (!f) {
        std::perror(argv[1]);
        return 2;
    }
    unsigned long seed = 0, next1 = 0;
    int count = 0;
    std::vector<ig2::PlanetPos> want;
    char line[256];
    while (std::fgets(line, sizeof line, f)) {
        int i = 0;
        float x = 0, y = 0;
        if (std::sscanf(line, "seed %lu", &seed) == 1 || std::sscanf(line, "next1 %lx", &next1) == 1)
            continue;
        if (std::sscanf(line, "planets %d", &count) == 1) {
            want.assign(static_cast<std::size_t>(count + 1), {});
            continue;
        }
        if (std::sscanf(line, "P %d %f %f", &i, &x, &y) == 3 && i > 0 && i <= count)
            want[static_cast<std::size_t>(i)] = {x, y};
    }
    std::fclose(f);

    ig2::CrtRand crt;
    ig2::RandomTable rng;
    rng.init(static_cast<uint32_t>(seed), crt);
    std::vector<ig2::PlanetPos> got;
    ig2::generate_planet_positions(rng, count, got);

    int bad = 0;
    for (int i = 1; i <= count; i++) {
        const auto& g = got[static_cast<std::size_t>(i)];
        const auto& w = want[static_cast<std::size_t>(i)];
        if (g.x != w.x || g.y != w.y) {
            if (bad < 10)
                std::printf("planet %d: port %g,%g, original %g,%g\n", i, g.x, g.y, w.x, w.y);
            bad++;
        }
    }
    const bool draws_ok = rng.state(1) == static_cast<uint32_t>(next1);
    if (!draws_ok)
        std::printf("stream 1 after the positions: port %08x, original %08lx\n", rng.state(1), next1);
    std::printf("seed %lu: %d planets, %d positions differ; stream 1 %s\n", seed, count, bad,
                draws_ok ? "matches" : "differs");
    return bad || !draws_ok ? 1 : 0;
}
