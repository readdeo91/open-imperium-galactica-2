#include "core/game.h"

#include "core/economy.h"

#include <algorithm>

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

void Game::open_game_dir(const std::filesystem::path& dir)
{
    mem.load_exe(find_nocase(dir, "ig2nt.exe"));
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
    keyed.load_game_text(data);
    load_colony_terrain(*this);
    autobuild_load_lists(*this);
}

} // namespace ig2
