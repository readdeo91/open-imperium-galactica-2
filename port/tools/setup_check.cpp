// Runs the port's new-game set-up from a recording's seed and compares the result
// with what the original made.
//
//   tools/ig2rec.py setup-vectors REC -o setup.txt
//   build/port/setup_check setup.txt GAME_DIR
//
// After each ported step it checks that the port made as many random draws as the
// original (the next recorded draw finds its stream in the port's state), then the
// step's results: planet positions, planet names, story planet ids and variables.
#include "core/archive.h"
#include "core/galaxy.h"
#include "core/random.h"
#include "core/story.h"
#include "core/text.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

struct Draw {
    int stream, kind, line;
    uint32_t state;
};

static int failures = 0;

static void check_draws(const char* step, const ig2::RandomTable& rng, const std::vector<Draw>& draws)
{
    const auto n = rng.steps();
    if (n >= draws.size()) {
        std::printf("%s: the port made %llu draws, the recording has %zu before the first tick\n", step,
                    static_cast<unsigned long long>(n), draws.size());
        failures++;
        return;
    }
    const Draw& next = draws[n];
    if (rng.state(next.stream) != next.state) {
        std::printf("%s: after %llu draws stream %d is %08x; the original's next draw (line %d) found %08x\n", step,
                    static_cast<unsigned long long>(n), next.stream, rng.state(next.stream), next.line, next.state);
        failures++;
    } else {
        std::printf("%s: %llu draws, as the original\n", step, static_cast<unsigned long long>(n));
    }
}

int main(int argc, char** argv)
{
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s SETUP.txt GAME_DIR\n", argv[0]);
        return 2;
    }
    std::FILE* f = std::fopen(argv[1], "r");
    if (!f) {
        std::perror(argv[1]);
        return 2;
    }
    unsigned long seed = 0;
    int count = 0;
    std::vector<Draw> draws;
    std::vector<ig2::Planet> want;
    std::map<int, int> want_ids, want_vars;
    char line[512];
    while (std::fgets(line, sizeof line, f)) {
        line[std::strcspn(line, "\r\n")] = 0;
        int i = 0, a = 0, b = 0, c = 0;
        unsigned long st = 0;
        float x = 0, y = 0;
        int used = 0;
        if (std::sscanf(line, "seed %lu", &seed) == 1)
            continue;
        if (std::sscanf(line, "R %d %d %d %lx", &a, &b, &c, &st) == 4) {
            draws.push_back({a, b, c, static_cast<uint32_t>(st)});
        } else if (std::sscanf(line, "planets %d", &count) == 1) {
            want.assign(static_cast<std::size_t>(count + 1), {});
        } else if (std::sscanf(line, "P %d %f %f %n", &i, &x, &y, &used) == 3 && i > 0 && i <= count) {
            want[static_cast<std::size_t>(i)] = {line + used, x, y};
        } else if (std::sscanf(line, "S %d %d", &a, &b) == 2) {
            want_ids[a] = b;
        } else if (std::sscanf(line, "V %d %d", &a, &b) == 2) {
            want_vars[a] = b;
        }
    }
    std::fclose(f);

    ig2::DataFiles data;
    data.mount_game(argv[2]);
    ig2::KeyedStrings keyed;
    keyed.load_game_text(data);

    ig2::CrtRand crt;
    ig2::RandomTable rng;
    ig2::StoryState story;
    rng.init(static_cast<uint32_t>(seed), crt);
    std::vector<ig2::Planet> got;

    ig2::generate_planet_positions(rng, count, got);
    check_draws("GeneratePlanetPositions", rng, draws);
    ig2::name_star_systems(rng, keyed, count, got, story);
    check_draws("Galaxy_NameStarSystems", rng, draws);

    int bad = 0;
    for (int i = 1; i <= count; i++) {
        const auto& g = got[static_cast<std::size_t>(i)];
        const auto& w = want[static_cast<std::size_t>(i)];
        if (g.x != w.x || g.y != w.y || g.name != w.name) {
            if (bad < 10)
                std::printf("planet %d: port %g,%g %s, original %g,%g %s\n", i, g.x, g.y, g.name.c_str(), w.x, w.y,
                            w.name.c_str());
            bad++;
        }
    }
    std::printf("planets: %d of %d differ\n", bad, count);
    failures += bad;
    // Story ids 500.. are the star systems'; later steps add others.
    for (const auto& e : story.planet_ids()) {
        auto it = want_ids.find(e.id);
        if (it == want_ids.end() || it->second != e.planet) {
            std::printf("story planet id %d: port planet %d, original %d\n", e.id, e.planet,
                        it == want_ids.end() ? -1 : it->second);
            failures++;
        }
    }
    for (const auto& v : story.vars()) {
        auto it = want_vars.find(v.id);
        if (it == want_vars.end() || it->second != v.value) {
            std::printf("story variable %d: port %d, original %d\n", v.id, v.value, it == want_vars.end() ? -1 : it->second);
            failures++;
        }
    }
    std::printf("seed %lu: %s\n", seed, failures ? "DIFFERS" : "all checks match");
    return failures ? 1 : 0;
}
