// Scenario_LoadFile (0x52c817) and Scenario_StartSinglePlayer (0x4cab10): the .scn
// files of the single-player scenarios (the .dsc list of the main menu), the
// campaign's missions and the tutorial.
//
// A .scn is a text file of "key values" lines (ig2source docs/text/scenarios.md has
// the keys). Each line: leading blanks and ',' dropped, then trailing chars below
// 0x20 (signed: bytes 0x80-0xff at the end go too), then the keys are tried in one
// fixed order, each as a case-blind prefix followed by the line's end or a blank. A
// matched key's rest is the line after the key and one char. A line no key matches
// is skipped. The readers skip blanks and ',' and take the run of digits / '-' (and
// '.' for floats); an empty run gives the default (0; 1 for the unit counts).
#pragma once

#include "core/game_fwd.h"

#include <string>

namespace ig2 {

// Scenario_LoadFile (0x52c817)(name, keep): reads the .scn into the game. With keep
// == 0 the spy counts, the design counts (40 each) and the relation matrix are reset
// first and every key is read; with keep the keys of the first and third parts
// (the game's state, the fleets and relations) are skipped (their rest is tried on
// the following keys), so only the planets, buildings and story keys count. After
// the file: the production queues' ids, the turrets of the built buildings, the
// budgets, the spies' races (11 -> 4, 5 -> 7), Planets_RelocateAllBuildings, the
// research of the items with no tech level, Research_UpdateUnlocks and the economy,
// with "tervredesign" the computer designs refitted, and the designs named after
// their hulls (not in Hungarian).
// False (g_Scenario_LoadError set: "Error in line N: ...") on a missing number of
// pazon, pTank, Fleet, fAzon, fTank, fShip, Nehezseg or a fleet left empty.
bool scenario_load_file(Game& game, const std::string& name, bool keep);

// g_Scenario_LoadError (0xa9d4d0, a CString)
const std::string& scenario_load_error(const Game& game);

// Planets_RelocateAllBuildings (0x521070): every building of an owned planet is
// taken off and put back on the nearest free spot of Colony_FindBuildingSpot from
// its place (built, no damage).
void planets_relocate_all_buildings(Game& game);

// Scenario_StartSinglePlayer (0x4cab10)(file): a single-player game of 8 major
// empires, all computers but empire 1 (the player), races as Skirmish_StartGame's
// except empire 17 (race 2); InitializeGameSession(time, 1); then the .scn (a
// failed load is GameAssert "Scenario load failed" + the error: thrown here); the
// discovered empires are met; the scenario's planets get the fixed starmap view
// values; speed 1, paused; items 89, 124 and 159 unresearched and unknown and item 147's
// second prerequisite set to 7.
void scenario_start_single_player(Game& game, const std::string& file);

// InitializeCampaign (0x5d33a4)'s campaign part (gameMode 0; the clears are
// initialize_campaign_clear): the race's story (the config's "storyline", else 3 -
// the registry's Fable<race> when set, else GetRandom(5, 1, the race's story count),
// story.cpp line 0x50c) and map (the config's "storymap", else GetRandom line
// 0x518; out of range: the original's assertion, thrown), Scenario_LoadFile(
// "scenario\\<map>.scn", keep 1) (failed: thrown), story variables 4001..4003 =
// the story's position, the map and the story id, g_ScriptVar_LastLoadID = the map;
// two GetRandom(5, 0, 1) (lines 0x532, 0x533) mirror the map in x and y; the race's
// fixed story planets must resolve (else the original's assertion, thrown); the
// player's planets get buildings 2 and 6 (race 2: also 0x32 and 0x34) built;
// Galaxy_NameStarSystems; races 1 and 2 protect the Krahen, 2 and 3 the Solarians.
void initialize_campaign(Game& game);

// Tutorial_StartGame (0x4cb800)(number): the empires as Skirmish_StartGame's, all
// computers but empire 1 (the player); InitializeGameSession(time, 1);
// Tutorial_LoadScenario (0x64f1d0): Scenario_LoadFile("tutorial/scn/tutorial<n>.scn",
// keep 0) (failed: "Scenario load failed" + the error, thrown); paused. The debug
// story start (init's "story") is Story_Start: not ported. The caller then runs
// Tutorial_StartScript("main", number): not ported.
void tutorial_start_game(Game& game, int number);

// Scenario_JoinDescription (0x4ca210)(entry): the entry's
// description lines (up to 10) that are not empty, each followed by a blank unless
// it ends in one, into g_Scenario_DescriptionText (game.scenario_description; the
// image slot 0x9d37f8 marked).
void scenario_join_description(Game& game, const std::string (&desc)[10]);

// InfoUI_AddScenarioDescription (0x4ab380)(text, colour, #1, #2):
// the info screen's description log (g_InfoUI_DescriptionLog, 200 lines of 0x2c
// bytes: +0 colour, +8 text) gets an empty line, the header "<text 9/3/13>:" in
// colour 1, then the text (#1, #2 replaced by the two strings) wrapped at 33 chars on
// blanks, in `colour`. Bugs kept: the lines are counted with the next line starting
// on the blank and written with it starting after the blank, so the count can be
// short and the last lines go past the log's end; a word over 33 chars is the
// original's GameAssert (thrown here).
void info_add_scenario_description(Game& game, const std::string& text, int colour, const std::string& one,
                                   const std::string& two);

} // namespace ig2
