// GeneratePlanetPositions against the original's result for one seed (the new-game
// recording 2026-12-11-slot1: InitRandomTable(1796974958), 99 planets).
#include "core/galaxy.h"
#include "core/game.h"

#include <cstdio>
#include <memory>

int main()
{
    auto game = std::make_unique<ig2::Game>();
    game->rng.init(1796974958u, game->crt);
    ig2::generate_planet_positions(*game, 99);
    struct {
        int i;
        float x, y;
    } const want[] = {{1, 215, -177}, {2, 203, -209}, {19, -260, -51}, {50, 39, -41}, {83, -4, -5}, {98, 108, 256}, {99, 108, -256}};
    int bad = 0;
    for (const auto& w : want) {
        const float x = ig2::g::Planet_X(game->mem, w.i), y = ig2::g::Planet_Y(game->mem, w.i);
        if (x != w.x || y != w.y) {
            std::printf("planet %d: %g,%g, expected %g,%g\n", w.i, x, y, w.x, w.y);
            bad++;
        }
    }
    if (game->rng.state(1) != 0x215271d3u) {
        std::printf("stream 1 is %08x, expected 215271d3\n", game->rng.state(1));
        bad++;
    }
    std::printf(bad ? "galaxy: %d failure(s)\n" : "galaxy: all checks passed\n", bad);
    return bad ? 1 : 0;
}
