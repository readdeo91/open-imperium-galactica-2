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
#include "core/ai_daily.h"
#include "core/story.h"
#include "core/fleets.h"
#include "core/galaxy.h"
#include "core/original_save.h"
#include "core/game.h"
#include "core/planets.h"
#include "core/save.h"
#include "core/session.h"
#include "core/commands.h"
#include "core/grwar.h"
#include "core/spacewar.h"
#include "core/tick.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <array>
#include <map>
#include <stdexcept>
#include <fstream>
#include <iterator>
#include <memory>
#include <new>
#include <string>
#include <optional>
#include <map>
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
// The ticks after the set-up, against tools/ig2rec.py tick-vectors: the draws of
// each simulation step and of the commands step before it (stream and state before
// each), the streams after it, and the memory at each snapshot. Draws of the screen
// frames are made as the recording has them (stepping the stream). Stops at the first
// difference (IG2_TICKS_KEEP=1: sets the streams to the recording's and goes on).
// --state: the tick-vector lines up to and including this tick's T line are skipped
// (the state is the game after that tick's step; its commands step comes next)
static int g_ticks_from = 0;
static bool g_from_state = false; // --state: the recording saved the game at each snapshot

// one record of IG2_BATTLE_DUMP: tick, kind (7 record, 8 objects, 9 shots, 10 wings), owner (the
// shot type), the battle's step, the length, then the bytes
void write_battle_record(std::FILE* f, ig2::Game& game, int tick, uint32_t kind, uint32_t owner, uint32_t step,
                         uint32_t addr, uint32_t len)
{
    const uint32_t head[5] = {static_cast<uint32_t>(tick), kind, owner, step, len};
    std::fwrite(head, sizeof head, 1, f);
    std::fwrite(game.mem.ptr(addr, len), 1, len, f);
}

void write_battle_dump(ig2::Game& game, std::FILE* f, int tick)
{
    auto& m = game.mem;
    const uint32_t battle = m.at<uint32_t>(0x6f1490);
    if (battle < 0xa9e6c8 || !m.at<uint32_t>(battle + 0xc20))
        return;
    const uint32_t step = m.at<uint32_t>(battle + 0xc4c);
    write_battle_record(f, game, tick, 7, 0, step, battle, 0x2dec);
    const int n = m.at<int32_t>(battle + 0xc28);
    if (n > 0)
        write_battle_record(f, game, tick, 8, 0, step, m.at<uint32_t>(battle + 0xc20), 600u * static_cast<uint32_t>(n));
    const int nw = m.at<int32_t>(battle + 0xc2c);
    if (nw > 0 && m.at<uint32_t>(battle + 0xc24))
        write_battle_record(f, game, tick, 10, 0, step, m.at<uint32_t>(battle + 0xc24), 0xa8u * static_cast<uint32_t>(nw));
    uint32_t t = 0;
    for (uint32_t type = 0x7020e0; type < 0x7033a0; type += 0x78, t++) {
        const int c = m.at<int32_t>(type + 0x14);
        if (m.at<uint8_t>(type) && c > 0 && m.at<uint32_t>(type + 0x74))
            write_battle_record(f, game, tick, 9, t, step, m.at<uint32_t>(type + 0x74), 0xa8u * static_cast<uint32_t>(c));
    }
    std::fflush(f);
}

// A mine's height from a G line, until a mine stands at that slot and cell.
struct MineHeight {
    int planet, slot, x, y;
    uint32_t z;
};

static void apply_mine_heights(ig2::Game& game, std::vector<MineHeight>& hs)
{
    std::erase_if(hs, [&](const MineHeight& h) {
        if (h.planet < 1 || static_cast<std::size_t>(h.planet) > game.ground_units.size())
            return true;
        ig2::GroundUnit* u = ig2::grwar_unit(game, h.planet, h.slot);
        if (!u || !(u->get<uint32_t>(0x188) & 0x20000) || u->get<int32_t>(0x1a0) != h.x || u->get<int32_t>(0x1a4) != h.y)
            return false;
        u->set<uint32_t>(0x1dc, h.z);
        return true;
    });
}

// Where the colony screen put a ground group (U lines, or IG2_UNITS's `U tick ...`):
// the height under the screen's terrain, which shots aim at. Taken when the port's
// group stands at the same x, y; else dropped.
struct UnitPlace {
    int planet, slot;
    uint32_t x, y, z;
    std::optional<uint32_t> speed; // +0x150, from the slope the screen stood it on
};

static UnitPlace parse_unit_place(const char* s)
{
    UnitPlace u{};
    unsigned long v[4] = {};
    const int n = std::sscanf(s, "%d %d %lx %lx %lx %lx", &u.planet, &u.slot, &v[0], &v[1], &v[2], &v[3]);
    const auto swap = [](unsigned long w) {
        const uint32_t a = static_cast<uint32_t>(w);
        return (a >> 24) | ((a >> 8) & 0xff00u) | ((a << 8) & 0xff0000u) | (a << 24); // bytes
    };
    u.x = swap(v[0]);
    u.y = swap(v[1]);
    u.z = swap(v[2]);
    if (n == 6)
        u.speed = swap(v[3]);
    return u;
}

static void apply_unit_places(ig2::Game& game, std::vector<UnitPlace>& us)
{
    for (const UnitPlace& h : us) {
        if (h.planet < 1 || static_cast<std::size_t>(h.planet) > game.ground_units.size())
            continue;
        ig2::GroundUnit* u = ig2::grwar_unit(game, h.planet, h.slot);
        if (u && !(u->get<uint32_t>(0x188) & 0x20000) && u->get<uint32_t>(0x1d4) == h.x && u->get<uint32_t>(0x1d8) == h.y) {
            u->set<uint32_t>(0x1dc, h.z);
            if (h.speed)
                u->set<uint32_t>(0x150, *h.speed);
        }
    }
    us.clear();
}

// IG2_SAVED=PREFIX: at each snapshot tick T with a PREFIX<T>.blocks (the original's
// save written just before that snapshot, IG2REC_STATE), what the port keeps on the
// heap against what that save holds, loaded into a second game: every empire's unit
// designs (count and designs 1..count), the fleets and fleet units (1..count), each
// planet's building records (1..used), the story lists (missions, history, pending,
// viewed), the info lines shown, the notice board and the fleet waypoints. Prints a
// line per snapshot (and the first difference of each kind); returns the number of
// differences, -1 without the file.
static int compare_saved(ig2::Game& game, const std::string& prefix, int tick, const char* game_dir)
{
    const std::string at = prefix + std::to_string(tick);
    std::ifstream bf(at + ".blocks", std::ios::binary), df(at + ".data", std::ios::binary);
    if (!bf || !df)
        return -1;
    std::vector<uint8_t> blocks((std::istreambuf_iterator<char>(bf)), {});
    const std::vector<uint8_t> data((std::istreambuf_iterator<char>(df)), {});
    auto want = std::make_unique<ig2::Game>();
    want->open_game_dir(game_dir);
    ig2::load_recorded_state(*want, std::move(blocks), data, 0x694000, {});
    std::printf("snapshot at tick %d: against the original's save %s.blocks\n", tick, at.c_str());
    auto& m = game.mem;
    auto& wm = want->mem;
    int total = 0;
    const auto kind = [&](const char* what, int bad, int of) {
        std::printf("  %s: %d of %d differ\n", what, bad, of);
        total += bad;
    };
    const auto first = [](int& bad, const std::string& what) {
        if (bad++ == 0)
            std::printf("    first: %s\n", what.c_str());
    };
    int bad = 0, of = 0;
    for (int e = 1; e <= 18; e++) {
        const uint32_t ca = 0x9828f0 + static_cast<uint32_t>(e) * 4; // g_EmpireNumUnitDesigns
        const int n = m.at<int32_t>(ca), wn = wm.at<int32_t>(ca);
        if (n != wn)
            first(bad, "empire " + std::to_string(e) + "'s count: port " + std::to_string(n) + ", original " + std::to_string(wn));
        for (int d = 1; d <= std::min(n, wn); d++, of++)
            for (int k = 0; k < 0x84; k++)
                if (game.design(e, d)[k] != want->design(e, d)[k]) {
                    first(bad, "design " + std::to_string(d) + " of empire " + std::to_string(e) + " at +" + std::to_string(k));
                    break;
                }
    }
    kind("unit designs", bad, of);
    const auto records = [&](const char* what, uint32_t count_at, auto get, std::size_t len) {
        int bad = 0;
        const int n = m.at<int32_t>(count_at), wn = wm.at<int32_t>(count_at);
        if (n != wn)
            first(bad, std::string("count: port ") + std::to_string(n) + ", original " + std::to_string(wn));
        for (int i = 1; i <= std::min(n, wn); i++)
            if (std::memcmp(get(game, i), get(*want, i), len) != 0)
                first(bad, std::string(what) + " " + std::to_string(i));
        kind(what, bad, std::min(n, wn));
    };
    records("fleets", 0x993a58, [](ig2::Game& g, int i) { return g.fleet(i); }, 0x80);
    records("fleet units", 0x990004, [](ig2::Game& g, int i) { return g.fleet_unit(i); }, 6);
    bad = 0, of = 0;
    for (int p = 1; p <= 200; p++) {
        const uint32_t ua = 0x99e2d0 + static_cast<uint32_t>(p) * 4; // g_Planet_BuildingSlotsUsed
        const int n = m.at<int32_t>(ua), wn = wm.at<int32_t>(ua);
        if (n != wn)
            first(bad, "planet " + std::to_string(p) + "'s count: port " + std::to_string(n) + ", original " + std::to_string(wn));
        const auto& pb = game.buildings.at(static_cast<std::size_t>(p));
        const auto& wb = want->buildings.at(static_cast<std::size_t>(p));
        for (int i = 1; i <= std::min(n, wn); i++, of++) {
            const std::size_t k = static_cast<std::size_t>(i);
            if (k >= pb.size() || k >= wb.size() || pb[k].raw != wb[k].raw) {
                std::string what = "planet " + std::to_string(p) + " building " + std::to_string(i);
                if (k < pb.size())
                    what += " (type " + std::to_string(pb[k].raw[0]) + ", owner " + std::to_string(pb[k].raw[1]) + ")";
                if (k < pb.size() && k < wb.size())
                    for (std::size_t j = 0; j < 0x20; j++)
                        if (pb[k].raw[j] != wb[k].raw[j]) {
                            char t[48];
                            std::snprintf(t, sizeof t, " +0x%zx port %02x original %02x", j, pb[k].raw[j], wb[k].raw[j]);
                            what += t;
                        }
                if (std::getenv("IG2_SAVED_ALL") && bad > 0)
                    std::printf("    %s\n", what.c_str());
                first(bad, what);
            }
        }
    }
    kind("building records", bad, of);
    bad = 0;
    for (int i = 0; i < 256; i++)
        if (game.story_lists.missions[static_cast<std::size_t>(i)] != want->story_lists.missions[static_cast<std::size_t>(i)])
            first(bad, "missions of id & 0xff = " + std::to_string(i));
    kind("mission lists", bad, 256);
    const auto list = [&](const char* what, const auto& a, const auto& b) {
        int bad = 0;
        if (a != b)
            first(bad, std::string(what) + ": port " + std::to_string(a.size()) + " entries, original " + std::to_string(b.size()));
        kind(what, bad, 1);
    };
    list("story history", game.story_lists.history, want->story_lists.history);
    list("pending stories", game.story_lists.pending, want->story_lists.pending);
    list("viewed messages", game.story_lists.viewed, want->story_lists.viewed);
    bad = 0;
    if (game.game_info_active.size() != want->game_info_active.size())
        first(bad, "info lines: port " + std::to_string(game.game_info_active.size()) + ", original " +
                       std::to_string(want->game_info_active.size()));
    else
        for (std::size_t i = 0; i < game.game_info_active.size(); i++) {
            const auto& x = game.game_info_active[i];
            const auto& y = want->game_info_active[i];
            if (x.id != y.id || x.text != y.text || x.value != y.value)
                first(bad, "info line " + std::to_string(i));
        }
    kind("info lines", bad, 1);
    list("notice board", game.notice_lines, want->notice_lines);
    bad = 0;
    {
        const int n = m.at<int32_t>(0x9930cc), wn = wm.at<int32_t>(0x9930cc); // g_FleetWaypointCount
        if (n != wn)
            first(bad, "count: port " + std::to_string(n) + ", original " + std::to_string(wn));
        for (int i = 0; i <= std::min(n, wn) && wn > 0; i++)
            if (game.fleet_waypoints.at(static_cast<std::size_t>(i)) != want->fleet_waypoints.at(static_cast<std::size_t>(i)))
                first(bad, "waypoint " + std::to_string(i));
        kind("fleet waypoints", bad, std::min(n, wn));
    }
    return total;
}

