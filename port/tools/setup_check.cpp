// Runs the port's new-game set-up from a recording's seed and compares the result
// with what the original made.
//
//   tools/ig2rec.py setup-vectors REC -o setup.txt     (also writes setup.txt.data)
//   build/port/setup_check setup.txt GAME_DIR
//
// The game's settings that the set-up reads (planet count, empires, races) are
// taken from the recording's first snapshot. After each ported step it checks that
// the port made as many random draws as the original (the next recorded draw finds
// its stream in the port's state), then compares the globals the step wrote with
// the snapshot.
#include "core/galaxy.h"
#include "core/game.h"
#include "core/planets.h"
#include "core/session.h"
#include "core/tick.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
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

// The snapshot (.data from its base).
struct Snapshot {
    uint32_t base = 0;
    std::vector<uint8_t> bytes;
    const uint8_t* at(uint32_t addr, uint32_t n) const
    {
        if (addr < base || addr + n > base + bytes.size())
            return nullptr;
        return bytes.data() + (addr - base);
    }
};

// Compares `size` bytes at `addr` per planet record field.
static void compare(const char* what, const ig2::Memory& m, const Snapshot& s, uint32_t addr, uint32_t size, int count,
                    uint32_t stride)
{
    int bad = 0;
    for (int i = 1; i <= count; i++) {
        const uint32_t a = addr + static_cast<uint32_t>(i) * stride;
        const uint8_t* want = s.at(a, size);
        const uint8_t* got = m.ptr(a, size);
        if (!want || std::memcmp(want, got, size) != 0) {
            if (bad < 5) {
                std::printf("  %s [%d]: port", what, i);
                for (uint32_t k = 0; k < size; k++)
                    std::printf(" %02x", got[k]);
                std::printf(", original");
                for (uint32_t k = 0; want && k < size; k++)
                    std::printf(" %02x", want[k]);
                std::printf("\n");
            }
            bad++;
        }
    }
    std::printf("%s: %d of %d differ\n", what, bad, count);
    failures += bad;
}

template <class T> static T snap_get(const Snapshot& s, uint32_t addr)
{
    T v{};
    if (const uint8_t* p = s.at(addr, sizeof v))
        std::memcpy(&v, p, sizeof v);
    return v;
}

