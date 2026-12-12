#include "core/galaxy.h"

#include <cstdint>

namespace ig2 {

void generate_planet_positions(RandomTable& rng, int count, std::vector<PlanetPos>& planets)
{
    planets.assign(static_cast<std::size_t>(count > 0 ? count + 1 : 1), PlanetPos{});
    if (count < 1)
        return;

    const int radius = count <= 30 ? 100 : count <= 50 ? 160 : count <= 70 ? 230 : 300;
    const int half = radius * 260 / 300;
    const int64_t r2 = static_cast<int64_t>(radius) * radius;

    // Integer copies: every coordinate is a whole number (GetRandom's result).
    std::vector<int> xs(static_cast<std::size_t>(count + 1)), ys(static_cast<std::size_t>(count + 1));
    for (int p = 1; p <= count; p++) {
        for (;;) {
            const int x = rng.draw(1, -half, half); // starmap.cpp line 5042
            const int y = rng.draw(1, -half, half); // line 5043
            if (static_cast<int64_t>(x) * x + static_cast<int64_t>(y) * y > r2)
                continue;
            bool clear = true;
            for (int q = 1; q < p; q++) {
                const int dx = xs[static_cast<std::size_t>(q)] - x, dy = ys[static_cast<std::size_t>(q)] - y;
                if (dx * dx + dy * dy < 400)
                    clear = false; // the original checks every earlier planet, no early exit
            }
            if (!clear)
                continue;
            xs[static_cast<std::size_t>(p)] = x;
            ys[static_cast<std::size_t>(p)] = y;
            break;
        }
    }

    // Nearest-neighbour renumbering.
    std::vector<char> free_(static_cast<std::size_t>(count + 1), 1);
    std::vector<int> order;
    order.reserve(static_cast<std::size_t>(count));
    order.push_back(1);
    free_[1] = 0;
    for (int n = 1; n < count; n++) {
        const int last = order.back();
        int best = 0;
        int best_d = 10000000;
        for (int k = 1; k <= count; k++) {
            if (!free_[static_cast<std::size_t>(k)])
                continue;
            const int dx = xs[static_cast<std::size_t>(last)] - xs[static_cast<std::size_t>(k)];
            const int dy = ys[static_cast<std::size_t>(last)] - ys[static_cast<std::size_t>(k)];
            const int d = dy * dy + dx * dx;
            if (d < best_d) {
                best = k;
                best_d = d;
            }
        }
        order.push_back(best);
        free_[static_cast<std::size_t>(best)] = 0; // best is never 0 here: a free planet is always left
    }
    for (int i = 0; i < count; i++) {
        const int from = order[static_cast<std::size_t>(i)];
        planets[static_cast<std::size_t>(i + 1)].x = static_cast<float>(xs[static_cast<std::size_t>(from)]);
        planets[static_cast<std::size_t>(i + 1)].y = static_cast<float>(ys[static_cast<std::size_t>(from)]);
    }
}

} // namespace ig2
