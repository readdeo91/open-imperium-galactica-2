// The original's saves (saves\save<N>.sav), read into a Game so that a game saved
// in the original goes on in the port. The port writes only its own saves
// (core/save.h); tools/convert_save turns an original save into one of those.
//
// Reading follows ProcessGameSaveLoad (0x529e3c) with mode 1: InitializeGameSession(0,
// 5) first (its draws included), then ProcessSaveData's blocks, then
// CleanupGameResources. What the original's load leaves as it was before is what a
// new session left. See port/README.md (Saves).
#pragma once

#include "core/game_fwd.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace ig2 {

// The file's header (read without the game data).
struct OriginalSaveInfo {
    std::string tag;  // "VERS0002": the number after VERS is 2 for a compressed save
    std::string name; // the player's name for the save (at most 30 characters)
    int32_t version = 0; // the save format, 82..106 (0x52..0x6a); the game writes 106
    int32_t year = 0, month = 0, day = 0, clock = 0, start_day = 0;
    int32_t player = 0, race = 0; // format 101 on: g_Player_EmpireID, g_SelectedRaceIndex
    bool compressed = false;
    uint32_t compressed_size = 0, data_size = 0;
};

// Reads only the header. Throws std::runtime_error when the file is not an original
// save or is cut short.
OriginalSaveInfo read_original_save_info(const std::filesystem::path& file);

// The whole load: game must have been opened with open_game_dir and not used since.
// Throws std::runtime_error on a damaged save.
void load_original_save(Game& game, const std::filesystem::path& file);

// The load after InitializeGameSession(0, 5) (the checker runs that part itself to
// compare its draws with a recording's).
void read_original_save(Game& game, const std::filesystem::path& file);

// A heap object the recorder copied with a snapshot (REC_HEAP_COPY; kinds as the
// recorder's HEAP_*: 1 fleet, 2 planet ground object, 3 its members' hit points,
// 4 its path, 5 a planet's battle loss list, 6 a planet's proximity grid).
struct RecordedHeapCopy {
    uint16_t kind = 0, owner = 0;
    uint32_t index = 0;
    std::vector<uint8_t> bytes;
};

// What writing a save (ProcessSaveData(2): the half-year autosave, and the recorder's
// state save just before each snapshot, IG2REC_STATE) changes in the ground battles:
// SaveGroundWarState clears
// the battle's +0x8cc, and GrWar_SerializeUnitGroup ends the same way saving as
// loading for each used group: +0x125 (the live member cache) cleared, +0x280 set to
// the battle's planet, a building target's attack distance (+0x14c) set again and
// the turret rate (+0xe0) set to 0.65 (undoing the chassis' rate from AddTankToPlanet).
void save_write_effects(Game& game);

// A game at a recorded snapshot (recorder IG2REC_STATE): `blocks` are what the game's
// save writer (ProcessSaveData 2) wrote just before the snapshot, `data` the snapshot
// (.data from `data_base`), `heap` the copies taken with it. The blocks are read as a
// load reads them (from a new session, as load_original_save), without the load's
// CleanupGameResources, since nothing was loaded in the original; then the snapshot is
// laid over the image and the copies over the heap objects, so what a save leaves out
// comes back too. game must have been opened with open_game_dir and not used since.
void load_recorded_state(Game& game, std::vector<uint8_t> blocks, const std::vector<uint8_t>& data, uint32_t data_base,
                         const std::vector<RecordedHeapCopy>& heap);

} // namespace ig2