// With the recording's snapshot from before the set-up (SETUP.txt.before): the
// port's InitializeGameSession from the seed on, then the whole image compared.
static int run_session(const char* setup, const char* game_dir, unsigned long seed, Snapshot snap,
                       const std::vector<Draw>& draws, int mode)
{
    {
        // the snapshot when InitializeGameSession returns (recordings from 2026-12-12 on)
        std::ifstream dn(std::string(setup) + ".done", std::ios::binary);
        std::vector<uint8_t> done((std::istreambuf_iterator<char>(dn)), {});
        if (done.size() == snap.bytes.size()) {
            snap.bytes = std::move(done);
            std::printf("comparing with the snapshot at the end of the set-up (.done)\n");
        } else {
            std::printf("comparing with the first tick's snapshot (.data; no .done)\n");
        }
    }
    std::ifstream d(std::string(setup) + ".before", std::ios::binary);
    std::vector<uint8_t> before((std::istreambuf_iterator<char>(d)), {});
    if (before.size() != snap.bytes.size()) {
        std::fprintf(stderr, "%s.before: missing or not the size of the .data snapshot\n", setup);
        return 2;
    }
    auto game = std::make_unique<ig2::Game>();
    game->open_game_dir(game_dir);
    auto& m = game->mem;
    std::memcpy(m.ptr(snap.base, static_cast<uint32_t>(before.size())), before.data(), before.size());
    std::printf("seed %lu, mode %d, %zu draws before the first tick\n", seed, mode, draws.size());
    // InitMessageSystem's srand(time(0)): the time whose rand() values give the
    // snapshot's first empire diplomacy numbers (searched near the seed, itself a time)
    {
        const int32_t want[5] = {snap_get<int32_t>(snap, 0x834530), snap_get<int32_t>(snap, 0x8a7720),
                                 snap_get<int32_t>(snap, 0x8a9714), snap_get<int32_t>(snap, 0x8a779c),
                                 snap_get<int32_t>(snap, 0x8a9d14)};
        for (int64_t d = 0; d < 7200; d++)
            for (int sign : {1, -1}) {
                const uint32_t t = static_cast<uint32_t>(static_cast<int64_t>(seed) + sign * d);
                uint32_t h = t;
                auto rnd = [&h] {
                    h = h * 214013u + 2531011u;
                    return static_cast<int>((h >> 16) & 0x7fff);
                };
                if (rnd() % 10 == want[0] && rnd() % 10 == want[1] && rnd() % 12 + 1 == want[2] && rnd() % 10 == want[3] &&
                    rnd() % 10 + 30 == want[4]) {
                    game->wall_clock = [t] { return t; };
                    std::printf("time(0) at the set-up: %u (seed %+lld)\n", t, static_cast<long long>(t) - static_cast<long long>(seed));
                    d = 7200;
                    break;
                }
            }
    }
    std::vector<uint8_t> trace;
    game->rng.trace = &trace;
    ig2::initialize_game_session_from_seed(*game, static_cast<uint32_t>(seed), mode);
    check_draws("InitializeGameSession", game->rng, draws);
    for (std::size_t i = 0; i < trace.size() && i < draws.size(); i++)
        if (trace[i] != draws[i].stream) {
            std::printf("  first different stream at draw %zu: port %d, original %d (line %d)\n", i, trace[i],
                        draws[i].stream, draws[i].line);
            break;
        }
    for (const auto& w : game->missing)
        std::printf("  not ported: %s\n", w.c_str());
    // heap pointers: only whether they are null is compared
    for (uint32_t a : game->heap_slots) {
        const uint8_t* want = snap.at(a, 4);
        uint32_t w = 0;
        std::memcpy(&w, want, 4);
        if ((w != 0) == (m.at<uint32_t>(a) != 0))
            m.at<uint32_t>(a) = w;
    }
    // not game state: the C runtime's stdio (stderr's buffer, the flush count) and
    // Log_Write's flush mark (game clock of the last log flush)
    struct Skip {
        uint32_t addr, size;
    };
    static constexpr Skip kNotGameState[] = {{0x71e9d0, 4}, {0xc25e6c, 1}, {0xa9d4a8, 4}};
    for (const auto& k : kNotGameState)
        std::memcpy(m.ptr(k.addr, k.size), snap.at(k.addr, k.size), k.size);
    int bad = 0;
    for (std::size_t i = 0; i < snap.bytes.size(); i++)
        bad += m.ptr(snap.base + static_cast<uint32_t>(i))[0] != snap.bytes[i];
    std::printf("%d bytes differ (tools/imagediff.py with IG2_DUMP lists them)\n", bad);
    if (const char* dump = std::getenv("IG2_DUMP")) {
        std::ofstream out(dump, std::ios::binary);
        out.write(reinterpret_cast<const char*>(m.ptr(snap.base, static_cast<uint32_t>(snap.bytes.size()))),
                  static_cast<std::streamsize>(snap.bytes.size()));
    }
    if (const char* tick_dump = std::getenv("IG2_TICK_DUMP")) {
        // the first simulation tick, against the first tick's snapshot (.data); the
        // screen's frames between the two snapshots are not run
        game->missing.clear();
        ig2::sim_tick(*game);
        for (const auto& w : game->missing)
            std::printf("  tick: not ported: %s\n", w.c_str());
        std::ifstream dt(std::string(setup) + ".data", std::ios::binary);
        const std::vector<uint8_t> after((std::istreambuf_iterator<char>(dt)), {});
        int tick_bad = 0;
        for (std::size_t i = 0; i < after.size() && i < snap.bytes.size(); i++)
            tick_bad += m.ptr(snap.base + static_cast<uint32_t>(i))[0] != after[i];
        std::printf("after tick 1: %d bytes differ from .data\n", tick_bad);
        std::ofstream out(tick_dump, std::ios::binary);
        out.write(reinterpret_cast<const char*>(m.ptr(snap.base, static_cast<uint32_t>(snap.bytes.size()))),
                  static_cast<std::streamsize>(snap.bytes.size()));
    }
    return failures || bad ? 1 : 0;
}

