# The port

A native 64-bit Imperium Galactica 2 for Linux and Windows, in C++20 with SDL3. It
must do exactly what the original does, bugs included (ig2source `docs/bugs.md`);
it loads the original's save files by converting them (`tools/convert_save`).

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
| `src/ui/` | `ig2ui`: the screens, the original's Direct3D drawing on OpenGL 2.1 |
| `src/app/` | `ig2`: the game program (the SDL3 window, the main loop, the command line) |
| `tests/` | unit tests (ctest) |
| `tools/` | checks against recordings; `convert_save` (the original's saves to the port's) |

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
| Galaxy of a new game | `InitGameSubsystems` 0x5b9d50 | `core/planets.h`: `init_game_subsystems` | `setup_check` |
| Buildings: lists, colony grid, placing | `PlaceBuildingOnPlanet` 0x520ef0, `Colony_FindBuildingSpot` 0x441950, `ColonyGrid_*`, `Planet_AddBuilding` 0x5209d0 (turrets not yet) | `core/buildings.h` | not yet: needs a recording's building lists |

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
| per empire: `InitPlanetData`, `Planet_Colonize` | 1 + 10 each | yes |
| `CreateNewSpy` | 64 on stream 4 | |
| per empire: `Story_ResolvePlanet`, `InitializeEmpires`, `Colony_AddCivilianBuildings` (`Colony_AddPowerPlants`) | | |
| the rest of `InitializeGameSession` | 891 + 16 + 1 | |

### `InitializeGameSession` (0x4bfc00): what it calls, in order

The new game's set-up is the start of every subsystem. Checked from the recorder's
snapshot at the session's seed (`OUTPUT.before`, recorder 2026-12-12) to the first
tick's (`tools/imagediff.py` lists what still differs, by global). In order:

`core/session.cpp` follows it from `InitRandomTable` on, to its end. The recorder
takes a snapshot when the session draws its seed (`.before`) and one when it returns,
before the first tick (`.done`; recordings from 2026-12-12 on). Against the
quick-start recording of 2026-12-12 (80 planets, difficulty 2) all 3,531 draws and
every byte of game state match; `setup_check` leaves out only the C runtime's stdio
state and `Log_Write`'s flush mark. The campaign's story pick (`InitializeCampaign`
with mode 0, `Story_Start`) is not ported yet.

