// save_compare GAME_DIR A.ig2save B.ig2save [DUMP_PREFIX]
//
// Loads two of the port's saves into new games opened on GAME_DIR and lists where
// they differ: the memory image (heap pointers compared only for null / not null),
// then the heap data the port keeps beside it (fleets, designs, buildings, ground
// units, ...). With DUMP_PREFIX the two images are written to DUMP_PREFIX.a and
// DUMP_PREFIX.b (base 0x694000) for tools/imagediff.py, which names the symbols.
//
// Made to check convert_save: a save the original wrote during a recorded run,
// converted, against the port's own save at the same tick of the same run.
#include "core/game.h"
#include "core/grwar.h"
#include "core/save.h"

#include <cstdio>
#include <cstring>
#include <exception>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace {

constexpr uint32_t kBase = 0x694000, kSize = 5845888; // the snapshots' range

int g_lists = 0; // heap lists that differ

template <class V> void compare_list(const char* what, const V& a, const V& b)
{
    if (a.size() != b.size()) {
        std::printf("%s: %zu entries, %zu in B\n", what, a.size(), b.size());
        g_lists++;
        return;
    }
    std::vector<std::size_t> bad;
    for (std::size_t i = 0; i < a.size(); i++)
        if (!(a[i] == b[i]))
            bad.push_back(i);
    if (bad.empty())
        return;
    g_lists++;
    std::printf("%s: %zu of %zu entries differ:", what, bad.size(), a.size());
    for (std::size_t k = 0; k < bad.size() && k < 12; k++)
        std::printf(" %zu", bad[k]);
    std::printf(bad.size() > 12 ? " ...\n" : "\n");
}

