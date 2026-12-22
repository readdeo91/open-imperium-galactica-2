// Runs the story scripts without a recording to compare with: from a recorded state
// (tools/ig2rec.py start-state) each story is started in its own process and the game
// runs on with a player who answers every message at random and sends fleets about. It
// finds the scripts that crash, read outside the image or stop the simulation; not
// whether they do what the original does (setup_check's recordings do that).
//
//   story_check STATE_PREFIX GAME_DIR STORY [SEED [STEPS]]    one story (0: none)
//   story_check --all STATE_PREFIX GAME_DIR [SEEDS [STEPS]]   all of them, 12 at a time
#include "core/commands.h"
#include "core/fleets.h"
#include "core/game.h"
#include "core/original_save.h"
#include "core/session.h"
#include "core/story.h"
#include "core/story_lib.h"
#include "core/tick.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include <sys/wait.h>
#include <unistd.h>

using namespace ig2;

static void load(Game& game, const std::string& prefix, const char* game_dir)
{
    const auto read = [&](const char* ext) {
        std::ifstream in(prefix + ext, std::ios::binary);
        if (!in)
            throw std::runtime_error(prefix + ext + ": missing");
        return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), {});
    };
    game.open_game_dir(game_dir);
    const std::vector<uint8_t> heap = read(".heap");
    std::vector<RecordedHeapCopy> copies;
    for (std::size_t at = 0; at + 12 <= heap.size();) {
        RecordedHeapCopy c;
        uint32_t len = 0;
        std::memcpy(&c.kind, &heap[at], 2);
        std::memcpy(&c.owner, &heap[at + 2], 2);
        std::memcpy(&c.index, &heap[at + 4], 4);
        std::memcpy(&len, &heap[at + 8], 4);
        at += 12;
        if (at + len > heap.size())
            throw std::runtime_error(prefix + ".heap is cut short");
        c.bytes.assign(heap.begin() + static_cast<std::ptrdiff_t>(at), heap.begin() + static_cast<std::ptrdiff_t>(at + len));
        at += len;
        copies.push_back(std::move(c));
    }
    load_recorded_state(game, read(".blocks"), read(".data"), 0x694000, copies);
}

static int run(Game& game, int story, unsigned seed, int steps)
{
    int step = 0;
    try {
        auto& m = game.mem;
        StepCommands commands;
        game.send_command = [&](int type, int empire, const std::vector<std::vector<uint8_t>>& args) {
            std::vector<uint8_t> b;
            const auto word = [&](std::size_t v) {
                b.push_back(static_cast<uint8_t>(v));
                b.push_back(static_cast<uint8_t>(v >> 8));
            };
            word(static_cast<std::size_t>(type));
            word(static_cast<std::size_t>(empire));
            for (const auto& a : args) {
                word(a.size());
                b.insert(b.end(), a.begin(), a.end());
            }
            word(0);
            commands.add(b.data(), b.size());
        };
        std::mt19937 dice(seed * 1000003u + static_cast<unsigned>(story));
        const auto pick = [&](int lo, int hi) { return hi < lo ? lo : lo + static_cast<int>(dice() % static_cast<unsigned>(hi - lo + 1)); };
        m.at<int32_t>(0x9a3008) = 1; // g_Debug_AutoSpaceBattles: nobody plays them
        m.at<int32_t>(0x9a300c) = 1; // g_Debug_AutoGroundBattles
        const int player = m.at<int32_t>(0x6d2c68);
        game.screen_view = 1;
        set_game_paused(game, false, true);
        set_game_speed(game, 3, true);
        if (story != 0)
            story_start(game, story, true);
        for (step = 0; step < steps; step++) {
            sim_tick(game);
            StepCommands now;
            std::swap(now, commands);
            net_step_commands(game, now);
            // a message is read, later answered (the answers' numbers are 2..6)
            for (int i = 0; i < m.at<int32_t>(0x9e09a8) && step % 8 == 0; i++) { // g_StoryMsg_Count
                const uint32_t r = 0x9dd468 + static_cast<uint32_t>(i) * 0x88;
                if (m.at<uint8_t>(r + 4) != 0 || pick(0, 9) == 0) // done; or left for later
                    continue;
                const int id = m.at<int32_t>(r);
                if (!m.at<uint8_t>(r + 5)) {
                    m.at<uint8_t>(r + 5) = 1;
                    story_on_message_viewed(game, id);
                } else {
                    story_on_message_answered(game, id, pick(2, 6));
                    if (m.at<int32_t>(r) == id)
                        m.at<uint8_t>(r + 4) = 1;
                }
                break;
            }
            // one of the player's fleets goes to a planet, or to or after another fleet
            if (step % 16 == 5) {
                const int n = m.at<int32_t>(0x993a58); // g_FleetCount
                const int f = pick(1, n), t = pick(1, n);
                if (game.fleet(f)[0x15] == player) {
                    if (pick(0, 1) == 0)
                        fleet_set_order(game, f, pick(1, 2), 1, order_arg(static_cast<double>(pick(1, m.at<int32_t>(0x993f04)))), 0);
                    else if (t != f && game.fleet(t)[0x15] != 0xff)
                        fleet_set_order(game, f, game.fleet(t)[0x15] == player ? 1 : 2, 2, order_arg(static_cast<double>(t)), 0);
                }
            }
        }
    } catch (const std::exception& e) {
        std::printf("story %d seed %u step %d: %s\n", story, seed, step, e.what());
        return 1;
    }
    for (const auto& w : game.missing)
        std::printf("story %d: not ported: %s\n", story, w.c_str());
    return 0;
}

int main(int argc, char** argv)
{
    const bool all = argc >= 4 && std::strcmp(argv[1], "--all") == 0;
    if (argc < 4) {
        std::fprintf(stderr, "usage: %s STATE GAME_DIR STORY [SEED [STEPS]] | --all STATE GAME_DIR [SEEDS [STEPS]]\n", argv[0]);
        return 2;
    }
    auto game = std::make_unique<Game>();
    try {
        load(*game, argv[all ? 2 : 1], argv[all ? 3 : 2]);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 2;
    }
    if (all) {
        const int seeds = argc > 4 ? std::atoi(argv[4]) : 1, steps = argc > 5 ? std::atoi(argv[5]) : 2000;
        std::map<pid_t, std::pair<int, int>> running;
        int bad = 0, count = 0;
        const auto reap = [&] {
            int status = 0;
            const pid_t p = wait(&status);
            if (status != 0) {
                bad++;
                if (WIFSIGNALED(status))
                    std::printf("story %d seed %d: killed by signal %d\n", running[p].first, running[p].second, WTERMSIG(status));
            }
            running.erase(p);
        };
        for (int seed = 1; seed <= seeds; seed++)
            for (int id : story_script_ids()) {
                if (running.size() >= 12)
                    reap();
                std::fflush(stdout);
                count++;
                const pid_t p = fork();
                if (p == 0) {
                    alarm(600);
                    const int r = run(*game, id, static_cast<unsigned>(seed), steps);
                    std::fflush(stdout);
                    std::exit(r);
                }
                running[p] = {id, seed};
            }
        while (!running.empty())
            reap();
        std::printf("%d runs, %d stopped\n", count, bad);
        return bad != 0;
    }
    return run(*game, std::atoi(argv[3]), argc > 4 ? static_cast<unsigned>(std::atoi(argv[4])) : 1,
               argc > 5 ? std::atoi(argv[5]) : 2000);
}
