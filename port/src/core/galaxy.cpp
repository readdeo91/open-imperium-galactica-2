#include "core/galaxy.h"

#include <cstdint>

namespace ig2 {

void generate_planet_positions(RandomTable& rng, int count, std::vector<Planet>& planets)
{
    planets.assign(static_cast<std::size_t>(count > 0 ? count + 1 : 1), Planet{});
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

void name_star_systems(RandomTable& rng, const KeyedStrings& keyed, int count, std::vector<Planet>& planets,
                       StoryState& story)
{
    constexpr int kMaxSystems = 15, kMaxMembers = 21, kFull = 20;
    std::string names[kMaxSystems];
    for (int i = 0; i < kMaxSystems; i++)
        names[i] = keyed.get(0x1d, i + 1);

    int systems = count <= 50 ? count / 7 : count <= 100 ? count / 9 : count <= 150 ? count / 11 : count <= 200 ? count / 13 : kMaxSystems;
    if (systems > kMaxSystems)
        systems = kMaxSystems;

    auto X = [&](int p) { return planets[static_cast<std::size_t>(p)].x; };
    auto Y = [&](int p) { return planets[static_cast<std::size_t>(p)].y; };
    // ftol(dy*dy + dx*dx) of float differences; coordinates are whole numbers, so exact.
    auto d2 = [&](int a, int b) {
        const float dx = X(a) - X(b), dy = Y(a) - Y(b);
        return static_cast<int>(static_cast<double>(dy) * dy + static_cast<double>(dx) * dx);
    };

    std::vector<int> system_of(static_cast<std::size_t>(count + 1), 0); // 1-based system, 0 = free
    int members[kMaxSystems][kMaxMembers] = {};
    int sizes[kMaxSystems] = {};

    const int first = rng.draw(1, 1, count); // line 5146
    members[0][0] = first;
    sizes[0] = 1;
    system_of[static_cast<std::size_t>(first)] = 1;

    int pick = systems; // the original reuses this slot; it holds the count until a pick
    for (int k = 2; k <= systems; k++) {
        sizes[k - 1] = 1;
        int best = 0;
        for (int b = 1; b <= count; b++) {
            if (system_of[static_cast<std::size_t>(b)])
                continue;
            int nearest = 10000000;
            for (int j = 0; j < k - 1; j++) {
                const int v = d2(b, members[j][0]);
                if (nearest > v)
                    nearest = v;
            }
            if (best < nearest) {
                best = nearest;
                pick = b;
            }
        }
        system_of[static_cast<std::size_t>(pick)] = k;
        members[k - 1][0] = pick;
    }

    // sums[j][b]: the sum of squared distances from planet b to system j's members.
    std::vector<std::vector<int>> sums(static_cast<std::size_t>(kMaxSystems), std::vector<int>(static_cast<std::size_t>(count + 1)));
    int best_planet = 0, best_system = 0; // kept between rounds, as in the original
    for (int round = count - systems; round > 0; round--) {
        for (int b = 1; b <= count; b++) {
            if (system_of[static_cast<std::size_t>(b)])
                continue;
            for (int j = 0; j < systems; j++) {
                int sum = 0;
                for (int m = 0; m < sizes[j]; m++)
                    sum += d2(b, members[j][m]);
                sums[static_cast<std::size_t>(j)][static_cast<std::size_t>(b)] = sum;
            }
        }
        int best = 0;
        for (int b = 1; b <= count; b++) {
            if (system_of[static_cast<std::size_t>(b)])
                continue;
            for (int k = 1; k <= systems; k++) {
                const int n = sizes[k - 1];
                if (n >= kFull)
                    continue;
                int other = 10000000;
                for (int c = 1; c <= systems; c++)
                    if (c != k && other > sums[static_cast<std::size_t>(c - 1)][static_cast<std::size_t>(b)])
                        other = sums[static_cast<std::size_t>(c - 1)][static_cast<std::size_t>(b)];
                const int score = other / (sums[static_cast<std::size_t>(k - 1)][static_cast<std::size_t>(b)] + 1) * 100 / n;
                if (best < score) {
                    best_planet = b;
                    best_system = k;
                    best = score;
                }
            }
        }
        // (with best_system still 0 the original writes before its arrays; not
        // reachable with real maps: the first round always finds a score)
        if (best_system < 1)
            continue;
        const int n = ++sizes[best_system - 1];
        if (n <= kMaxMembers)
            members[best_system - 1][n - 1] = best_planet;
        system_of[static_cast<std::size_t>(best_planet)] = best_system;
    }

    for (int p = 1; p <= count; p++)
        planets[static_cast<std::size_t>(p)].name = "ERROR!!!";
    for (int j = 0; j < systems; j++) {
        for (int m = 0; m < sizes[j]; m++) {
            // strncpy(name, system, 20); strncat(name, " ", 20); strncat(name, number, 20)
            std::string name = names[j].substr(0, 20);
            name += ' ';
            name += std::to_string(m + 1);
            planets[static_cast<std::size_t>(members[j][m])].name = name;
        }
        const int r = rng.draw(1, 1, sizes[j]); // line 5268
        story.add_planet_id(members[j][r - 1], 500 + j);
    }
    story.set_var(500, systems);
}

} // namespace ig2
