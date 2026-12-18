#include "core/game.h"

#include "core/economy.h"

#include <algorithm>
#include <cstring>
#include <initializer_list>
#include <utility>

namespace ig2 {

static std::filesystem::path find_nocase(const std::filesystem::path& dir, const std::string& name)
{
    if (std::filesystem::is_directory(dir))
        for (const auto& e : std::filesystem::directory_iterator(dir))
            if (lower_ascii(e.path().filename().string()) == lower_ascii(name))
                return e.path();
    return dir / name;
}

// realloc_or_array_resize (0x525400): new + 2 elements, keeping min(old + 1, new + 1)
// when old > 0; the count becomes new.
template <class V> static void resize_like_original(V& v, Memory& m, uint32_t count_addr, int n)
{
    const int old = m.at<int32_t>(count_addr);
    V fresh(static_cast<std::size_t>(n + 2));
    if (old > 0 && n > 0)
        for (int i = 0; i < std::min(old + 1, n + 1) && i < static_cast<int>(v.size()); i++)
            fresh[static_cast<std::size_t>(i)] = v[static_cast<std::size_t>(i)];
    v = std::move(fresh);
    m.at<int32_t>(count_addr) = n;
}

void Game::resize_fleets(int n) // capacity g_Fleets_Capacity (0x993144)
{
    resize_like_original(fleets, mem, 0x993144, n);
    heap_pointer(0x999b70, true); // g_Fleets
}
void Game::resize_fleet_units(int n) // capacity g_FleetUnits_Capacity (0x999f6c)
{
    resize_like_original(fleet_units, mem, 0x999f6c, n);
    heap_pointer(0x993e24, true); // g_FleetUnits
}

void Game::heap_pointer(uint32_t addr, bool non_null)
{
    if (std::find(heap_slots.begin(), heap_slots.end(), addr) == heap_slots.end())
        heap_slots.push_back(addr);
    mem.at<uint32_t>(addr) = non_null ? 0x48454150u : 0; // "PAEH"
}

void Game::not_ported(const std::string& what)
{
    for (const auto& w : missing)
        if (w == what)
            return;
    missing.push_back(what);
}

namespace {

// GrBattle's constructor (0x465d40), which the C runtime runs at start-up for the
// 200 ground battle records (0x789240, 0x8ec bytes each; the static initialiser at
// 0x408350). The exe's data section has them all zero, so the port does it here.
void grbattle_construct(Memory& m, uint32_t b)
{
    m.at<int32_t>(b + 0x1d0) = -1;
    m.at<int32_t>(b + 0x1e8) = -1;
    m.at<int32_t>(b + 0x334) = -1; // the self-destruct timer: none
    m.at<int32_t>(b) = 0;
    m.at<uint8_t>(b + 0x184) = 1;
    m.at<int32_t>(b + 0x18) = 1;
    m.at<uint8_t>(b + 0x190) = 1;
    for (uint32_t o : {0x4u, 0x8u, 0x1bcu, 0x1c0u, 0x1c4u, 0x1d4u, 0x1d8u, 0x1dcu, 0x8c4u, 0xcu, 0x180u, 0x330u, 0x188u,
                       0xc4u, 0xd4u, 0xdcu, 0xd8u, 0xe0u, 0xe8u, 0x8d0u, 0x8d4u, 0x8c8u})
        m.at<int32_t>(b + o) = 0;
    m.at<int32_t>(b + 0x14) = m.at<int32_t>(b + 0x18c); // (+0x18c read before anything sets it)
    m.at<uint8_t>(b + 0x32c) = 0;
    m.at<uint8_t>(b + 0x88c) = 0;
    for (uint32_t i = 0; i < 18; i++) { // per empire
        for (uint32_t o : {0x37cu, 0x384u, 0x388u, 0x38cu, 0x398u, 0x39cu})
            m.at<int32_t>(b + o + i * 0x40) = 0;
        m.at<int32_t>(b + 0x7fc + i * 8) = 200; // the strike charges (ready values)
        m.at<int32_t>(b + 0x800 + i * 8) = 300;
        m.at<uint8_t>(b + 0x88d + i) = 0;
        m.at<uint8_t>(b + 0x89f + i) = 0;
        m.at<uint8_t>(b + 0x8b2 + i) = 0;
    }
    m.at<uint8_t>(b + 0x8eb) = 0;
    m.at<uint32_t>(b + 0x1a8) = 0xc4016383; // the camera: -517.555, 499.84, -1100, -0.05, 6.145
    m.at<uint32_t>(b + 0x1ac) = 0x43f9ebeb;
    m.at<uint32_t>(b + 0x1b0) = 0xc4898000;
    m.at<uint32_t>(b + 0x1b4) = 0xbd4ccccd;
    m.at<uint32_t>(b + 0x1b8) = 0x40c4a3d7;
    m.at<uint8_t>(b + 0x8cc) = 0;
    m.at<int32_t>(b + 0x148) = -1; // no battle running
}

// 0x465bb0, run at start-up over the 200 records at 0x76cb80 (0xc0 bytes each;
// g_PlanetInitPtr2_Array is +0xbc): only +0xbc is not 0.
void planet_init_construct(Memory& m, uint32_t r) { m.at<int32_t>(r + 0xbc) = -1; }

// SpaceBattle_Construct (0x58fb60) over the 10 space battle records (0xa9e6c8,
// 0x2dec bytes each): SpaceBattle_ClearRecord (0x58fbc0) on a zeroed record, so
// only its non-zero values are written here.
void space_battle_construct(Memory& m, uint32_t b)
{
    for (auto [o, v] : std::initializer_list<std::pair<uint32_t, uint32_t>>{
             {0x810, 0x20}, {0x814, 0x20}, {0x84c, 0x4b0}, {0x854, 0x4b0}, {0x85c, 0x14}, {0x860, 0x14},
             {0x86c, 5}, {0x870, 5}, {0x874, 5}, {0x878, 5}, {0x818, 0x10}, {0x850, 0xc8}, {0x858, 1},
             {0x864, 0xf}, {0x868, 0xa}, {0x87c, 3}, {0x880, 3}, {0x884, 3}, {0x888, 3}, {0xc58, 0x64},
             {0x1f9c, 0xbf4ccccd}, {0x1fa0, 0x43480000}, {0xc84, 0xbf4ccccd}, {0xc88, 0x43480000},
             {0x155c, 0xbf4ccccd}, {0x1560, 0x43480000}, {0x1564, 0x43a00000}, {0x1570, 0xc1f00000},
             {0x15c4, 0x32}, {0x1f64, 3}, {0x1f68, 0xc}, {0x1f6c, 0xc}, {0x1f70, 8}, {0x1f74, 0x10},
             {0x1f8c, 0xffffffff}, {0x1f90, 0xffffffff}, {0x1fd4, 1}, {0x1fe4, 0x28}, {0x2014, 1},
             {0x2018, 1}, {0x2028, 1}, {0x2ddc, 0xffffffff}, {0x2dd0, 0x3f800000}})
        m.at<uint32_t>(b + o) = v;
    m.at<uint32_t>(b + 0xc8c) = m.at<uint32_t>(0x6d2c68);
    for (uint32_t i = 0; i < 0x169; i++) // a 19 x 19 grid of 1s with a cleared first row and diagonal
        m.at<uint8_t>(b + 0xca0 + i) = 1;
    for (uint32_t k = 0; k < 19; k++) {
        m.at<uint8_t>(b + 0xca0 + k * 0x14) = 0;
        m.at<uint8_t>(b + 0xca0 + k * 0x13) = 0;
        m.at<uint8_t>(b + 0xca0 + k) = 0;
    }
    m.at<uint8_t>(b + 0x1fe8) = 1;
    m.at<uint8_t>(b + 0x2dd4) = 1;
    m.at<uint8_t>(b + 0x2de8) = 1;
    // +0x2010: (float)(0x830794 - 1) * [0x67e74c] / [0x67e498] on the x87
    const float n = static_cast<float>(m.at<int32_t>(0x830794) - 1);
    const double v = static_cast<double>(n) * static_cast<double>(m.at<float>(0x67e74c)) /
                     static_cast<double>(m.at<float>(0x67e498));
    m.at<float>(b + 0x2010) = static_cast<float>(v);
}

} // namespace

void Game::open_game_dir(const std::filesystem::path& dir)
{
    game_dir = dir;
    mem.load_exe(find_nocase(dir, "ig2nt.exe"));
    for (uint32_t k = 0; k < 200; k++)
        grbattle_construct(mem, 0x789240 + k * 0x8ec);
    for (uint32_t k = 0; k < 200; k++)
        planet_init_construct(mem, 0x76cb80 + k * 0xc0);
    for (uint32_t k = 0; k < 10; k++)
        space_battle_construct(mem, 0xa9e6c8 + k * 0x2dec);
    data.mount_game(dir);
    // InitializeApplication's g_Language: the language folder's place in "none", ENG,
    // FRA, GER, HUN, ITA, SPA; 1 when no language folder has a text.dat
    {
        int lang = 1;
        const char* names[] = {"ENG", "FRA", "GER", "HUN", "ITA", "SPA"};
        for (int i = 0; i < 6; i++)
            if (lower_ascii(data.language()) == lower_ascii(names[i]))
                lang = i + 1;
        mem.at<int32_t>(0x6d2c60) = lang;
    }
    text.load_game_text(data);
    text_loaded = true;
    // Resource_LoadStrings (0x4c2e60): strcpy of text 15/4/1..4 (the difficulty names),
    // 15/5/1..4 (the technology levels) and 15/6/1..4 (the populations) into 20-byte
    // slots at g_CampaignNames_Loaded 0x9a3384, g_RaceNames_Loaded 0x9d2284 and
    // g_PopulationNames_Loaded 0x9a3320 (unbounded: a longer name runs on)
    {
        const uint32_t slots[3] = {0x9a3384, 0x9d2284, 0x9a3320};
        for (int g = 0; g < 3; g++)
            for (int i = 1; i <= 4; i++) {
                const std::string& t = text.get(0xf, 4 + g, i);
                std::memcpy(mem.ptr(slots[g] + static_cast<uint32_t>(i - 1) * 0x14, static_cast<uint32_t>(t.size() + 1)), t.c_str(),
                            t.size() + 1);
            }
    }
    keyed.load_game_text(data);
    load_colony_terrain(*this);
    autobuild_load_lists(*this);
}

} // namespace ig2
