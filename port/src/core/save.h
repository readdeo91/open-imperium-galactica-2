// The port's own save files. They hold the whole game state the port keeps: the
// memory image and every heap object in Game (fleets, designs, building lists,
// ground battle units, ...). They are not the original's format, and the original's
// saves are not loaded (the rewrite's plan: no old saves).
//
// A save is exact: a game loaded from it goes on as the saved one would, step for
// step. The data that comes from the game folder (ig2nt.exe's tables, the data
// files, the texts) is not saved; load_game expects a Game opened on a game folder
// (Game::open_game_dir) and replaces everything else.
#pragma once

#include "core/game_fwd.h"

#include <cstdint>
#include <filesystem>
#include <string>

namespace ig2 {

// "IG2PSAV" + format version 2 (2 added what the original's saves bring and the
// port's new games leave empty: the info lines shown, the notice board, fleet
// waypoints, the story lists and the colony battles' shots and effects; 3 the ground
// groups' waypoint lists; 4 the story's end queue and special queue).
inline constexpr uint32_t kSaveVersion = 4;

// What a save's header shows without loading it: the title (the original's save
// name, at most 30 characters) and the game date.
struct SaveInfo {
    std::string title;
    int32_t year = 0, month = 0, day = 0;
};

// Writes the game to `file` (replacing it) under `title`. Throws std::runtime_error
// when the file cannot be written.
void save_game(const Game& game, const std::filesystem::path& file, const std::string& title);

// Reads only a save's header. Throws like load_game.
SaveInfo read_save_info(const std::filesystem::path& file);

// Reads a save into `game`, which must have been opened with open_game_dir and not
// used since. Throws std::runtime_error on a file that is not a save of this version
// or is cut short.
void load_game(Game& game, const std::filesystem::path& file);

} // namespace ig2