static int run_ticks(ig2::Game& game, const char* path, uint32_t base, const char* game_dir)
{
    struct RecDraw {
        int phase, kind, stream, lo, hi;
        uint32_t state, caller;
        int line;
    };
    std::FILE* f = std::fopen(path, "r");
    if (!f) {
        std::perror(path);
        return 2;
    }
    const bool keep = std::getenv("IG2_TICKS_KEEP") != nullptr;
    // IG2_BATTLE_DUMP=FILE[:FROM:TO]: at each T line in the range, the current space
    // battle's record, objects and shot lists as the recorder's IG2REC_BATTLE_* writes
    // them (tools/battle_diff.py compares the two)
    std::FILE* battle_dump = nullptr;
    int battle_from = 0, battle_to = 1 << 30;
    if (const char* bd = std::getenv("IG2_BATTLE_DUMP")) {
        std::string path = bd;
        if (const auto c = path.find(':'); c != std::string::npos) {
            std::sscanf(path.c_str() + c + 1, "%d:%d", &battle_from, &battle_to);
            path.resize(c);
        }
        battle_dump = std::fopen(path.c_str(), "wb");
    }
    const char* dump_dir = std::getenv("IG2_TICKS_DUMP");
    auto& m = game.mem;
    std::vector<RecDraw> pending;
    std::vector<ig2::RandomTable::Step> log;
    char line[65536]; // P lines carry a step's commands (2,411 characters in freegame)
    std::vector<MineHeight> mine_heights;
    std::vector<UnitPlace> unit_after; // IG2_UNITDIFF: the U lines to compare after the step
    // IG2_UNITS=FILE: `U tick planet slot x y z` lines (ig2rec.py unit-heights), for
    // vectors made before tick-vectors wrote U lines
    std::vector<UnitPlace> unit_places;
    std::vector<std::pair<int, UnitPlace>> unit_file;
    std::size_t unit_file_at = 0;
    if (const char* uf = std::getenv("IG2_UNITS")) {
        if (FILE* f = std::fopen(uf, "r")) {
            char buf[256];
            int pos = 0, t = 0;
            while (std::fgets(buf, sizeof buf, f))
                if (buf[0] == 'U' && std::sscanf(buf, "U %d %n", &t, &pos) == 1)
                    unit_file.emplace_back(t, parse_unit_place(buf + pos));
            std::fclose(f);
        }
    }
    int sim = 0, bad_ticks = 0;
    std::vector<std::string> missing_seen;
    bool stepped = false;
    int colony_kept_view = -1; // g_CurrentViewMode before a ground battle's colony screen
    // An autoplay recording (ig2rec.c autoplay_start, demo mode with IG2REC_AUTOPLAY):
    // the recorder hands empire 1 to the computer after the set-up and clears
    // g_DemoMode once the starmap is set up (taken as the first simulation tick).
    bool autoplay = m.at<uint8_t>(0x99c68e) != 0;
    if (autoplay) {
        std::printf("autoplay recording: empire 1 played by the computer\n");
        m.at<uint8_t>(0x992d35) = 2;
        // IG2_AUTOPLAY_WAR=1 for a recording made with IG2REC_WAR: every pair of major
        // empires starts at war (the recording's summary notes it)
        if (const char* w = std::getenv("IG2_AUTOPLAY_WAR"); w && std::atoi(w)) {
            const int n = m.at<int32_t>(0x6d2cf8);
            for (int a = 1; a <= n; a++)
                for (int b = 1; b <= n; b++)
                    if (a != b) {
                        m.at<uint8_t>(0x9fc175 + static_cast<uint32_t>(a * 19 + b) * 0x26) = 1;
                        if (std::atoi(w) >= 2)
                            m.at<uint8_t>(0x96e78c + static_cast<uint32_t>(a * 19 + b)) = 1; // met
                    }
            // IG2_AUTOPLAY_WAR=2: a later IG2REC_WAR recording, whose empires have also met and know every planet
            if (std::atoi(w) >= 2)
                for (int p = 1; p <= m.at<int32_t>(0x6d2cf4); p++)
                    for (int a = 1; a <= n; a++)
                        m.at<int16_t>(0x96f520 + static_cast<uint32_t>(p) * 0x188 + 0xd8 + static_cast<uint32_t>(a) * 2) = 1;
            std::printf("autoplay: every pair of major empires starts at war\n");
        }
        if (m.at<int32_t>(0x993a58) == 0)
            std::printf("autoplay with no fleets: fleet slot 1 not marked (not ported)\n");
    }
    // IG2_AUTOSAVE_DIR=dir: the half-year autosaves are written there (save24.ig2save)
    if (const char* d = std::getenv("IG2_AUTOSAVE_DIR"))
        game.save_dir = d;
    int last_tick = 0;
    std::optional<uint32_t> last_frame_rand;
    ig2::StepCommands step_commands; // the P lines since the last T line
    std::optional<uint32_t> tone_saved; // stream 9 while GetDiplomaticRelationship draws
    ig2::PodDraws pod_draws; // the landing pods' drop heights rolled by the frames since the last W line
    int frames_since_w = 0;  // the screen frames run before the W line (at a landing click)
    // The commands of a step run in Net_AdvanceStep, at the end of the main loop's pass
    // that ran the previous step: before the screen frames of this step's window (a
    // move order to a group whose pod lands in those frames is refused: +0x278 bit 8).
    // They are applied at the first line that runs frames, else at the T line.
    bool commands_done = false;
    const auto run_commands = [&] {
        if (!stepped || commands_done)
            return;
        commands_done = true;
        log.clear(); // their draws are the step's first
        auto* was = game.rng.log;
        game.rng.log = &log;
        game.missing.clear();
        ig2::net_step_commands(game, step_commands);
        game.rng.log = was;
        for (const auto& w : game.missing)
            if (std::find(missing_seen.begin(), missing_seen.end(), w) == missing_seen.end()) {
                missing_seen.push_back(w);
                std::printf("tick %d: not ported: %s\n", last_tick, w.c_str());
            }
    };
    // stream 6 at the first screen-frame draw of AddShipToSpaceBattle (a formation
    // picked in a battle's formation phase redeploys the player's ships): the W line of
    // the pick comes after those draws, and the port's redeploy makes them again
    std::optional<uint32_t> redeploy_from;
    // story message answers seen in W lines: (record, its answer count before them)
    std::vector<std::pair<int, int32_t>> answers_pending;
    int screen_event = 0; // a story event the starmap raised without a command (W lines): 0x11, 0x12 or 0x19
    std::vector<RecDraw> story_draws; // the story code's draws between ticks
    // the spy screen's draws before it sends the player's 0x4a (fate, empire, slot) for
    // a caught spy (ProcessSpyUIAction, spy.cpp 0x30b and 0x310; the recording has no
    // draw for them): turned (2) or interrogated (3) after GetRandom(0, 1, loyalty + 3)
    // < 6 of a spy who is no double agent; else a second draw made it 5 or 6. The
    // command's P line follows the T line of the tick whose frames drew, so the T line
    // looks ahead for it.
    // (a recording that logged them has their D lines before the T line: none made then)
    bool spy_ui_drawn = false;
    const auto spy_screen_draws = [&](const char* pline) {
        int step = 0, sender = 0, pos = 0;
        std::sscanf(pline, "P %d %d %n", &step, &sender, &pos);
        std::vector<uint8_t> d;
        for (const char* q = pline + pos; q[0] && q[1] && q[0] != '\n'; q += 2) {
            unsigned v = 0;
            std::sscanf(q, "%2x", &v);
            d.push_back(static_cast<uint8_t>(v));
        }
        const auto u16 = [&](std::size_t at) { return static_cast<int>(d[at] | d[at + 1] << 8); };
        for (std::size_t at = 0; at + 4 <= d.size();) {
            const int type = u16(at), from = u16(at + 2);
            at += 4;
            if (type == 0)
                break;
            std::vector<int32_t> args;
            while (at + 2 <= d.size()) {
                const int size = u16(at);
                at += 2;
                if (size == 0)
                    break;
                int32_t v = 0;
                if (size == 4 && at + 4 <= d.size())
                    std::memcpy(&v, &d[at], 4);
                args.push_back(v);
                at += static_cast<std::size_t>(size);
            }
            if (type == 0x4a && from == m.at<int32_t>(0x6d2c68) && args.size() == 3 && args[0] >= 2 &&
                args[0] != 4) { // g_Player_EmpireID
                const uint32_t r = 0x993f30 + static_cast<uint32_t>(args[2] + args[1] * 13) * 0x4c; // g_Spy_State
                auto* was = game.rng.log;
                game.rng.log = nullptr;
                game.rng.draw(0, 1, m.at<uint8_t>(r + 0x34) + 3); // g_Spy_Loyalty
                if (args[0] >= 5)
                    game.rng.draw(0, 1, 2);
                game.rng.log = was;
            }
        }
    };
    while (std::fgets(line, sizeof line, f)) {
        if (g_ticks_from) {
            if (line[0] == 'T' && std::atoi(line + 2) == g_ticks_from) {
                std::printf("starting after tick %d\n", g_ticks_from);
                last_tick = g_ticks_from;
                g_ticks_from = 0;
                stepped = true;
            }
            continue;
        }
        if (line[0] != 'W' && line[0] != 'D' && !story_draws.empty() && answers_pending.empty() && screen_event == 0) {
            // no answer: the draws were the screen's own story calls; stepped as recorded,
            // unless the port has made them already (a message read)
            for (const RecDraw& d : story_draws) {
                if (game.rng.state(d.stream) == d.state)
                    game.rng.step_stream(d.stream);
            }
            story_draws.clear();
        }
        if (line[0] != 'W' && line[0] != 'D' && (!answers_pending.empty() || screen_event != 0)) {
            // the streams as before the held draws
            std::vector<std::pair<int, uint32_t>> after;
            for (const RecDraw& d : story_draws) {
                bool first = true;
                for (const auto& a : after)
                    first = first && a.first != d.stream;
                if (first && game.rng.state(d.stream) != d.state) {
                    std::printf("tick after %d steps: a story draw (caller %x, line %d) finds stream %d at %08x, the port has %08x\n",
                                sim, d.caller, d.line, d.stream, d.state, game.rng.state(d.stream));
                    if (!keep)
                        return 1;
                    game.rng.set_state(d.stream, d.state);
                }
                uint32_t st = d.state;
                st = ig2::RandomTable::step(st);
                bool found = false;
                for (auto& a : after)
                    if (a.first == d.stream) {
                        a.second = st;
                        found = true;
                    }
                if (!found)
                    after.push_back({d.stream, st});
            }
            // MessagesUI_ChooseAnswer: Story_OnMessageAnswered(the message, the answer) for
            // each answer added
            const auto list = std::move(answers_pending);
            answers_pending.clear();
            for (const auto& [i, before] : list) {
                const uint32_t rec = 0x9f3d28 + static_cast<uint32_t>(i) * 0x54;
                for (int32_t k = before; k < m.at<int32_t>(rec) && k < 20; k++) {
                    try {
                        ig2::story_on_message_answered(game, m.at<int32_t>(0x9dd468 + static_cast<uint32_t>(i) * 0x88),
                                                       m.at<int32_t>(rec + 4 + static_cast<uint32_t>(k) * 4));
                    } catch (const std::exception& e) {
                        std::printf("tick %d (after %d steps): %s\n", last_tick, sim, e.what());
                        if (!keep)
                            return 1;
                    }
                }
            }
            if (const int type = std::exchange(screen_event, 0)) {
                // Story_TriggerSpecialEvent: 0x19 (the fleet, the design), 0x12 (the planet
                // the giga-bomb goes to), 0x11 (the fleet, whose first unit of design 0x1c
                // the screen then removes)
                const int data = m.at<int32_t>(0xba4234);
                try {
                    ig2::story_trigger_special(game, type, data, m.at<int32_t>(0xba4238));
                    for (int u = 1; type == 0x11 && u <= m.at<int32_t>(0x990004); u++) { // g_FleetUnitCount
                        int16_t fleet = 0, design = 0;
                        std::memcpy(&fleet, game.fleet_unit(u), 2);
                        std::memcpy(&design, game.fleet_unit(u) + 2, 2);
                        if (fleet == data && design == 0x1c) {
                            ig2::fleet_remove_unit(game, u);
                            break;
                        }
                    }
                } catch (const std::exception& e) {
                    std::printf("tick %d (after %d steps): %s\n", last_tick, sim, e.what());
                    if (!keep)
                        return 1;
                }
            }
            for (const auto& [stream, st] : after)
                if (game.rng.state(stream) != st) {
                    std::printf("tick after %d steps: the answers leave stream %d at %08x, the original's %08x (%zu story draws)\n",
                                sim, stream, game.rng.state(stream), st, story_draws.size());
                    if (!keep)
                        return 1;
                    game.rng.set_state(stream, st);
                }
            story_draws.clear();
        }
        if (line[0] == 'P') {
            // a machine's commands for the next commands step: type:2 empire:2 (size:2 data)* 0:2, ...
            int step = 0, sender = 0, pos = 0;
            std::sscanf(line, "P %d %d %n", &step, &sender, &pos);
            std::vector<uint8_t> d;
            for (const char* q = line + pos; q[0] && q[1] && q[0] != '\n'; q += 2) {
                unsigned v = 0;
                std::sscanf(q, "%2x", &v);
                d.push_back(static_cast<uint8_t>(v));
            }
            if (!step_commands.add(d.data(), d.size()))
                std::printf("tick %d: the commands of step %d (sender %d) do not parse\n", last_tick, step, sender);
            continue;
        }
        if (line[0] == 'L') {
            run_commands();
            // the colony screen's landing click (tick-vectors, from the recorder's notes):
            // 0 a left click (one waiting unit), 1 a right click (the waiting units), 2 a
            // right click with every unit
            int kind = 0, planet = 0, x = 0, y = 0, empire = 0, before = -1;
            std::sscanf(line, "L %d %d %d %d %d %d", &kind, &planet, &x, &y, &empire, &before);
            // the click came after `before` of the tick's screen frames: they move the
            // pods first (the frame counter as the last W line left it, plus those)
            for (; before > 0 && frames_since_w < before; frames_since_w++)
                ig2::grwar_screen_frame(game, pod_draws);
            if (kind == 0)
                ig2::grwar_land_unit(game, planet, x, y, empire);
            else
                ig2::grwar_land_troops(game, planet, x, y, empire, kind == 2);
            continue;
        }
        if (line[0] == 'U') {
            unit_places.push_back(parse_unit_place(line + 2));
            continue;
        }
        if (line[0] == 'G') {
            // a mine's height (+0x1dc): the colony screen writes it, shots aim at it.
            // Kept until a mine stands at that slot and cell (it may be laid in the step).
            MineHeight h{};
            unsigned long z = 0;
            std::sscanf(line, "G %d %d %d %d %lx", &h.planet, &h.slot, &h.x, &h.y, &z);
            const uint32_t v = static_cast<uint32_t>(z);
            h.z = static_cast<uint32_t>((v >> 24) | ((v >> 8) & 0xff00u) | ((v << 8) & 0xff0000u) | (v << 24)); // bytes
            mine_heights.push_back(h);
            apply_mine_heights(game, mine_heights);
            continue;
        }
        if (line[0] == 'Z') {
            // a building's height (+0x14 of its record): the colony screen writes it
            // (GetTerrainHeight under the building's model), shots aim at it
            int planet = 0, slot = 0, pos = 0;
            std::sscanf(line, "Z %d %d %n", &planet, &slot, &pos);
            uint8_t z[4] = {};
            for (int k = 0; k < 4; k++) {
                unsigned v = 0;
                std::sscanf(line + pos + 2 * k, "%2x", &v);
                z[k] = static_cast<uint8_t>(v);
            }
            if (planet >= 0 && static_cast<std::size_t>(planet) < game.buildings.size() && slot >= 0 &&
                static_cast<std::size_t>(slot) < game.buildings[static_cast<std::size_t>(planet)].size())
                std::memcpy(game.buildings[static_cast<std::size_t>(planet)][static_cast<std::size_t>(slot)].raw.data() + 0x14, z, 4);
            continue;
        }
        if (line[0] == 'F') {
            // `F slot tick`: the game wrote a save. Slot 24 is the half-year autosave,
            // which the port's step makes itself; another slot is the player's, from
            // the save screen between steps.
            int slot = 0;
            std::sscanf(line, "F %d", &slot);
            if (slot != 24)
                ig2::game_save_effects(game);
            continue;
        }
        if (line[0] == 'S') {
            // a ground battle's read past a list (tick-vectors): GrWar_FindEnemyInRange's
            // (site 2: index the enemy, x the value, y the reader's member count)
            int site = 0, ok = 0;
            long long index = 0, x = 0, y = 0;
            std::sscanf(line, "S %d %d %lld %lld %lld", &site, &ok, &index, &x, &y);
            if (site == 2) {
                game.stray_members_known = true;
                game.stray_members.push_back({static_cast<int32_t>(index), static_cast<int32_t>(static_cast<uint32_t>(x)),
                                              static_cast<int32_t>(y)});
            }
            continue;
        }
        if (line[0] == 'W') {
            run_commands(); // the screens write after Net_AdvanceStep
            // the screens' writes since the last tick to values the step reads
            // (tick-vectors CHECKER_SCREEN_RANGES): the planet on screen, the starmap
            // view mode, the diplomatic event records, the battle options
            unsigned long a = 0;
            int pos = 0;
            std::sscanf(line, "W %lx %n", &a, &pos);
            uint32_t at = static_cast<uint32_t>(a);
            if (at == 0x830440 && std::strlen(line + pos) >= 8) {
                // g_GameTime_Frames: the screen frames since the last tick, each one's
                // part the simulation reads (the landing pods)
                uint32_t bits = 0;
                for (int k = 0; k < 4; k++) {
                    unsigned v = 0;
                    std::sscanf(line + pos + 2 * k, "%2x", &v);
                    bits |= static_cast<uint32_t>(v) << (8 * k);
                }
                float want = 0;
                std::memcpy(&want, &bits, 4);
                int frames = 0;
                while (m.at<float>(0x830440) < want && frames++ < 100000)
                    try {
                        ig2::grwar_screen_frame(game, pod_draws);
                    } catch (const std::logic_error& e) {
                        std::printf("tick %d (after %d steps), a screen frame: %s\n", last_tick, sim, e.what());
                        return 1;
                    }
                frames_since_w = 0;
                if (m.at<float>(0x830440) != want)
                    std::printf("tick %d: the screen frame counter is %g, the port's %g\n", last_tick, want,
                                m.at<float>(0x830440));
                if (!pod_draws.resets.empty()) {
                    std::printf("tick %d: %zu landing pod draws left over\n", last_tick, pod_draws.resets.size());
                    if (!keep)
                        return 1;
                    pod_draws.resets.clear();
                }
                if (!pod_draws.pickups.empty()) {
                    std::printf("tick %d: %zu pickup draws left over\n", last_tick, pod_draws.pickups.size());
                    if (!keep)
                        return 1;
                    pod_draws.pickups.clear();
                }
            }
            const uint32_t from = at;
            // the battle screen cleared a record's once flag (+0x2de8): its
            // SpaceBattle_UpdateStatus ran the crew levels (fleet units, on the heap)
            if (from >= 0xa9e6c8 && (from - 0xa9e6c8) % 0x2dec == 0x2de8 && (from - 0xa9e6c8) / 0x2dec < 10 &&
                line[pos] == '0' && line[pos + 1] == '0' && m.at<uint8_t>(from)) {
                try {
                    ig2::space_battle_update_status(game, from - 0x2de8);
                } catch (const std::exception& e) {
                    std::printf("tick %d (after %d steps): %s\n", last_tick, sim, e.what());
                    if (!keep)
                        return 1;
                }
            }
            // the transfer window closed (g_Transfer_Open to 0): Transfer_Close deletes
            // the player's empty side, on the heap
            if (from == 0x96f4f0 && line[pos] == '0' && line[pos + 1] == '0' && m.at<uint8_t>(from))
                ig2::transfer_close(game);
            // a story message read on the messages screen: its +5 (viewed) goes to 1
            // (tick-vectors writes +4..+5 of the 100 records)
            const bool story_msg = from >= 0x9dd46c && from < 0x9dd46c + 100 * 0x88 && (from - 0x9dd46c) % 0x88 < 2;
            const uint32_t story_rec = story_msg ? 0x9dd468 + (from - 0x9dd46c) / 0x88 * 0x88 : 0;
            const uint8_t was_viewed = story_msg ? m.at<uint8_t>(story_rec + 5) : 1;
            // an answer picked: the record's answer count (g_StoryMsg_AnswerCount, 0x54
            // each) goes up; the answers follow it, and may come in a later W line of the
            // same gap, so the call waits for the next line that is not a W line
            if (from >= 0x9f3d28 && from < 0x9f3d28 + 100 * 0x54 && (from - 0x9f3d28) % 0x54 == 0) {
                const int i = static_cast<int>((from - 0x9f3d28) / 0x54);
                if (std::none_of(answers_pending.begin(), answers_pending.end(), [&](const auto& a) { return a.first == i; }))
                    answers_pending.push_back({i, m.at<int32_t>(from)});
            }
            for (const char* q = line + pos; q[0] && q[1] && q[0] != '\n'; q += 2, at++) {
                unsigned v = 0;
                std::sscanf(q, "%2x", &v);
                m.at<uint8_t>(at) = static_cast<uint8_t>(v);
            }
            // a story event the starmap raised (a hired ship dismissed in the fleet panel, the
            // giga-bomb sent to a planet): its record written (g_StorySpecial_Type, _Data1
            // and _Data2), run at the next line that is not a W
            if ((from >= 0xba33f8 && from < 0xba33fc) || (from >= 0xba4234 && from < 0xba423c)) {
                const int type = m.at<int32_t>(0xba33f8);
                screen_event = type == 0x11 || type == 0x12 || type == 0x19 ? type : 0;
            }
            if (story_msg && !was_viewed && m.at<uint8_t>(story_rec + 5)) {
                try {
                    ig2::story_on_message_viewed(game, m.at<int32_t>(story_rec)); // Story_OnMessageViewed
                } catch (const std::exception& e) {
                    std::printf("tick %d (after %d steps): %s\n", last_tick, sim, e.what());
                    if (!keep)
                        return 1;
                }
            }
            // the formation the player picked (battle +0x2dd8): the battle screen's tick
            // (SpaceBattleUI_Tick, 0x581a40) applies it in the same frame
            // (the record the address is in: g_SpaceBattleDataArray, 10 of 0x2dec bytes)
            const uint32_t battle = from - 0x2dd8;
            if (from >= 0xa9e6c8 + 0x2dd8 && (battle - 0xa9e6c8) % 0x2dec == 0 && (battle - 0xa9e6c8) / 0x2dec < 10 &&
                m.at<int32_t>(battle + 0x2dd8) != m.at<int32_t>(battle + 0x2ddc)) {
                char name[32];
                std::snprintf(name, sizeof name, "felallas%d", m.at<int32_t>(battle + 0x2dd8) + 1);
                const uint32_t after = game.rng.state(6);
                if (redeploy_from)
                    game.rng.set_state(6, *redeploy_from);
                ig2::space_battle_apply_formation(game, battle, name);
                m.at<int32_t>(battle + 0x2ddc) = m.at<int32_t>(battle + 0x2dd8);
                if (game.rng.state(6) != after) {
                    std::printf("tick %d: the %s redeploy leaves stream 6 at %08x, the original's %08x\n", last_tick, name,
                                game.rng.state(6), after);
                    if (!keep)
                        return 1;
                    game.rng.set_state(6, after);
                }
                redeploy_from.reset();
            }
            continue;
        }
        // GetDiplomaticRelationship (0x47d9c0..0x47dc0f) saves stream 9 and puts it
        // back on return: the diplomacy screen's tone draws leave no trace
        const auto in_tone = [](const char* l) {
            unsigned long c = 0;
            int ph = 0, k = 0, st = 0, lo = 0, hi = 0;
            unsigned long s0 = 0;
            return l[0] == 'D' && std::sscanf(l, "D %d %d %d %d %d %lx %lx", &ph, &k, &st, &lo, &hi, &s0, &c) == 7 &&
                   st == 9 && c >= 0x47d9c0 && c < 0x47dc10;
        };
        if (tone_saved && !in_tone(line)) {
            game.rng.set_state(9, *tone_saved);
            tone_saved.reset();
        } else if (!tone_saved && in_tone(line))
            tone_saved = game.rng.state(9);
        if (line[0] == 'D') {
            RecDraw d{};
            unsigned long st = 0, caller = 0;
            std::sscanf(line, "D %d %d %d %d %d %lx %lx %d", &d.phase, &d.kind, &d.stream, &d.lo, &d.hi, &st, &caller,
                        &d.line);
            d.state = static_cast<uint32_t>(st);
            d.caller = static_cast<uint32_t>(caller);
            if (d.caller == 0x595154 || d.caller == 0x5951b9) // the spy screen's own (below), recorded
                spy_ui_drawn = true;
            if (d.phase == 2 || d.phase == 3) { // the simulation step's and the commands step's: the port makes them
                pending.push_back(d);
            } else if ((d.phase == 0 || d.phase == 1) && game.screen_view == 0xb && d.caller >= 0x5d0000 && d.caller < 0x650000) {
                // the story code's draws as the battle screen closes (SpaceBattle_LeaveView
                // runs UpdateStoryState): the port leaves the view at the step (below)
                pending.push_back(d);
            } else if ((d.phase == 0 || d.phase == 1) && d.caller >= 0x5d0000 && d.caller < 0x650000) {
                // the story code's draws on a screen (a message answered, or read in a
                // screen frame: story 820's placement at campaign2's tick 44,037): held
                // until the answers have run (below), the port makes them then
                story_draws.push_back(d);
            } else {
                // a landing pod back in orbit rolls its next drop height (GetRandom(0,
                // 0, 499) in GrWar_UpdateGroupArrival): the port's frames take it at the W line
                if (d.stream == 0 && d.caller == 0x4329d0) {
                    const uint32_t v = ig2::RandomTable::step(d.state);
                    pod_draws.resets.push_back(static_cast<int>(((v >> 16) & 0x7fff) % 500));
                }
                // a retreating group's pickup rolls GetRandom(2, 0, 19) (an explosion under 6)
                if (d.stream == 2 && d.caller == 0x431af4) {
                    const uint32_t v = ig2::RandomTable::step(d.state);
                    pod_draws.pickups.push_back(static_cast<int>(((v >> 16) & 0x7fff) % 20));
                }
                // stream 12 is the colony screen's scenery (UpdateColonyVisuals resets and
                // restores it); the simulation never reads it: followed, not checked
                if (d.stream == 12)
                    game.rng.set_state(12, d.state);
                if (d.phase == 1 && d.stream == 6 && (d.caller == 0x573773 || d.caller == 0x5776a4) && !redeploy_from)
                    redeploy_from = d.state;
                if (game.rng.state(d.stream) != d.state) {
                    std::printf("tick after %d steps: a %s draw (caller %x) finds stream %d at %08x, the port has %08x\n",
                                sim, d.phase == 1 ? "screen frame" : "other", d.caller, d.stream, d.state,
                                game.rng.state(d.stream));
                    if (!keep)
                        return 1;
                    game.rng.set_state(d.stream, d.state);
                }
                game.rng.step_stream(d.stream);
            }
        } else if (line[0] == 'C') {
            unsigned long st = 0;
            std::sscanf(line, "C %lx", &st);
            // IG2_DBG_CRT: the rand() calls the port made since the last C line against
            // the recording's (screen frames included there)
            if (std::getenv("IG2_DBG_CRT")) {
                static uint32_t prev_c = 0;
                const auto dist = [](uint32_t a, uint32_t b) {
                    for (int i = 0; i < 20000; i++, a = a * 214013u + 2531011u)
                        if (a == b)
                            return i;
                    return -1;
                };
                // the first frame's state (after the C state) is the one the step left
                unsigned long f0 = st;
                int pos0 = 0;
                std::sscanf(line, "C %*x%n", &pos0);
                const bool frames = std::sscanf(line + pos0, " %lx", &f0) == 1;
                const int want = dist(prev_c, static_cast<uint32_t>(frames ? f0 : st)), got = dist(prev_c, game.crt.state());
                if (want != got)
                    std::fprintf(stderr, "CRT tick %d view %d: recorded %d port %d\n", last_tick, game.screen_view, want, got);
                prev_c = static_cast<uint32_t>(st);
            }
            game.crt.set_state(static_cast<uint32_t>(st)); // the screen frames' rand() calls: not the port's
            last_frame_rand.reset(); // the state at the last screen frame before the step
            for (const char* q = std::strchr(line + 2, ' '); q; q = std::strchr(q + 1, ' ')) {
                unsigned long f = 0;
                if (std::sscanf(q, " %lx", &f) != 1)
                    continue;
                last_frame_rand = static_cast<uint32_t>(f);
                if (game.screen_view == 0xb) { // the battle screen's frame clocks, for its speech
                    if (game.mem.at<uint8_t>(game.mem.at<uint32_t>(0x6f1490) + 0x1f7c))
                        game.mem.at<int32_t>(0xad2578)++; // g_CombatTickCount
                    space_battle_speech_frame(game);
                }
            }
        } else if (line[0] == 'T') {
            apply_mine_heights(game, mine_heights);
            {
                const int t = std::atoi(line + 2);
                for (; unit_file_at < unit_file.size() && unit_file[unit_file_at].first <= t; unit_file_at++)
                    if (unit_file[unit_file_at].first == t)
                        unit_places.push_back(unit_file[unit_file_at].second);
                unit_after = unit_places;
                apply_unit_places(game, unit_places);
            }
            int tick = 0, clock = 0, day = 0, view = 0, speed = 0, paused = 0, sim_ticks = 0;
            int pos = 0;
            std::sscanf(line, "T %d %d %d %d %d %d %d%n", &tick, &clock, &day, &view, &speed, &paused, &sim_ticks, &pos);
            if (!spy_ui_drawn) {
                const long here = std::ftell(f);
                char ahead[sizeof line];
                while (std::fgets(ahead, sizeof ahead, f) && ahead[0] != 'T')
                    if (ahead[0] == 'P')
                        spy_screen_draws(ahead);
                std::fseek(f, here, SEEK_SET);
            }
            spy_ui_drawn = false;
            last_tick = tick;
            // IG2_WATCH_INT=addr,...: each change of those 32-bit ints, with the tick
            if (const char* wi = std::getenv("IG2_WATCH_INT")) {
                static std::map<uint32_t, int32_t> seen;
                for (const char* q = wi; *q;) {
                    char* e = nullptr;
                    const uint32_t a = static_cast<uint32_t>(std::strtoul(q, &e, 16));
                    const int32_t v = m.at<int32_t>(a);
                    if (auto it = seen.find(a); it == seen.end() || it->second != v) {
                        std::printf("  watch %x tick %d: %d\n", a, tick, v);
                        seen[a] = v;
                    }
                    q = *e ? e + 1 : e;
                }
            }
            // IG2_WATCH_DOUBLE=addr,...: each change of those doubles, with the tick
            if (const char* wd = std::getenv("IG2_WATCH_DOUBLE")) {
                static std::map<uint32_t, double> seen;
                for (const char* q = wd; *q;) {
                    char* e = nullptr;
                    const uint32_t a = static_cast<uint32_t>(std::strtoul(q, &e, 16));
                    const double v = m.at<double>(a);
                    if (auto it = seen.find(a); it == seen.end() || it->second != v) {
                        std::printf("  watch %x tick %d: %.6f (%+.6f)\n", a, tick, v, it == seen.end() ? 0.0 : v - it->second);
                        seen[a] = v;
                    }
                    q = *e ? e + 1 : e;
                }
            }
            if (battle_dump && tick >= battle_from && tick <= battle_to)
                write_battle_dump(game, battle_dump, tick);
            uint32_t streams[ig2::RandomTable::kStreams];
            const char* q = line + pos;
            for (auto& x : streams) {
                int n = 0;
                unsigned long v = 0;
                std::sscanf(q, " %lx%n", &v, &n);
                x = static_cast<uint32_t>(v);
                q += n;
            }
            if (!commands_done)
                run_commands(); // (no frames in the window)
            if (!commands_done)
                log.clear();
            game.rng.log = &log;
            commands_done = false;
            step_commands = {};
            stepped = true;
            // The screen showing (the T line's view) is not written to g_CurrentViewMode:
            // with the colony screen open GrWar_Tick runs GrWarAI_Update and
            // GrWar_UpdateProjectiles for the shown planet (not ported), so the port's
            // view stays as the start state left it. Only the paused tick takes it.
            // the battle screen closed (SpaceBattle_LeaveView): an ended battle finishes
            if (game.screen_view == 0xb && view != 0xb) {
                // in the last screen frame, before the step: a landing that starts here
                // (new_ground_unit's drop heights) takes rand() from that frame on
                const uint32_t at_step = game.crt.state();
                if (last_frame_rand)
                    game.crt.set_state(*last_frame_rand);
                ig2::space_battle_leave_view(game);
                game.crt.set_state(at_step);
            }
            // A new screen. The main loop (0x4c1e..) takes a requested view's planet
            // (g_Starmap_TargetPlanetID) as g_CurrentPlanetID. Only then is the planet
            // known here: a colony screen opened that way (a ground battle's) becomes
            // g_CurrentViewMode, so GrWar_Tick plays its battle; one the player opened
            // stays unknown (its GrWar_UpdateProjectiles only charges the planet's strikes
            // and moves nothing without a battle) and the old view is kept.
            if (game.screen_view >= 0 && view != game.screen_view) {
                if (m.at<int32_t>(0x98fd50) > 0 && view == m.at<int32_t>(0x98fd50)) { // g_RequestedViewMode
                    if (m.at<int32_t>(0x96df64) > 0)                                  // g_Starmap_TargetPlanetID
                        m.at<int32_t>(0x982960) = m.at<int32_t>(0x96df64);            // g_CurrentPlanetID
                    m.at<int32_t>(0x96df64) = 0;
                    m.at<int32_t>(0x98fd50) = 0;
                }
                // any colony screen becomes g_CurrentViewMode (the planet on screen comes
                // in the W lines), so GrWar_Tick does its part for the shown planet
                if (view == 3) {
                    if (colony_kept_view < 0)
                        colony_kept_view = m.at<int32_t>(0x99c008);
                    m.at<int32_t>(0x99c008) = 3; // g_CurrentViewMode
                } else if (colony_kept_view >= 0) {
                    m.at<int32_t>(0x99c008) = colony_kept_view;
                    colony_kept_view = -1;
                }
            }
            // g_ViewSwitchPending: the main loop (0x4c2280) sets it on a screen change and
            // clears it on its next pass without one. A start state saved just after a
            // load has it set; left so, the colony screen's blasts and wreck markers
            // (ApplyDamageToUnit, RemoveUnitGroup) would never be made (campaign2, tick
            // 7,048: a stream-0 draw too few)
            if (game.screen_view >= 0 && view == game.screen_view)
                m.at<uint8_t>(0x990a61) = 0;
            game.screen_view = view; // the colony screen's markers; the battle screen's scene
            if (view == 0xb)
                ig2::space_battle_enter_view(game);
            ig2::tick_pass(game);
            // no step (paused, or g_UI_AnimInProgress in single player): the colony
            // screen's recalculation timer (16 unpaused such ticks in the freegame
            // recording count too: the timer ran 4 ahead by tick 12,000 without them)
            if (sim_ticks == m.at<int32_t>(0x993f0c)) {
                ig2::paused_tick(game, view);
                // no step ran, so a new speed is the screen's (e.g. a screen that pauses
                // and slows the game down when it opens)
                if (speed != m.at<int32_t>(0x98ffc4) && !m.at<uint8_t>(0x99c582)) { // g_IsNetworkGame
                    const int setting = speed == 1 ? 1 : speed == 4 ? 2 : speed == 16 ? 3 : 0;
                    if (setting)
                        ig2::set_game_speed(game, setting, false);
                }
            }
            if (sim_ticks != m.at<int32_t>(0x993f0c)) {
                // IG2_BUILDINGS_AT=t1,t2,..: the building lists as the half-year autosave
                // at the start of tick t writes them (planet, used, used * 0x20 bytes)
                if (const char* at = std::getenv("IG2_BUILDINGS_AT"); at && dump_dir)
                    for (const char* q = at; *q;) {
                        char* e = nullptr;
                        if (std::strtol(q, &e, 10) == tick) {
                            std::ofstream bl(std::string(dump_dir) + "/port.bld" + std::to_string(tick), std::ios::binary);
                            for (uint32_t p = 1; p <= 200; p++) {
                                const uint32_t used = m.at<uint32_t>(0x99e2d0 + p * 4); // g_Planet_BuildingSlotsUsed
                                bl.write(reinterpret_cast<const char*>(&p), 4);
                                bl.write(reinterpret_cast<const char*>(&used), 4);
                                for (uint32_t k = 1; k <= used; k++)
                                    bl.write(reinterpret_cast<const char*>(game.buildings.at(p).at(k).raw.data()), 0x20);
                            }
                        }
                        q = *e ? e + 1 : e;
                    }
                // IG2_SAVE_AT=t1,t2,..: before tick t's step the game is saved (IG2_SAVE_DIR,
                // default run/), thrown away, and a new game opened on the game folder
                // loads the save and goes on: the rest of the run checks that a save
                // keeps everything
                if (const char* at = std::getenv("IG2_SAVE_AT"))
                    for (const char* q = at; *q;) {
                        char* e = nullptr;
                        if (std::strtol(q, &e, 10) == tick) {
                            const char* dir = std::getenv("IG2_SAVE_DIR");
                            const std::string file = std::string(dir ? dir : "run") + "/check" + std::to_string(tick) + ".ig2save";
                            ig2::save_game(game, file, "check " + std::to_string(tick));
                            game.~Game();
                            new (&game) ig2::Game(); // the same storage: game and m stay valid
                            game.open_game_dir(game_dir);
                            ig2::load_game(game, file);
                            game.rng.log = &log;
                            if (const char* d = std::getenv("IG2_AUTOSAVE_DIR"))
                                game.save_dir = d;
                            std::printf("tick %d: saved to %s and loaded into a new game\n", tick, file.c_str());
                        }
                        q = *e ? e + 1 : e;
                    }
                // the player's speed buttons (SetGameSpeed from the screen, not a command):
                // the speed the step ran at is how far the clock moved (the T line's speed
                // is the one after the step, which the step itself may have changed)
                int step_speed = clock - m.at<int32_t>(0x993a14); // g_Game_Clock
                // a played battle's steps leave the clock where it is: the speed buttons
                // pressed on its screen show only in the T line's speed (the battle runs
                // g_BattleSpeedMultiplier steps a tick by it)
                // One exception: the step that ends the battle on its screen sets speed 1
                // itself (ResumeNormalGameSpeed), which also cuts its tick's run of steps
                // short; so a change to 1 while the battle's end check comes within this
                // tick's steps (its countdown +0xc50 below the steps a tick, or checked
                // every step, +0x1f80) is left to the step.
                if (step_speed == 0) {
                    step_speed = speed;
                    const uint32_t b = m.at<uint32_t>(0x6f1490); // g_pCurrentSpaceBattleData
                    if (speed == 1 && view == 0xb && m.at<uint8_t>(b + 0x1f7e) && !m.at<uint8_t>(b + 0x2008) &&
                        (m.at<int32_t>(b + 0x1f80) != 0 || m.at<int32_t>(b + 0xc50) < m.at<int32_t>(0x96e434)))
                        step_speed = m.at<int32_t>(0x98ffc4);
                }
                // (0: no day ran, a battle being played or the colony screen of a taken planet)
                if (step_speed != 0 && step_speed != m.at<int32_t>(0x98ffc4) && !m.at<uint8_t>(0x99c582)) { // g_IsNetworkGame
                    const int setting = step_speed == 1 ? 1 : step_speed == 4 ? 2 : step_speed == 16 ? 3 : 0;
                    if (setting == 0) {
                        std::printf("tick %d: the clock moved %d, none of the buttons' speeds\n", tick, step_speed);
                        return 1;
                    }
                    // the battle screen (view 0xb) frees the speed buttons once its
                    // entry glide is done (g_SpaceBattle_SpeedLocked 0, the options lock
                    // back from g_SpaceBattle_SavedScreenLock13); with no screen here, a
                    // speed pressed on it is that moment
                    if (view == 0xb && m.at<int32_t>(0x99c690) != 0) {
                        m.at<int32_t>(0x99c690) = 0;
                        m.at<uint8_t>(0xbc9699) = m.at<uint8_t>(0xad2549); // g_UI_ScreenLocked_Options
                    }
                    ig2::set_game_speed(game, setting, false);
                }
                // the same lock after a menu opened over the battle and closed again, with no
                // speed button pressed: the camera's glide at its end (0xabebb8, a W line)
                // frees it (0x58a691); without this the battle's end could not set speed 1
                // (silveda2-2, tick 1,421)
                if (view == 0xb && m.at<int32_t>(0x99c690) != 0 && m.at<float>(0xabebb8) >= 1.0f) {
                    m.at<int32_t>(0x99c690) = 0;
                    m.at<uint8_t>(0xbc9699) = m.at<uint8_t>(0xad2549); // g_UI_ScreenLocked_Options
                }
                // the player's pause button: a paused single-player game runs no step, so a
                // step means the game was unpaused before it (the T line's flag is the one
                // after the step, which may pause again, as a played battle's start does)
                if (m.at<uint8_t>(0x990cf9) && !m.at<uint8_t>(0x99c582)) // g_Game_Paused
                    ig2::set_game_paused(game, false, false);
                // IG2_LOAD_AT=t:FILE: before tick t's step the game is thrown away and a new
                // one loads FILE (a save of the same run at that point, e.g. the original's
                // autosave converted with convert_save) and goes on
                if (const char* at = std::getenv("IG2_LOAD_AT"); at && std::atoi(at) == tick) {
                    const char* file = std::strchr(at, ':');
                    game.~Game();
                    new (&game) ig2::Game();
                    game.open_game_dir(game_dir);
                    ig2::load_game(game, file ? file + 1 : "");
                    game.rng.log = &log;
                    std::printf("tick %d: loaded %s into a new game\n", tick, file ? file + 1 : "");
                }
                game.missing.clear();
                try {
                    ig2::sim_tick(game);
                } catch (const std::logic_error& e) {
                    std::printf("tick %d (after %d steps): %s\n", tick, sim, e.what());
                    return 1;
                }
                sim++;
                if (!game.stray_members.empty()) {
                    std::printf("tick %d (after %d steps): %zu reads past a member list left over (GrWar_FindEnemyInRange)\n",
                                tick, sim, game.stray_members.size());
                    if (!keep)
                        return 1;
                    game.stray_members.clear();
                }
                // IG2_MISSING_FROM=t: every unported step from tick t on, not only each first one
                const char* all_from = std::getenv("IG2_MISSING_FROM");
                for (const auto& w : game.missing)
                    if ((all_from && tick >= std::atoi(all_from)) ||
                        std::find(missing_seen.begin(), missing_seen.end(), w) == missing_seen.end()) {
                        missing_seen.push_back(w);
                        std::printf("tick %d: not ported: %s\n", tick, w.c_str());
                    }
                if (autoplay) {
                    m.at<uint8_t>(0x99c68e) = 0;
                    autoplay = false;
                }
            }
            game.rng.log = nullptr;
            // IG2_UNITDIFF=1: the ground groups whose place after the step is not the
            // original's (the U lines before the T line are taken after its step)
            // IG2_PAGES=FILE (ig2rec.py pages): the ticks where a 4 KB page starts or stops
            // being the original's
            if (const char* pf = std::getenv("IG2_PAGES")) {
                static std::ifstream in(pf);
                static std::map<uint32_t, uint32_t> want_hash;
                static std::map<uint32_t, bool> equal;
                static int next_tick = -1;
                static uint32_t next_page = 0, next_hash = 0;
                const auto read = [&] {
                    std::string g;
                    if (!(in >> g >> std::dec >> next_tick >> std::hex >> next_page >> next_hash))
                        next_tick = INT_MAX;
                };
                if (next_tick < 0)
                    read();
                for (; next_tick <= tick; read())
                    want_hash[next_page] = next_hash;
                for (const auto& [page, h] : want_hash) {
                    uint32_t got = 2166136261u;
                    for (uint32_t a = page; a < page + 0x1000; a += 4)
                        got = (got ^ m.at<uint32_t>(a)) * 16777619u;
                    const bool same = got == h;
                    const auto was = equal.find(page);
                    const bool now_new = was == equal.end(), it_was_equal = !now_new && was->second;
                    if (now_new || it_was_equal != same)
                        std::printf("  page %x tick %d: %s\n", page, tick, same ? "the original's" : "differs");
                    // one word alone different: the hash gives the original's value for each
                    // place it could be; those near the port's are printed (IG2_PAGES_SOLVE)
                    if (!same && std::getenv("IG2_PAGES_SOLVE") && tick >= std::atoi(std::getenv("IG2_PAGES_SOLVE")) &&
                        (it_was_equal || now_new)) {
                        std::array<uint32_t, 1025> before{};
                        before[0] = 2166136261u;
                        for (uint32_t i = 0; i < 1024; i++)
                            before[i + 1] = (before[i] ^ m.at<uint32_t>(page + i * 4)) * 16777619u;
                        uint32_t after = h;
                        for (uint32_t i = 1024; i-- > 0;) {
                            const uint32_t have = m.at<uint32_t>(page + i * 4), mixed = after * 0x359c449bu; // the prime's inverse
                            const uint32_t w = mixed ^ before[i];
                            if (w - have + 0x8000u < 0x10000u || (w ^ have) < 0x100u || ((w ^ have) & 0xffffffu) == 0)
                                std::printf("    %x: original %08x port %08x?\n", page + i * 4, w, have);
                            after = mixed ^ have;
                        }
                    }
                    equal[page] = same;
                }
            }
            if (const char* fb = std::getenv("IG2_FLEET_BIN")) { // FILE: tick, slot and record of every fleet after each tick's steps from IG2_FLEET_TRACE's tick on
                static std::FILE* out = std::fopen(fb, "wb");
                const char* from = std::getenv("IG2_FLEET_TRACE");
                if (out && (!from || tick >= std::atoi(from)))
                    for (int32_t i = 1; i <= m.at<int32_t>(0x993a58); i++) { // g_FleetCount
                        const int32_t head[2] = {tick, i};
                        std::fwrite(head, 4, 2, out);
                        std::fwrite(game.fleet(i), 1, 0x84, out);
                    }
                std::fflush(out);
            }
            if (const char* ft = std::getenv("IG2_FLEET_TRACE")) { // FROM: each fleet slot's new owner, order and target after the steps from there on
                static std::map<int, std::array<int, 4>> seen;
                for (int i = 1; i <= m.at<int32_t>(0x993a58); i++) { // g_FleetCount
                    const uint8_t* f = game.fleet(i);
                    int16_t order, kind;
                    float target, x, y;
                    std::memcpy(&order, f + 0x40, 2);
                    std::memcpy(&kind, f + 0x42, 2);
                    std::memcpy(&target, f + 0x44, 4);
                    std::memcpy(&x, f + 0x30, 4);
                    std::memcpy(&y, f + 0x34, 4);
                    const std::array<int, 4> now{f[0x15], order, kind, static_cast<int>(target)};
                    auto& was = seen[i];
                    if (was != now && tick >= std::atoi(ft))
                        std::printf("trace tick %d fleet %d: owner %d->%d order %d->%d kind %d target %d at %.3f %.3f\n", tick, i, was[0], now[0],
                                    was[1], now[1], now[2], now[3], x, y);
                    was = now;
                }
            }
            if (std::getenv("IG2_UNITDIFF"))
                for (const UnitPlace& h : unit_after) {
                    if (h.planet < 1 || static_cast<std::size_t>(h.planet) > game.ground_units.size())
                        continue;
                    const ig2::GroundUnit* u = ig2::grwar_unit(game, h.planet, h.slot);
                    if (!u || (u->get<uint32_t>(0x1d4) == h.x && u->get<uint32_t>(0x1d8) == h.y))
                        continue;
                    float hx, hy;
                    std::memcpy(&hx, &h.x, 4);
                    std::memcpy(&hy, &h.y, 4);
                    std::printf("  group %d/%d tick %d: original %.4f %.4f port %.4f %.4f\n", h.planet, h.slot, tick, static_cast<double>(hx),
                                static_cast<double>(hy), static_cast<double>(u->get<float>(0x1d4)), static_cast<double>(u->get<float>(0x1d8)));
                }
            unit_after.clear();
            // IG2_GROUND_DUMP=planet:from:to: after each step in the range, the planet's
            // ground groups (compare with the recording's held objects of that tick)
            if (const char* gd = std::getenv("IG2_GROUND_DUMP")) {
                int pl = 0, from = 0, to = 0;
                std::sscanf(gd, "%d:%d:%d", &pl, &from, &to);
                if (tick >= from && tick <= to && pl >= 1 && static_cast<std::size_t>(pl) <= game.ground_units.size()) {
                    const auto& g = game.ground_units[static_cast<std::size_t>(pl - 1)];
                    for (std::size_t i = 0; i < g.used.size(); i++)
                        if (g.used[i]) {
                            const auto& u = *g.units[i];
                            std::printf("GRD %d %zu f %08x cell %d %d goal %d %d tgt %d %d pos %.4f %.4f %.4f path %d 278 %x z %.4f\n",
                                        tick, i, u.get<uint32_t>(0x188), u.get<int32_t>(0x1a0), u.get<int32_t>(0x1a4),
                                        u.get<int32_t>(0x1b0), u.get<int32_t>(0x1b4), u.get<int32_t>(0x1bc),
                                        u.get<int32_t>(0x23c), u.get<float>(0x1d4), u.get<float>(0x1d8), u.get<float>(0x1dc),
                                        u.get<int32_t>(0x1b8), u.get<uint32_t>(0x278), u.get<float>(0x26c));
                        }
                }
            }
            // IG2_GROUND_BIN=planet:tick: after that step, the planet's ground groups to
            // ground<planet>_<tick>.bin (slot u32, then 0x290 bytes each), to compare
            // byte for byte with the recording's held objects
            if (const char* gb = std::getenv("IG2_GROUND_BIN")) {
                int pl = 0, at = 0;
                std::sscanf(gb, "%d:%d", &pl, &at);
                if (tick == at && pl >= 1 && static_cast<std::size_t>(pl) <= game.ground_units.size()) {
                    const auto& g = game.ground_units[static_cast<std::size_t>(pl - 1)];
                    std::ofstream of("ground" + std::to_string(pl) + "_" + std::to_string(tick) + ".bin", std::ios::binary);
                    for (std::size_t i = 0; i < g.used.size(); i++)
                        if (g.used[i] && g.units[i]) {
                            const uint32_t slot = static_cast<uint32_t>(i);
                            of.write(reinterpret_cast<const char*>(&slot), 4);
                            of.write(reinterpret_cast<const char*>(g.units[i]->raw.data()), 0x290);
                        }
                }
            }
            // IG2_DRAWS_AT=t: every draw of tick t, the original's and the port's side by side
            if (const char* at = std::getenv("IG2_DRAWS_AT"); at && std::atoi(at) == tick)
                for (std::size_t i = 0; i < std::max(log.size(), pending.size()); i++) {
                    std::printf("  draw %zu:", i);
                    if (i < pending.size())
                        std::printf(" original stream %d state %08x caller %x line %d range %d..%d;", pending[i].stream,
                                    pending[i].state, pending[i].caller, pending[i].line, pending[i].lo, pending[i].hi);
                    if (i < log.size())
                        std::printf(" port stream %d state %08x range %d..%d", log[i].stream, log[i].state_before,
                                    log[i].lo, log[i].hi);
                    std::printf("\n");
                }
            bool ok = true;
            for (std::size_t i = 0; i < std::max(log.size(), pending.size()); i++) {
                const bool have_p = i < log.size(), have_r = i < pending.size();
                // GetRandom (kind 1) and Random_WeightedPick (4) also carry the range or the
                // weight and total: a pick with another weight draws the same and parts later
                const bool same_args = !have_p || !have_r || !log[i].ranged ||
                                       (pending[i].kind != 1 && pending[i].kind != 4) ||
                                       (log[i].lo == pending[i].lo && log[i].hi == pending[i].hi);
                if (have_p && have_r && log[i].stream == pending[i].stream && log[i].state_before == pending[i].state &&
                    same_args)
                    continue;
                ok = false;
                std::printf("tick %d (clock %d, day %d), draw %zu of the step:", tick, clock, day, i);
                if (have_r)
                    std::printf(" original: stream %d state %08x caller %x line %d range %d..%d;", pending[i].stream,
                                pending[i].state, pending[i].caller, pending[i].line, pending[i].lo, pending[i].hi);
                else
                    std::printf(" original: no more draws;");
                if (have_p)
                    std::printf(" port: stream %d state %08x range %d..%d\n", log[i].stream, log[i].state_before,
                                log[i].lo, log[i].hi);
                else
                    std::printf(" port: no more draws\n");
                break;
            }
            game.rng.set_state(12, streams[12]); // the scenery stream (above)
            // the spy screen's own stream-0 draws, which the slot12 recording does not log
            // (screen-phase draws other than stream 12's): EstimateSpyEvadeChance's 1000
            // trials for an order being set up (3000 steps with one counter-spy) and the
            // caught spy's report (above). Taken over when the original's state is that
            // many generator steps on from the port's and the step drew none of it.
            if (view == 7 && game.rng.state(0) != streams[0] &&
                std::none_of(pending.begin(), pending.end(), [](const RecDraw& d) { return d.stream == 0; })) {
                uint32_t v = game.rng.state(0);
                int n = 1;
                for (; n <= 100000; n++)
                    if ((v = ig2::RandomTable::step(v)) == streams[0])
                        break;
                if (n <= 100000) {
                    std::printf("tick %d: the spy screen's %d draws on stream 0 (not recorded)\n", tick, n);
                    game.rng.set_state(0, streams[0]);
                }
            }
            for (int s2 = 0; ok && s2 < ig2::RandomTable::kStreams; s2++)
                if (game.rng.state(s2) != streams[s2]) {
                    ok = false;
                    std::printf("tick %d: stream %d is %08x after the step, the original's %08x\n", tick, s2,
                                game.rng.state(s2), streams[s2]);
                }
            if (m.at<int32_t>(0x98ffc4) != speed && !m.at<uint8_t>(0x99c582)) {
                ok = false;
                std::printf("tick %d: speed %d after the step, the original's %d\n", tick, m.at<int32_t>(0x98ffc4), speed);
            }
            if (m.at<int32_t>(0x993a14) != clock) {
                ok = false;
                std::printf("tick %d: clock %d, the original's %d\n", tick, m.at<int32_t>(0x993a14), clock);
            }
            pending.clear();
            if (!ok) {
                bad_ticks++;
                if (!keep) {
                    std::printf("stopped at tick %d after %d simulation steps\n", tick, sim);
                    return 1;
                }
                for (int s2 = 0; s2 < ig2::RandomTable::kStreams; s2++)
                    game.rng.set_state(s2, streams[s2]);
            }
        } else if (line[0] == 'N') {
            int tick = 0;
            std::sscanf(line, "N %d", &tick);
            std::ifstream sf(std::string(path) + ".snap" + std::to_string(tick), std::ios::binary);
            if (!sf) // compared as empty: nothing is reported as differing
                std::printf("snapshot at tick %d: no file %s.snap%d\n", tick, path, tick);
            const std::vector<uint8_t> want((std::istreambuf_iterator<char>(sf)), {});
            // heap pointers: only whether they are null is compared (as after the set-up)
            for (uint32_t a : game.heap_slots)
                if (a >= base && a + 4 <= base + want.size()) {
                    uint32_t w = 0;
                    std::memcpy(&w, &want[a - base], 4);
                    if ((w != 0) == (m.at<uint32_t>(a) != 0))
                        m.at<uint32_t>(a) = w;
                }
            // the recorder saved the game just before the snapshot (IG2REC_STATE)
            if (g_from_state)
                ig2::save_write_effects(game);
            int diff = 0;
            for (std::size_t i = 0; i < want.size(); i++)
                diff += m.ptr(base + static_cast<uint32_t>(i))[0] != want[i];
            std::printf("snapshot at tick %d (%d steps): %d bytes differ\n", tick, sim, diff);
            if (const char* sp = std::getenv("IG2_SAVED")) {
                const int n = compare_saved(game, sp, tick, game_dir);
                if (n >= 0)
                    std::printf("snapshot at tick %d: %d saved records differ\n", tick, n);
            }
            // IG2_SNAP_DIFF=lo:hi[:tick]: the differing words in [lo, hi) at each snapshot (or that tick's)
            if (const char* sd = std::getenv("IG2_SNAP_DIFF")) {
                unsigned long lo = 0, hi = 0;
                int at = 0;
                std::sscanf(sd, "%lx:%lx:%d", &lo, &hi, &at);
                if (!at || at == tick)
                    for (uint32_t a = static_cast<uint32_t>(lo) & ~3u; a + 4 <= hi && a + 4 <= base + want.size(); a += 4) {
                        if (a < base)
                            continue;
                        uint32_t w = 0;
                        std::memcpy(&w, &want[a - base], 4);
                        if (w != m.at<uint32_t>(a))
                            std::printf("  %x: original %08x port %08x\n", a, w, m.at<uint32_t>(a));
                    }
            }
            // IG2_DUMP_GW=planet: that planet's ground groups at each snapshot, to
            // gw<tick>.bin in the working directory (slot u32, 0x290 bytes each)
            if (const char* gw = std::getenv("IG2_DUMP_GW")) {
                const int planet = std::atoi(gw);
                auto& pg = game.ground_units.at(static_cast<std::size_t>(planet - 1));
                std::ofstream of("gw" + std::to_string(tick) + ".bin", std::ios::binary);
                for (std::size_t i = 0; i < pg.units.size(); i++)
                    if (pg.units[i] && pg.used.at(i)) {
                        const uint32_t slot = static_cast<uint32_t>(i);
                        of.write(reinterpret_cast<const char*>(&slot), 4);
                        of.write(reinterpret_cast<const char*>(pg.units[i]->raw.data()), 0x290);
                    }
            }
            // IG2_PEEK=addr[:len],...: those bytes at each snapshot, port then original
            if (const char* pk = std::getenv("IG2_PEEK"))
                for (const char* q = pk; *q;) {
                    char* e = nullptr;
                    const uint32_t a = static_cast<uint32_t>(std::strtoul(q, &e, 16));
                    uint32_t len = 4;
                    if (*e == ':')
                        len = static_cast<uint32_t>(std::strtoul(e + 1, &e, 16));
                    std::printf("  peek %x:", a);
                    for (uint32_t k = 0; k < len; k++)
                        std::printf(" %02x", m.ptr(a + k)[0]);
                    std::printf("  original:");
                    for (uint32_t k = 0; k < len; k++)
                        std::printf(a + k >= base && a + k - base < want.size() ? " %02x" : " --",
                                    a + k >= base && a + k - base < want.size() ? want[a + k - base] : 0);
                    std::printf("\n");
                    q = *e ? e + 1 : e;
                }
            // the fleet records against the recording's copy (PATH.fleetsT), slot by slot
            if (std::ifstream ff(std::string(path) + ".fleets" + std::to_string(tick), std::ios::binary); ff) {
                const std::vector<uint8_t> fw((std::istreambuf_iterator<char>(ff)), {});
                int fleets_bad = 0;
                // (a snapshot the recorder wrote more than once, while the tick stood still
                // in a battle, holds several copies: only the first counts)
                std::size_t fw_end = fw.size();
                for (std::size_t o = 0x84; o + 0x84 <= fw.size(); o += 0x84)
                    if (uint32_t slot = 0; std::memcpy(&slot, &fw[o], 4), slot == 0) {
                        fw_end = o;
                        break;
                    }
                for (std::size_t o = 0; o + 0x84 <= fw_end; o += 0x84) {
                    uint32_t slot = 0;
                    std::memcpy(&slot, &fw[o], 4);
                    const bool have = slot < game.fleets.size() && static_cast<int>(slot) <= m.at<int32_t>(0x993a58);
                    // slots past the port's count are spare records: only a used one counts
                    const bool used = std::any_of(fw.begin() + static_cast<std::ptrdiff_t>(o + 4), fw.begin() + static_cast<std::ptrdiff_t>(o + 0x84),
                                                  [](uint8_t c) { return c != 0; });
                    if (have ? std::memcmp(game.fleet(static_cast<int>(slot)), &fw[o + 4], 0x80) != 0 : used) {
                        fleets_bad++;
                        if (std::getenv("IG2_FLEETDIFF") && !have)
                            std::printf("  fleet %u: the port has no such fleet (owner %u, story %u, name %.20s)\n", slot,
                                        fw[o + 4 + 0x15], fw[o + 4 + 0x16] | fw[o + 4 + 0x17] << 8,
                                        reinterpret_cast<const char*>(&fw[o + 4]));
                        if (std::getenv("IG2_FLEETDIFF") && have)
                            for (int b = 0; b < 0x80; b += 4) {
                                uint32_t x = 0, y = 0;
                                std::memcpy(&x, game.fleet(static_cast<int>(slot)) + b, 4);
                                std::memcpy(&y, &fw[o + 4 + static_cast<std::size_t>(b)], 4);
                                if (x != y)
                                    std::printf("  fleet %u +%#x port %08x want %08x\n", slot, b, x, y);
                            }
                    }
                }
                if (fleets_bad)
                    std::printf("snapshot at tick %d: %d fleet records differ\n", tick, fleets_bad);
                if (fleets_bad && std::getenv("IG2_FLEETDIFF")) { // both lists: slot owner name (port | original)
                    for (std::size_t o = 0; o + 0x84 <= fw_end; o += 0x84) {
                        uint32_t slot = 0;
                        std::memcpy(&slot, &fw[o], 4);
                        const bool have = slot < game.fleets.size() && static_cast<int>(slot) <= m.at<int32_t>(0x993a58);
                        const uint8_t* p = have ? game.fleet(static_cast<int>(slot)) : nullptr;
                        std::printf("  list %3u: %3d %-14.14s | %3u %-14.14s\n", slot, p ? p[0x15] : -1,
                                    p ? reinterpret_cast<const char*>(p) : "", fw[o + 4 + 0x15],
                                    reinterpret_cast<const char*>(&fw[o + 4]));
                    }
                }
            }
            // IG2_DUMP_AT=t1,t2,...: only those snapshots are written (a long run's dumps fill the disk)
            const char* dump_at = std::getenv("IG2_DUMP_AT");
            const bool dump_this = dump_dir && (!dump_at || ("," + std::string(dump_at) + ",").find("," + std::to_string(tick) + ",") != std::string::npos);
            if (dump_this) {
                std::ofstream out(std::string(dump_dir) + "/port.snap" + std::to_string(tick), std::ios::binary);
                out.write(reinterpret_cast<const char*>(m.ptr(base, static_cast<uint32_t>(want.size()))),
                          static_cast<std::streamsize>(want.size()));
                // the fleet records (heap): slot (uint32) + 0x80 bytes, as tick-vectors writes them
                std::ofstream fl(std::string(dump_dir) + "/port.fleets" + std::to_string(tick), std::ios::binary);
                for (int i = 0; i <= m.at<int32_t>(0x993a58) && i < static_cast<int>(game.fleets.size()); i++) { // g_FleetCount
                    const uint32_t slot = static_cast<uint32_t>(i);
                    fl.write(reinterpret_cast<const char*>(&slot), 4);
                    fl.write(reinterpret_cast<const char*>(game.fleet(i)), 0x80);
                }
            }
        }
    }
    std::fclose(f);
    std::printf("%d simulation steps, %d with differences\n", sim, bad_ticks);
    return bad_ticks ? 1 : 0;
}

