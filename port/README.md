# The port

A native 64-bit Imperium Galactica 2 for Linux and Windows, in C++20 with SDL3. It
must do exactly what the original does, bugs included (ig2source `docs/bugs.md`);
it does not load the original's save files.

How it is checked: the recorder (`../recorder`) records the original under Wine,
draw by draw and tick by tick. Each piece of the port is checked against those
recordings, starting with the simulation, which runs without screen or sound
(`ig2core`). The tests that need recordings read them from `~/ig2-recordings` or
`../run/game/recordings` and are run by hand; `make port-test` runs the ones that
need none.

## Layout

| Path | What |
|---|---|
| `src/core/` | `ig2core`: the game without screen or sound |
| `src/app/` | `ig2`: the game program (SDL3); for now an empty 640x480 window |
| `tests/` | unit tests (ctest) |
| `tools/` | checks against recordings |

## Build

```bash
make port         # from the repository root: build/port/
make port-test    # unit tests
build/port/ig2    # the window (Esc closes it)
```

## What is ported

| Piece | Original | Port | Checked |
|---|---|---|---|
| Random streams | `g_RandomTable` (0x993eac, 21 streams), `InitRandomTable` 0x5250d0, `GetRandom` 0x525170, `Random_Range` 0x525110, inline copies of the step | `core/random.h`: `RandomTable` | `test_random`; `rng_check` on recordings: the 314-tick new-game recording (4,438 draws, all match from the seed on) and the first 50,000 ticks of the slot 1 session (1,368,539 draws) |
| The C runtime's `rand()` | MSVC `holdrand` | `core/random.h`: `CrtRand` | `test_random` |
| Planet positions of a new random map | `GeneratePlanetPositions` 0x5b8b60 | `core/galaxy.h`: `generate_planet_positions` | `test_galaxy`; `setup_check` on the new-game recording: all 99 positions and the stream 1 state after them match |
| Star systems and planet names | `Galaxy_NameStarSystems` 0x5b8e80 | `core/galaxy.h`: `name_star_systems` | `setup_check`: all names, story planet ids 500.. and story variable 500 match, and the draws |
| Data archives and their lookup | `ResolveFilePath`, `Data_MountAllPatches` | `core/archive.h`: `Archive`, `DataFiles` | through the text checks |
| Main string table | `LoadGameTextFiles`, `ParseStringForValues` | `core/text.h`: `StringTable` | |
| Keyed string table | `StrTab_LoadFile` 0x5260e0, `StrTab_GetString` 0x526390 | `core/text.h`: `KeyedStrings` | through the star system names |
| Story planet ids and variables | `Story_AddPlanetID`, `Story_SetVar` | `core/story.h` | `setup_check` |
| The game's globals | `.rdata` + `.data`, 0x67e000-0xc27380 | `core/memory.h`: `Memory`, an image at the original's addresses loaded from `ig2nt.exe`; `core/globals.h`: named accessors | `setup_check` compares regions with the snapshot |
| Weighted random pick | `Random_WeightedPick` 0x5252b0, `Random_WeightedPick_Reset` 0x5252a0 | `core/random.h`: `WeightedPick` | through the home planet surfaces |
| Section parser of data files | `TextParser_*`, `Ini_IsSectionHeader` | `core/textparser.h` | through the colony maps |
| Colony terrain list | `LoadColonyTerrainData` 0x4426b0 (`colony\TerepLeiro.txt`, `colony\gen_maps\N.map`) | `core/colony.h`: `load_colony_terrain` | through the colony maps |
| Colony maps of planets | `ColonySurface_NextOfType` 0x441da0, `Planet_AssignColonyMaps` 0x441e60 | `core/colony.h` | `setup_check`: all 99 |
| Planet reset, home planets, first colonies | `ResetPlanetState` 0x5b9930, `InitializeAllPlanets` 0x5b9a60, `InitPlanetData`, `Planet_Colonize` (buildings not placed yet), `ClearAllPlanetCombatStates` (new-game case) | `core/planets.h` | `setup_check`: 3,331 draws, start planets, home slots, surfaces, colony maps match |
| Galaxy of a new game | `InitGameSubsystems` 0x5b9620 | `core/planets.h`: `init_game_subsystems` | `setup_check` |

Checking the random streams against a recording:

```bash
tools/ig2rec.py rng-vectors REC -o draws.txt [--ticks N]
build/port/rng_check draws.txt
```

Writes to the streams that are not draws show up as differences, and belong to the
functions that make them, not to the generator: a load seeds the table with 0 and
then reads the streams from the save (`Scenario_LoadFile`); `UpdateColonyVisuals`
(0x44f7d0) sets stream 12 to 0 for the scenery's draws and puts it back after;
`GetDiplomaticRelationship` (0x47d9c0) draws from stream 9 and puts the stream back.
In the slot 1 sample those are all of them (4,795 and 6 draws; two more are draws
the load makes before it reads the streams).

## New-game set-up

The order of a new game's set-up, from the random draws of the new-game recording
(campaign, 99 planets; each step's draws in a row):

| Step | Draws | Ported |
|---|---|---|
| `InitRandomTable(seed)` in `InitializeGameSession` | | yes |
| `GeneratePlanetPositions` | 266 on stream 1 | yes |
| `Galaxy_NameStarSystems` | 12 | yes |
| `ResetPlanetState` | 297 | yes |
| `InitializeAllPlanets` | 2,668 | yes |
| per empire: `InitPlanetData`, `Planet_Colonize` | 1 + 10 each | yes (draws; the buildings are queued, not placed) |
| `CreateNewSpy` | 64 on stream 4 | |
| per empire: `Story_ResolvePlanet`, `InitializeEmpires`, `Colony_AddCivilianBuildings` (`Colony_AddPowerPlants`) | | |
| the rest of `InitializeGameSession` | 891 + 16 + 1 | |

Checking against a recording that starts a new game:

```bash
tools/ig2rec.py setup-vectors REC -o setup.txt   # also setup.txt.data: the first snapshot
build/port/setup_check setup.txt run/game
```

`setup_check` reads the original's data files from the game folder (the port reads
them the way the original does: `Data/*.dat`, then the language folder, then
patches). After each ported step it checks the number of random draws against the
recording, then the step's results against the first snapshot.

Building needs zlib (for the archives) besides SDL3.