int main(int argc, char** argv)
{
    int session_mode = -1;
    if (argc == 5 && std::strcmp(argv[1], "--session") == 0) {
        session_mode = std::atoi(argv[2]);
        argv += 2;
        argc -= 2;
    }
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s [--session MODE] SETUP.txt GAME_DIR\n", argv[0]);
        return 2;
    }
    std::FILE* f = std::fopen(argv[1], "r");
    if (!f) {
        std::perror(argv[1]);
        return 2;
    }
    unsigned long seed = 0;
    Snapshot snap;
    std::vector<Draw> draws;
    char line[512];
    while (std::fgets(line, sizeof line, f)) {
        int a = 0, b = 0, c = 0;
        unsigned long st = 0;
        if (std::sscanf(line, "seed %lu", &seed) == 1)
            continue;
        if (std::sscanf(line, "snapshot %lx", &st) == 1)
            snap.base = static_cast<uint32_t>(st);
        else if (std::sscanf(line, "R %d %d %d %lx", &a, &b, &c, &st) == 4)
            draws.push_back({a, b, c, static_cast<uint32_t>(st)});
    }
    std::fclose(f);
    {
        std::ifstream d(std::string(argv[1]) + ".data", std::ios::binary);
        snap.bytes.assign(std::istreambuf_iterator<char>(d), {});
    }
    if (!snap.base || snap.bytes.empty()) {
        std::fprintf(stderr, "%s: no snapshot (run setup-vectors again)\n", argv[1]);
        return 2;
    }

    if (session_mode >= 0)
        return run_session(argv[1], argv[2], seed, snap, draws, session_mode);

    auto game = std::make_unique<ig2::Game>();
    game->open_game_dir(argv[2]);
    auto& m = game->mem;
    namespace g = ig2::g;
    // The settings of this game (set before the set-up, unchanged by it).
    g::ScenarioNumPlanets(m) = snap_get<int32_t>(snap, g::ScenarioNumPlanets.addr);
    g::MaxPlanets_Global(m) = snap_get<int32_t>(snap, g::MaxPlanets_Global.addr);
    g::MajorEmpireCount(m) = snap_get<int32_t>(snap, g::MajorEmpireCount.addr);
    g::EmpireCount(m) = snap_get<int32_t>(snap, g::EmpireCount.addr);
    for (int e = 0; e <= 18; e++) {
        g::EmpireActiveFlags(m, e) = snap_get<uint8_t>(snap, g::EmpireActiveFlags.addr + static_cast<uint32_t>(e));
        g::Empire_Race(m, e) = snap_get<uint8_t>(snap, g::Empire_Race.addr + static_cast<uint32_t>(e));
    }
    g::Player_EmpireID(m) = snap_get<int32_t>(snap, g::Player_EmpireID.addr);
    // InitializeGameSession: an empty building list for planets 1..200
    for (int p = 1; p <= 200; p++) {
        ig2::planet_buildings_resize(*game, p, 0);
        g::Planet_BuildingSlotsUsed(m, p) = 0;
    }
    const int count = g::ScenarioNumPlanets(m);
    std::printf("seed %lu, %d planets, %zu draws before the first tick\n", seed, count, draws.size());

    game->rng.init(static_cast<uint32_t>(seed), game->crt);
    // InitGameSubsystems, step by step (planets.cpp init_game_subsystems).
    for (int p = 1; p <= g::MaxPlanets_Global(m); p++)
        std::memcpy(m.ptr(g::kPlanetRecords + static_cast<uint32_t>(p) * g::kPlanetRecordSize, g::kPlanetRecordSize),
                    m.ptr(g::kPlanetRecords, g::kPlanetRecordSize), g::kPlanetRecordSize);
    ig2::generate_planet_positions(*game, count);
    check_draws("GeneratePlanetPositions", game->rng, draws);
    ig2::name_star_systems(*game, count);
    check_draws("Galaxy_NameStarSystems", game->rng, draws);
    compare("planet x, y", m, snap, g::kPlanetRecords + 0x18, 8, count, g::kPlanetRecordSize);
    compare("planet names", m, snap, g::kPlanetRecords, 0x18, count, g::kPlanetRecordSize);
    compare("story planet ids (500..)", m, snap, g::kStory_PlanetIDMap, 8, g::Story_PlanetIDMapCount(m), 8);

    ig2::initialize_all_planets(*game);
    g::NewGame_GalaxyBuilt(m) = 1;
    check_draws("InitializeAllPlanets", game->rng, draws);
    compare("start planets", m, snap, g::Empire_StartPlanet.addr, 4, g::MajorEmpireCount(m), 4);
    compare("home slots", m, snap, g::Planet_HomeSlot.addr, 4, g::MaxPlanets_Global(m), 4);
    compare("surface type", m, snap, g::Planet_SurfaceType.addr(0), 1, count, g::kPlanetRecordSize);
    compare("colony map", m, snap, g::Planet_ColonyMapID.addr(0), 1, count, g::kPlanetRecordSize);
    // Later steps of InitializeGameSession change two planets of this recording (the
    // player's home production, 52, and a second colony, 53): --session checks those.
    compare("base production", m, snap, g::Planet_BaseProductionPercent.addr(0), 4, count, g::kPlanetRecordSize);
    for (int e = 1; e <= g::MajorEmpireCount(m); e++) {
        const int home = g::Empire_StartPlanet(m, e);
        std::printf("empire %d home %d: %d buildings:", e, home, g::Planet_BuildingCount(m, home));
        for (int i = 1; i <= g::Planet_BuildingSlotsUsed(m, home); i++) {
            const auto& b = game->buildings[static_cast<std::size_t>(home)][static_cast<std::size_t>(i)];
            std::printf(" %d@%g,%g", b.type(), b.get<float>(0xc), b.get<float>(0x10));
        }
        std::printf("\n");
    }
    // (owners and races come from the session's later steps: --session checks them)

    if (const char* dump = std::getenv("IG2_DUMP")) {
        // the port's .data, for tools/imagediff.py
        std::ofstream out(dump, std::ios::binary);
        out.write(reinterpret_cast<const char*>(m.ptr(snap.base, static_cast<uint32_t>(snap.bytes.size()))),
                  static_cast<std::streamsize>(snap.bytes.size()));
    }
    std::printf("seed %lu: %s\n", seed, failures ? "DIFFERS" : "all checks match");
    return failures ? 1 : 0;
}