| Step | Ported | Where |
|---|---|---|
| scenario name, UI locks, config defaults, difficulty, `InfoUI_ClearDescriptionLog`, `InfoUI_ResetChartHistory`, player empire | before the snapshot | |
| `InitRandomTable` | yes | `core/random.h` |
| notice colours, `CleanupPlanetData` ×200, battle object ids, per-planet and per-empire counters | yes (notice line strings: screen) | `core/session.cpp` |
| fleets and fleet units arrays, building lists (`realloc_or_array_resize`) | yes | `core/game.cpp`, `core/buildings.cpp` |
| `InitCampaignSettings` (story tables, `LoadCampaignFleetData`, `LoadCampaignValuesData`, `LoadCampaignBuildingData`, `Designs_LoadTxt`) | yes | `core/campaign.h` |
| money, active empires, discovery matrices, peace days | yes | `core/session.cpp` |
| quick start: computer players dropped (GetRandom line 0xac8) | yes | |
| `InitGameSubsystems` (galaxy), empire 3's trade buildings | yes | `core/planets.h` |
| UI flags, `InitializeEmpireResources(1, 0)`, date 12.3.2327 (`Time_DateToTicks`), counters | yes | `core/empires.h` |
| spies: centres, candidates, `CreateNewSpy` per empire (race 5 none) | yes | `core/spies.h` |
| production queues, unit design counts, `UnitDesigns_ResizeArrays` | yes | `core/designs.h` |
| item table from the defaults, empire item status, item strength | yes | `core/session.cpp` |
| unit designs from `g_DefaultMarketData`, `UnitDesign_FitBestEquipment`, `UnitDesign_RecalcStats` | yes (heap: not in the snapshots) | `core/designs.h` |
| `InitializeGameData` (`CompleteResearch`, `Research_UpdateUnlocks`), `InitializeEmpires` (quick start) | yes | `core/research.h`, `core/colonies.h` |
| fleet/tank counters, lab counts, per planet: knowledge reset, colour and looks (6 draws, lines 0xb9e-0xba5) | yes | `core/session.cpp` |
| research, current planet, wormholes, `EffectList_Clear`, radar ranges | yes | |
| UI state, `Design_LoadSlotTypeNames`, `InitColonyView`, `InitMessageAnimations` (`ResetMessageSystem`), `InitMessageSystem` (`Diplomacy_LoadSpecials`), `ResearchUI_InitState`, `Research_UpdateUnlocks`, `InitTrade` | yes | `core/ui_init.h`, `core/messages.h`, `core/diplomacy.h` |
| status texts | yes | |
| `LoadInfoStrings`, `ResetStoryState`, `InitializeCampaign`, `LoadGameInfoStrings`, `SyncGameState` | yes; `InitializeCampaign` only its clearing part (mode 0 picks a story: not yet) | `core/infotext.h`, `core/story.h`, `core/ui_init.h` |
| quick start fleets: per empire `Story_ResolvePlanet`, `CreateNewFleet`, `Fleet_AddOneUnit`, `AddUnitToFleet`; traders (GetRandom line 0xc79) | yes | `core/fleets.h` |
| `InitTaskQueue` (`ProcessAIAgents`: the computer empires' designs; `CleanupGameResources`), `Story_Start`, `InitSpaceBattleData` ×10 | yes; `Story_Start` (campaign) not yet; `InitSpaceBattleData` only for unused battles | `core/ai.h` |
| difficulty 1 extras: `FindEmpireHomePlanet`, `PlaceBuildingOnPlanet` ×16 | yes | `core/colonies.h` |
| `UpdateStarmapBounds`, speed, pause, `Empire_DailyUpdate` | yes | `core/session.cpp`, `core/empires.h` |

Bugs of the original kept here:

- `LoadResearchInfoText` writes an item's second line over its first.
- `InitializeEmpires` passes the empire as the race to `Planet_Colonize`: a quick
  start colony's race byte is its owner's empire number.
- `Colony_AddPowerPlants` reads a building's energy use as an int over the short
  field and the next two bytes.
- `CreateNewFleet` gets the traders' speed 5 from an argument left on the stack by
  the `GetRandom` calls before it; the traders' x is the second of their two draws.
- `Empire_DailyUpdate` sets a diplomacy record's message count to 0 whenever it is
  not 0 (meant: below 0).
- `InitMessageSystem` seeds the C runtime's `rand()` with `time(0)`: the emperors'
  birthdays and ages differ in every game (`Game::wall_clock`; `setup_check` finds
  the recording's time from the snapshot).

Strings and lists the original keeps on the heap are kept in `Game`; their pointer
slots in the image are marked (`Game::heap_pointer`) and compared only for null.

### The simulation tick (`MainGameLoop_Update` 0x4c1140)

Every 50 ms of game time, when not paused and no battle screen holds the game, in
this order (`core/tick.cpp`: `sim_tick`):

| Step | When | Port |
|---|---|---|
| `Time_AdvanceClock` | every tick | ported |
| `Game_HalfYearAutosave` | a new day; on the 1st of months 1 and 7 it autosaves | the day check, the save's resize of the fleet lists (count + 100, `ProcessSaveData`) and `CleanupGameResources` (every save and load ends with it: the fleet and planet unit totals are rebuilt), then the port's own save (below) |
| `RecalculateEmpireEconomy` | a new day with day % 6 == 1 | ported (losing a colony throws) |
| `Empire_DailyUpdate`, `AI_DailyUpdate`, `Espionage_Service`, `ProcessDiplomacyAI` | a new day | ported, with `HandleEmpireDefeat`; `ProcessDiplomacyAI` makes every check and draw of a computer empire's move, but sending the message (`Diplomacy_SendMessage`) or declaring war throws |
| `UpdateTradeTimers`, `UpdateResearch`, `Diplomacy_DailyUpdate` | every tick | ported |
| `InfoUI_SampleChartsMonthly` | every tick | ported |
| `Story_TickTimers`, `StoryMsg_RemoveExpired` | every tick | ported (`core/story.cpp`) with the story pass (`UpdateStoryState`) when no story runs: it clears the 17 trigger flags. A running story, a story queue, timer or message throws |
| `Planets_RepairBuildings` | every tick | ported (`core/grwar.cpp`): damaged buildings on owned planets heal by the repair rate, with their turrets |
| `Starmap_UpdateSimulation` | every tick | ported: movement, radar, production (`OnUnitBuilt`, tanks and their 20 ground groups), traders, colonization, merges, automatic space battles (`StartFleetBattle`, `SimulateSpaceBattle`) and invasions (`StartPlanetInvasion`, `EndColonyGroundBattle`; `core/battles.cpp`, `core/grwar.cpp`); story events (`Story_TriggerSpecialEvent`, `Story_OnSpaceBattleEnd`) run the story pass. Played battles throw |
| `Game_CheckVictory` | every tick | ported (`Game_Win` and the campaign's last-rival story throw) |
| `GrWar_Tick`, `Colony_TickBattleEffects` | every tick, unless a space battle is shown | ported: the self-destruct countdowns and the trim of every planet's object lists each 300 ticks (`CRT_realloc` to 0 bytes flips an empty list's pointer, which the port keeps); the colony view's battle, its effects and projectiles throw |
| `SpaceBattles_UpdateAll` | every tick | only the battle screen (view 0xb) or a network game update the battles: that throws (Phase 3) |

While the player watches a space battle (view 0xb) or their occupied planet (view 3)
only `UpdateGlobalCombatStatus` runs (view 3 also repairs buildings).

Checking the ticks against a recording (the s50 autoplay recording, a computer-played
new game with a snapshot every 50 ticks):

```bash
tools/ig2rec.py tick-vectors REC -o tv.txt --ticks 21700 --snapshots 100 --snapshots-from 3000 --snapshots-every 250
IG2_TICKS=tv.txt IG2_TICKS_DUMP=dump build/port/setup_check --session 3 setup.txt run/game
tools/imagediff.py dump/port.snapT tv.txt.snapT          # .data at tick T, by global
```

Each step must make the original's draws: the stream, the state before, and for
`GetRandom` and `Random_WeightedPick` the range or the weight and running total (a
pick with another weight draws the same and only parts later). `tick-vectors` also
writes the original's fleet records from the snapshots' heap copies
(`tv.txt.fleetsT`, slot + 0x80 bytes); the checker compares them at each snapshot
and prints only the snapshots where some differ. With `IG2_TICKS_DUMP` it writes the
port's `.data` and fleets at each snapshot (`IG2_DUMP_AT=t1,t2` limits that to
those ticks: a long run's dumps fill the disk) and, with `IG2_BUILDINGS_AT=t1,...`,
the building lists before those ticks (the autosaves copied beside the recording
hold the original's). `IG2_DRAWS_AT=t` lists every draw of tick t, the original's
beside the port's (caller, line, stream, state, range), to see where a step parts.

State on 2026-12-13:

- **s50** (a computer-played new game, a snapshot every 50 ticks): all 48,608
  simulation steps of its 49,400 ticks (about four game years) match, every draw
  with its arguments.
- **long2-2** (`newgame-20261212-long2-2.bin`, a snapshot every 500 ticks): all
  137,708 simulation steps of its 138,500 ticks (about 7.7 game years) match. The
  fleet records match at all 276 snapshots and the building lists at all 15
  autosaves. Computer empires roll their diplomatic moves here, but none sent a
  message.
- `.data` matches at every snapshot except screen-side globals (the spy screen's
  order fields, frame counters, the save buffers' sizes) and heap pointers (compared
  only for null).
- Neither game had a battle or a diplomatic message.
- **war** (`newgame-20261213-war.bin`, `IG2REC_WAR=1`, checked with
  `IG2_AUTOPLAY_WAR=1`): all 141,208 simulation steps match, with its automatic
  space battle at tick 109,092.
- **war2** (`newgame-20261213-war2.bin`, `IG2REC_WAR=2`, checked with
  `IG2_AUTOPLAY_WAR=2`): all 16,449 simulation steps match, through space battles,
  invasions of undefended planets, captured buildings' research, an empire's
  defeat and a computer empire's cease-fire offer (the diplomatic message chain).
  The original's recording stops in tick 17,241.
- **war3** (`newgame-20261213-war3.bin`, `IG2REC_WAR=2`): all 111,008 simulation
  steps match, through a fortress destroyed in an invasion (tick 14,091) and an
  automatic ground battle against defenders (tick 14,776, `SimulateGroundBattle`
  with `GrWar_DamageTarget` and the damage chain).
- **war4** (`newgame-20261213-war4.bin`, `IG2REC_WAR=2`): all 141,808 simulation
  steps match, with an accepted exchange between computer empires (tick 72,292).

### Saves (`core/save.h`)

The port's saves are its own format: the memory image (zero runs packed, about 1.9
MB a file) and every heap object `Game` holds. They are exact: a loaded game goes on
step for step as the saved one. `IG2_SAVE_AT=t1,t2,...` makes the checker save
before those ticks' steps (to `IG2_SAVE_DIR`, default `run/`), throw the game away
and load the save into a new one opened on the game folder; the rest of the run
then checks the loaded game. war3 with five reloads (one on the tick of its ground
battle) and war4 with six (one in its diplomatic exchange) match every step, and
war4's snapshot comparisons are byte for byte the same as without reloads.

The half-year autosave writes `save24.ig2save` with the original's title
("Autosave 2329 7 1") into `Game::save_dir` (the checker: `IG2_AUTOSAVE_DIR`), after
`CleanupGameResources`.

### The original's saves (`core/original_save.h`, `tools/convert_save`)

`convert_save` turns a save of the original (`saves\save<N>.sav`, formats 82 to 106)
into a port save. It loads it the way the original does (`ProcessGameSaveLoad` mode
1): a new session with seed 0 (`InitializeGameSession(0, 5)`), then
`ProcessSaveData`'s blocks with every format check, then `CleanupGameResources`.
What the original's load leaves out stays out (stale unit slots, turret values, the
battle loss lists; ig2source `docs/network-and-saves.md`, "What a load does not
bring back"). It needs the original's game folder, which the session set-up reads.

```bash
build/port/convert_save run/game run/game/Saves/save12.sav run/converted/save12.ig2save
```

```bash
build/port/convert_save run/game --info run/game/Saves/save*.sav
```

Checked against recordings that start with a load ([to-trace.md](../docs/changes/to-trace.md), 20):
after the slot 12 load the whole image at the first tick is the original's (screen
state aside), the slot 1 load keeps step for 1,315 simulation steps (to a building
the player placed on the colony screen), and a converted autosave of war4 matches
the port's own autosave of that tick in every heap list. All 2,901 original saves on
disk convert. The checker loads one with `--load`:

```bash
IG2_TICKS=tv.txt build/port/setup_check --load SAVE.sav setup.txt run/game
```

(`setup.txt` from the load recording; without its `.before` the whole load starts
from a new game.) `save_compare GAME_DIR A.ig2save B.ig2save [PREFIX]` lists where two
port saves differ (`PREFIX.a` / `.b` are the images for `tools/imagediff.py`), and
`IG2_LOAD_AT=t:FILE` makes the checker switch to a save before tick `t`.

### Starting from a recorded snapshot (`setup_check --state`)

A recording made with `IG2REC_STATE=1` holds, with each snapshot, the game's save
blocks and the heap a save leaves out. The checker can start from any of those
snapshots and check the ticks after it, so a human-played session can be checked
from any point (the player's commands are not ported yet: the checker names each
command type it meets, from the tick vectors' `P` lines):

```bash
tools/ig2rec.py start-state REC -o s2000 --tick 2000   # s2000.tick, .blocks, .data, .heap
tools/ig2rec.py tick-vectors REC -o tv.txt --snapshots-every 500
IG2_TICKS=tv.txt build/port/setup_check --state s2000 run/game
```

`load_recorded_state` (core/original_save.h) reads the blocks as a load does, from a
new session, then lays the snapshot's `.data` and the heap copies (fleets, ground
objects, member hit points, loss lists, proximity grids) over the game. Checked on
an autoplay war recording from four starting ticks to its end
([to-trace.md](../docs/changes/to-trace.md), 21).

A new port game still lacks some start-up data the original sets
([to-trace.md](../docs/changes/to-trace.md), 22); `open_game_dir` now loads the
auto-build lists (`AutoBuild_LoadLists`, `autobuild_load_lists`).

Checking against a recording that starts a new game:

```bash
tools/ig2rec.py setup-vectors REC -o setup.txt   # also setup.txt.data (first tick) and setup.txt.before
build/port/setup_check setup.txt run/game                 # galaxy steps, from the settings
IG2_DUMP=port.data build/port/setup_check --session 3 setup.txt run/game   # the whole session (mode 3: quick start)
tools/imagediff.py port.data setup.txt.done               # what still differs, by global
```

`setup_check` reads the original's data files from the game folder (the port reads
them the way the original does: `Data/*.dat`, then the language folder, then
patches). After each ported step it checks the number of random draws against the
recording, then the step's results against the first snapshot.

Building needs zlib (for the archives) besides SDL3.