// --load SAVE.sav: a recording that starts by loading that save (InitializeGameSession
// mode 5, then the save's data).
static const char* g_load_save = nullptr;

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
    auto game = std::make_unique<ig2::Game>();
    game->open_game_dir(game_dir);
    auto& m = game->mem;
    if (before.size() != snap.bytes.size()) {
        if (!g_load_save) {
            std::fprintf(stderr, "%s.before: missing or not the size of the .data snapshot\n", setup);
            return 2;
        }
        // an older recording of a load: the whole load from a new game, as convert_save does it
        ig2::load_original_save(*game, g_load_save);
        std::printf("loaded %s into a new game (no .before)\n", g_load_save);
        for (uint32_t a : game->heap_slots) {
            uint32_t w = 0;
            std::memcpy(&w, snap.at(a, 4), 4);
            if ((w != 0) == (m.at<uint32_t>(a) != 0))
                m.at<uint32_t>(a) = w;
        }
        if (const char* dump = std::getenv("IG2_LOAD_DUMP")) {
            std::ofstream out(dump, std::ios::binary);
            out.write(reinterpret_cast<const char*>(m.ptr(snap.base, static_cast<uint32_t>(snap.bytes.size()))),
                      static_cast<std::streamsize>(snap.bytes.size()));
        }
        if (const char* ticks = std::getenv("IG2_TICKS"))
            return run_ticks(*game, ticks, snap.base, game_dir);
        return 0;
    }
    std::memcpy(m.ptr(snap.base, static_cast<uint32_t>(before.size())), before.data(), before.size());
    std::printf("seed %lu, mode %d, %zu draws before the first tick\n", seed, mode, draws.size());
    // InitMessageSystem's srand(time(0)): the time whose rand() values give the
    // snapshot's first empire diplomacy numbers (searched near the seed, itself a time)
    {
        // per empire 1..18, five draws (g_Diplo_EmpireRandA, RandB, BirthdayMonth, RandC, EmperorAge)
        int32_t want[18][5];
        for (uint32_t e = 0; e < 18; e++) {
            want[e][0] = snap_get<int32_t>(snap, 0x834530 + e * 4);
            want[e][1] = snap_get<int32_t>(snap, 0x8a7720 + e * 4);
            want[e][2] = snap_get<int32_t>(snap, 0x8a9714 + e * 4);
            want[e][3] = snap_get<int32_t>(snap, 0x8a779c + e * 4);
            want[e][4] = snap_get<int32_t>(snap, 0x8a9d14 + e * 4);
        }
        // (a load's seed is 0, not a time: then every time from 2020 to 2033 is tried)
        const bool near_seed = seed > 1000000000ul;
        const int64_t span = near_seed ? 7200 : 2000000000 - 1580000000;
        const int64_t centre = near_seed ? static_cast<int64_t>(seed) : 1580000000;
        for (int64_t d = 0; d < span; d++)
            for (int sign : {1, -1}) {
                if (!near_seed && sign < 0)
                    continue;
                const uint32_t t = static_cast<uint32_t>(centre + sign * d);
                uint32_t h = t;
                auto rnd = [&h] {
                    h = h * 214013u + 2531011u;
                    return static_cast<int>((h >> 16) & 0x7fff);
                };
                // the first empire, then (rarely reached) the next three as well
                int e = 0;
                while (e < 4 && rnd() % 10 == want[e][0] && rnd() % 10 == want[e][1] && rnd() % 12 + 1 == want[e][2] &&
                       rnd() % 10 == want[e][3] && rnd() % 10 + 30 == want[e][4])
                    e++;
                if (e == 4) {
                    game->wall_clock = [t] { return t; };
                    std::printf("time(0) at the set-up: %u (seed %+lld)\n", t, static_cast<long long>(t) - static_cast<long long>(seed));
                    d = span;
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
    if (g_load_save) {
        ig2::read_original_save(*game, g_load_save);
        std::printf("loaded %s\n", g_load_save);
        if (const char* dump = std::getenv("IG2_LOAD_DUMP")) {
            std::ofstream out(dump, std::ios::binary);
            out.write(reinterpret_cast<const char*>(m.ptr(snap.base, static_cast<uint32_t>(snap.bytes.size()))),
                      static_cast<std::streamsize>(snap.bytes.size()));
        }
    }
    if (const char* ticks = std::getenv("IG2_TICKS"))
        return run_ticks(*game, ticks, snap.base, game_dir) || failures || bad ? 1 : 0;
    return failures || bad ? 1 : 0;
}

// --state PREFIX GAME_DIR: the game at a recorded snapshot (tools/ig2rec.py
// start-state), then the ticks after it (IG2_TICKS)
static int run_state(const char* prefix, const char* game_dir)
{
    const auto read = [&](const char* ext) {
        std::ifstream in(std::string(prefix) + ext, std::ios::binary);
        if (!in)
            throw std::runtime_error(std::string(prefix) + ext + ": missing");
        return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), {});
    };
    auto game = std::make_unique<ig2::Game>();
    try {
        game->open_game_dir(game_dir);
        const std::vector<uint8_t> tick = read(".tick");
        g_ticks_from = std::atoi(std::string(tick.begin(), tick.end()).c_str());
        g_from_state = true;
        const std::vector<uint8_t> heap = read(".heap");
        std::vector<ig2::RecordedHeapCopy> copies;
        for (std::size_t at = 0; at + 12 <= heap.size();) {
            ig2::RecordedHeapCopy c;
            uint32_t len = 0;
            std::memcpy(&c.kind, &heap[at], 2);
            std::memcpy(&c.owner, &heap[at + 2], 2);
            std::memcpy(&c.index, &heap[at + 4], 4);
            std::memcpy(&len, &heap[at + 8], 4);
            at += 12;
            if (at + len > heap.size())
                throw std::runtime_error(std::string(prefix) + ".heap is cut short");
            c.bytes.assign(heap.begin() + static_cast<std::ptrdiff_t>(at), heap.begin() + static_cast<std::ptrdiff_t>(at + len));
            at += len;
            copies.push_back(std::move(c));
        }
        ig2::load_recorded_state(*game, read(".blocks"), read(".data"), 0x694000, copies);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 2;
    }
    std::printf("the game at the snapshot of tick %d (%s)\n", g_ticks_from, prefix);
    for (const auto& w : game->missing)
        std::printf("  not ported: %s\n", w.c_str());
    const char* ticks = std::getenv("IG2_TICKS");
    if (!ticks)
        return 0;
    return run_ticks(*game, ticks, 0x694000, game_dir);
}

int main(int argc, char** argv)
{
    if (argc == 4 && std::strcmp(argv[1], "--state") == 0)
        return run_state(argv[2], argv[3]);
    int session_mode = -1;
    if (argc == 5 && std::strcmp(argv[1], "--load") == 0) {
        g_load_save = argv[2];
        session_mode = 5;
        argv += 2;
        argc -= 2;
    }
    if (argc == 5 && std::strcmp(argv[1], "--session") == 0) {
        session_mode = std::atoi(argv[2]);
        argv += 2;
        argc -= 2;
    }
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s [--session MODE | --load SAVE.sav] SETUP.txt GAME_DIR\n", argv[0]);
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
