// GeneratePlanetPositions against the original's result for one seed (the new-game
// recording 2026-12-11-slot1: InitRandomTable(1796974958), 99 planets).
#include "core/galaxy.h"

#include <cstdio>

int main()
{
    ig2::CrtRand crt;
    ig2::RandomTable rng;
    rng.init(1796974958u, crt);
    std::vector<ig2::PlanetPos> p;
    ig2::generate_planet_positions(rng, 99, p);
    struct {
        int i;
        float x, y;
    } const want[] = {{1, 215, -177}, {2, 203, -209}, {19, -260, -51}, {50, 39, -41}, {83, -4, -5}, {98, 108, 256}, {99, 108, -256}};
    int bad = 0;
    for (const auto& w : want) {
        const auto& g = p[static_cast<std::size_t>(w.i)];
        if (g.x != w.x || g.y != w.y) {
            std::printf("planet %d: %g,%g, expected %g,%g\n", w.i, g.x, g.y, w.x, w.y);
            bad++;
        }
    }
    if (rng.state(1) != 0x215271d3u) {
        std::printf("stream 1 is %08x, expected 215271d3\n", rng.state(1));
        bad++;
    }
    std::printf(bad ? "galaxy: %d failure(s)\n" : "galaxy: all checks passed\n", bad);
    return bad ? 1 : 0;
}