// the first differing byte of two raw records, for the listing
template <std::size_t N> void first_byte(const char* what, std::size_t i, const std::array<uint8_t, N>& a, const std::array<uint8_t, N>& b)
{
    for (std::size_t o = 0; o < N; o++)
        if (a[o] != b[o]) {
            std::printf("  %s %zu: first at +0x%zx (%02x, B %02x)\n", what, i, o, a[o], b[o]);
            return;
        }
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 4 && argc != 5) {
        std::fprintf(stderr, "usage: save_compare GAME_DIR A.ig2save B.ig2save [DUMP_PREFIX]\n");
        return 2;
    }
    auto a = std::make_unique<ig2::Game>();
    auto b = std::make_unique<ig2::Game>();
    try {
        a->open_game_dir(argv[1]);
        b->open_game_dir(argv[1]);
        ig2::load_game(*a, argv[2]);
        ig2::load_game(*b, argv[3]);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 2;
    }
    auto& ma = a->mem;
    auto& mb = b->mem;
    // heap pointers: the same value where both are null or both are not
    for (const auto* slots : {&a->heap_slots, &b->heap_slots})
        for (uint32_t s : *slots)
            if ((ma.at<uint32_t>(s) != 0) == (mb.at<uint32_t>(s) != 0))
                mb.at<uint32_t>(s) = ma.at<uint32_t>(s);
    int image = 0;
    for (uint32_t i = 0; i < kSize; i++)
        image += ma.ptr(kBase + i)[0] != mb.ptr(kBase + i)[0];
    std::printf("memory image: %d bytes differ\n", image);
    if (argc == 5) {
        for (auto [m, ext] : {std::pair{&ma, ".a"}, std::pair{&mb, ".b"}}) {
            std::ofstream out(std::string(argv[4]) + ext, std::ios::binary);
            out.write(reinterpret_cast<const char*>(m->ptr(kBase, kSize)), kSize);
        }
    }

    compare_list("fleets", a->fleets, b->fleets);
    for (std::size_t i = 0; i < a->fleets.size() && i < b->fleets.size() && i < 2000; i++)
        if (a->fleets[i] != b->fleets[i])
            first_byte("fleet", i, a->fleets[i], b->fleets[i]);
    compare_list("fleet units", a->fleet_units, b->fleet_units);
    for (std::size_t e = 0; e < a->unit_designs.size() && e < b->unit_designs.size(); e++)
        compare_list(("unit designs of empire " + std::to_string(e)).c_str(), a->unit_designs[e], b->unit_designs[e]);
    for (std::size_t p = 0; p < a->buildings.size() && p < b->buildings.size(); p++) {
        const auto& la = a->buildings[p];
        const auto& lb = b->buildings[p];
        std::vector<std::array<uint8_t, 0x20>> ra, rb;
        for (const auto& r : la)
            ra.push_back(r.raw);
        for (const auto& r : lb)
            rb.push_back(r.raw);
        compare_list(("buildings of planet " + std::to_string(p)).c_str(), ra, rb);
    }
    for (std::size_t p = 0; p < a->ground_units.size() && p < b->ground_units.size(); p++) {
        const auto& ga = a->ground_units[p];
        const auto& gb = b->ground_units[p];
        const std::string at = " of planet " + std::to_string(p + 1);
        std::vector<std::array<uint8_t, 0x290>> ua, ub;
        // a unit's own pointers (+0x154, +0x19c: its lists) are the port's marks
        for (const auto* src : {&ga, &gb}) {
            auto& dst = src == &ga ? ua : ub;
            for (const auto& u : src->units) {
                std::array<uint8_t, 0x290> r{};
                if (u)
                    r = u->raw;
                dst.push_back(r);
            }
        }
        compare_list(("ground units" + at).c_str(), ua, ub);
        for (std::size_t i = 0; i < ua.size() && i < ub.size(); i++)
            if (ua[i] != ub[i]) {
                std::printf("  unit %zu:", i);
                for (std::size_t o = 0; o < 0x290; o += 4)
                    if (std::memcmp(&ua[i][o], &ub[i][o], 4) != 0) {
                        uint32_t x = 0, y = 0;
                        std::memcpy(&x, &ua[i][o], 4);
                        std::memcpy(&y, &ub[i][o], 4);
                        std::printf(" +0x%zx %x/%x", o, x, y);
                    }
                std::printf("\n");
            }
        compare_list(("ground unit slots" + at).c_str(), ga.used, gb.used);
        compare_list(("ground losses" + at).c_str(), ga.losses, gb.losses);
        for (const auto& l : ga.losses)
            if (ga.losses != gb.losses)
                std::printf("  loss %d %d %d %d\n", l[0], l[1], l[2], l[3]);
        compare_list(("battle shots +0xd4" + at).c_str(), ga.shots_d4, gb.shots_d4);
        compare_list(("battle shots +0xdc" + at).c_str(), ga.shots_dc, gb.shots_dc);
        compare_list(("battle effects +0xd8" + at).c_str(), ga.effects_d8, gb.effects_d8);
    }
    compare_list("proximity grids", a->proximity_grids, b->proximity_grids);
    compare_list("mafia names", a->mafia_names, b->mafia_names);
    compare_list("message animations", a->message_animations, b->message_animations);
    compare_list("info strings", a->info_strings, b->info_strings);
    compare_list("game info texts", a->game_info_texts, b->game_info_texts);
    {
        std::vector<std::pair<int32_t, std::string>> ia, ib;
        for (const auto& e : a->game_info_active)
            ia.emplace_back(e.value, std::to_string(e.id) + " " + e.text);
        for (const auto& e : b->game_info_active)
            ib.emplace_back(e.value, std::to_string(e.id) + " " + e.text);
        compare_list("info lines shown", ia, ib);
    }
    compare_list("notice board", a->notice_lines, b->notice_lines);
    compare_list("fleet waypoints", a->fleet_waypoints, b->fleet_waypoints);
    compare_list("story history", a->story_lists.history, b->story_lists.history);
    compare_list("story pending", a->story_lists.pending, b->story_lists.pending);
    compare_list("story viewed", a->story_lists.viewed, b->story_lists.viewed);
    compare_list("story missions", a->story_lists.missions, b->story_lists.missions);
    std::printf("%d heap lists differ\n", g_lists);
    return image || g_lists ? 1 : 0;
}
