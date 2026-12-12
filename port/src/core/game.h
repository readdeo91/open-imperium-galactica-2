// One game: its memory image, random generators and the original's data files.
#pragma once

#include "core/archive.h"
#include "core/buildings.h"
#include "core/colony.h"
#include "core/globals.h"
#include "core/memory.h"
#include "core/random.h"
#include "core/text.h"

#include <filesystem>
#include <vector>

namespace ig2 {

struct Game {
    Memory mem;
    CrtRand crt;      // the C runtime's rand() state (not in .data)
    RandomTable rng;  // bound to g_RandomTable in mem
    WeightedPick pick{&g::WeightedPick_Count(mem), &g::WeightedPick_TotalWeight(mem)};
    DataFiles data;
    StringTable text;
    KeyedStrings keyed;
    std::vector<ColonySurface> colony_surfaces;      // g_ColonySurfaces (heap)
    std::vector<ColonyBackground> colony_backgrounds; // g_ColonyBackgrounds (heap)

    // g_Planet_Buildings: each planet's building records (heap), index = planet 0..200.
    std::vector<std::vector<BuildingRecord>> buildings = std::vector<std::vector<BuildingRecord>>(201);

    Game() { rng.bind(&g::RandomTable(mem, 0)); }
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    // Loads ig2nt.exe's data and mounts the data files from the game folder, then
    // loads the string tables as InitializeApplication does.
    void open_game_dir(const std::filesystem::path& dir);
};

} // namespace ig2
