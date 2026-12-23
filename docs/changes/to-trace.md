# Things still to trace

Open questions found while making replays match. Each entry says what is seen, where,
what is known, and how to go at it. When one is solved, move what was found into the
file it belongs to (game.md, saves.md, ig2source `docs/bugs.md`, ...) and delete the
entry here. Started 2026-12-12.

What somebody has to play in the original to settle these is in
[to-reproduce.md](../to-reproduce.md).

## Replays

### 1. Ground state differences between a reference and its replays (highest priority)

Script version 14 makes replays follow the recorded main-loop passes and version 15
the recorded clock; slot 6 (a 4,797-tick reference): no draw differs, two replays are
identical, and 4 ticks of ground state differ from the reference. What is left:

- **Unit flags at tick 2,717 (planet 92):** after the landing click the reference's
  units have +0x188 bits 0x260 set, the replays' not; +0x150 differs. Click handling
  on the colony screen.
- **Drag selection at tick 4,757 (planet 91):** a left-button drag on the colony
  screen selects other units than the reference's (objects 4-6 differ). Before
  version 15 the two replays also picked differently from each other; now they agree.
  Selection hits units by their drawn position (scene objects and camera, not held).
  The player's habit (2026-12-12): right-click the landing spot, then at once drag a
  box over it; nothing is selected while the units are still coming down, small
  circles appear at their landing places, and on release every unit that has landed
  is selected. So the release takes the units inside the box in that frame, and the
  landing drop (+0x264..+0x26c) advances per drawn frame: how many have landed at the
  release depends on frame timing, which a replay does not repeat exactly.
  How: find the selection code in `Colony_HandleInput` / `HandleGroundWarInput`,
  record which units the release selected (as the landing cell is recorded) and
  hand that over.
- **Colony background (ground record +0x8d4) at ticks 1,379 and 3,366:** re-picked
  with the weather in `RecalculateEmpireEconomy` (0x45fc90), `rand() % 20 + 1` steps
  from `g_ColonyBackground_Cursor`; the pick skips the planet on screen when
  `g_Starmap_CurrentViewMode` is 1. Only drawing reads it.
- **Tools:** `ig2rec.py held --fields`; `scratchpad/heldbad.py REF REPLAY` (each
  differing field, before / reference / replay); `scratchpad/passes.py` and
  `scratchpad/inputs.py REC TICKS` (passes and messages); `IG2REC_TRACE_TICKS` for
  `field:` notes.
- **Note:** the slot 6 reference is a replay of the 2026-12-11 recording, which has no
  held state and leaves it at tick 2,902; each reference run plays on from there (the
  last ones all went the same 4,797-tick way). A fresh recording would give a fixed
  reference.

### 2. (solved 2026-12-23: the slot 6 runs' crash is the original's move-order bug)

- The crash at 0x463259 is command 0x22 (move a ground group) in
  `ProcessColonyViewCommands`: it reads the group's flags before it checks that the
  slot is used, and the slot is empty (ig2source `docs/bugs.md`, Ground battles). The
  earlier 0x463482 is command 0x24's read of the same pointer, for a slot past the
  used list (leftover bytes before heap blocks were zeroed). The CRT addresses on the
  stack (`free`, `operator_delete`, 0x466c64 in `StringDestructor`) are stale words,
  not frames. So a run does not crash because the script ends: it ends at 4,797
  ticks because it crashes there, on a recorded move order for a group that the
  replay's ground battle does not have after the drag selection of tick 4,757
  (entry 1). It goes away with entry 1.

### 3. Slot 2 runs split at tick 93,974

- Replays of the 86-minute slot 2 session now all go the same way (version 15: the
  clock follows the recording): through tick 93,973, then the planet 87 ground battle
  forms other unit groups than the original. Cause: the planet 62 space battle's
  leaving glide (tick 87,744) ends two ticks late, so the colony screen opens two
  ticks late. The original drew about three times per tick, at clock values between
  the ticks, and the glide took its start from one of those draws; the recording is
  format 4 and has no pass clocks, and a replay draws once per tick at the tick's
  clock. Made-up passes (two frames each, clocks 10 ms a frame before the tick's) fixed
  that exit but opened colony screens a tick early elsewhere (tick 1,521), so they
  were dropped. Not fixable from this recording; a new one has pass clocks. Kept:
  `run/game/recordings/x7s2a.bin` (a real-clock run that matched all 103,513 ticks).

### 4. Old user recordings past their first ground battle

- The slot 1 sessions of 2026-12-11 cannot be replayed past tick 125,066 (planet 92):
  they have no held state and no reads past lists. Not fixable after the fact; a new
  recording replaces them.

## Game bugs, only partly known

### 5. (solved 2026-12-23: an unset post is never read)

- `GrWarAI_ReturnGroupToPost` (0x43a940) reads a group when a member's post (+0x24c)
  is above 0, else a building. Nothing ever writes a post above 0:
  `AI_AssignUnitsToGroups` is the only writer, and it always writes minus a building
  slot (0 for a turret of a building that is not a post). A post above 0 could only be
  leftover heap memory (the 0x01010101 and 0x09090909 seen before the recorder zeroed
  new blocks), and those units are never sent back to a post:
  - the post read only runs for an empire on the defence (tactic 6), for its AI groups
    1..4;
  - a tactic round starts by clearing the AI group (+0x248) of every live unit and
    then assigns them; under tactic 6 every tank and turret that gets a group 1..4
    gets its post in the same pass;
  - units made later (`AddTankToPlanet`, `AddTurretToPlanet`, a split-off member)
    start in group 0, which is never sent back;
  - the only units that keep a group across a new round are the ones that are not
    live at its start (flag 2, 0x40000000, or not placed yet). Of those, only a
    destroyed turret comes back (healed by `DistributeDamageToGroup`), and a turret
    is only grouped under tactic 6, with its post set then. That post may name a
    building slot that has since changed; it is still a building.
- So the hook (format 8) can stay silent, and with zeroed blocks an unset post would
  be 0, building 0, which no path reaches either. The port keeps the group branch for
  converted saves.

### 6. How long a click can wait before it is carried out

- A space battle move order for a cleared battle crashes the game (now dropped by
  the recorder). In normal play the window is the time between the click and the
  command being carried out, in single player and over a network. Not measured.

### 7. (solved 2026-12-23: only the particles' leftover bytes are read)

- The particles' life (+0x2c) is one of the unset fields: the effect loops count it
  down and free a particle at 0, so a leftover value cuts it short (with the zeroed
  heap it is 0 and never matters). The building table's unset entries are entry 0
  and the slots past the used count, which no loop reads (ig2source `docs/bugs.md`,
  "Saves contain leftover memory"). Tracing this showed the port had no particles at
  all; it has them now (frontend.md, "The ground battle's particles"). Left: their
  positions are 0 in the port, so a port save writes 0 where the original has them.

### 8. Three save values that differ between a reference and its replays

- Save blocks 197 and 198 (floats, e.g. 13.25 against 21.7) and 2001 (an int, 4
  against 11) near the start of the save. Two replays agree; the reference differs.
  Not identified: map the blocks to `ReadWriteSaveData` calls (`scratchpad/savenp.py`).
- 2026-12-23: the saves and `savenp.py` are gone, and a block's number depends on the
  save's contents (the story pairs, fleet and unit lists come before most blocks), so
  the numbers cannot be mapped without the saves. `convert_save` now lists every
  block with `IG2_SAVE_BLOCKS=1` (number from 0, file offset, length, and the address
  of a block read straight into memory): with a new reference/replay pair, diff the
  two saves' blocks and look the numbers up in that list. In a free game without
  stories (save1, save10) blocks 196..198 are `g_WormholeCount`, the wormhole records
  (0x99c4a0, 0xa8 bytes: the ends' coordinates are floats) and
  `g_FleetWaypointCount`; whether those are the ones is not known.

- **Loading from the main menu's Load (2026-12-21), solved: a fault of the recorder.** With
  `IG2REC_STATE=1` (run.sh's default for played games since 2026-12-20) the recorder writes the
  state with its first snapshot by calling `ProcessSaveData(2)`. The menu's Load runs a tick with
  the active flag set but no session set up yet, so `g_GameInfo_ActiveCount` and
  `g_GameInfo_ActiveMax` were both 0 and the assert (save.cpp line 429,
  `GameInfoMut<GameInfoAlloc`) stopped the game. No save file and no CD video was involved. The
  recorder now writes no state while the limit is 0. Checked on a copy of the game in Xvfb: the
  old DLL stops with the assert at the click, the new one opens the Load screen, and save6
  loads and plays from it. `run/game` has the new DLL (the old one: `binkw32.dll.2026-12-20`).

## Names and memory not settled

### 9. (solved 2026-12-23: `g_Planet_BuildingSlotsAlloc` is the highest slot index)

- n per planet: `realloc_or_array_resize` mallocs n + 2 entries and stores n,
  `Planet_AddBuilding` uses slots 1..n, the save writes entries 0..n. ig2source
  names.csv (b06000b) and `recorder/ig2.h` say so now.

### 10. Memory the zeroing does not cover

- The grown tail of the CRT's `realloc`, direct `HeapAlloc` calls, and the stack.
  If a run-to-run difference turns up in a field none of the holds cover, check
  these. (Zeroing the stack every tick made runs differ more: `IG2REC_STACK_FILL`.)

## The port's new-game set-up

### 11. Set-up paths not yet checked

- The recorder's `.done` snapshot (2026-12-12) settled what the first tick changes:
  the quick start at difficulty 2 and at difficulty 1 (with its second colony;
  `newgame-20261212-d1-2.bin`, `IG2REC_DIFFICULTY=1`) match byte for byte, every
  draw too. Not yet checked against a recording: the campaign (mode 0: story pick, `Story_Start`, neighbours' home planets), network
  games, and `HandleEmpireDefeat` (an empire without planets).

### 12. (solved 2026-12-23: the designs match the original's at every saved snapshot)

- `g_EmpireUnitDesigns[empire]` points to heap arrays the `.data` snapshots do not
  hold, but each `--state` snapshot's `.blocks` is the original's own save, designs
  included. `IG2_SAVED=PREFIX` (setup_check) loads `PREFIX<tick>.blocks` at each
  snapshot that has one and compares the heap state with it: every empire's design
  count and designs, the fleets and fleet units, the building records, the story
  lists, the info lines, the notice board and the fleet waypoints. freegame from
  s1200: all match at ticks 1,200, 64,800, 102,000, 148,800 and 178,800 (1027 designs
  at the last; in the original 173 designs were added and 59 changed between the
  first and the last). The other vectors have a `.blocks` only at their start.
- It found one difference, now fixed: a fortress removed by the loss of its last
  turret kept a leftover damage of its own type's hit points in the free slot, where
  the original reads the type again and leaves type 0's (frontend.md, "The heap
  state against the original's saves").

## The port's simulation tick

### 13. (solved 2026-12-23: the queued sends are the next step's commands)

- In single player the outgoing buffer is the command queue: `Net_AdvanceStep` runs
  the next step's commands from it, so a 0x1b or 0x41 the simulation queues does act,
  one step later. That is how the player's emptied fleet goes (a human's fleet is not
  deleted where it empties). The recordings carry these commands, so the checks
  always ran them; the port's own game now sends them (frontend.md, "The
  simulation's own commands").

### 14. The half-year autosave's other side effects

- `ProcessSaveData` (save.c 82) in write mode resizes `g_Fleets` and `g_FleetUnits`
  to count + 100 (ported). It also rebuilds the mission, story history, pending-story
  and viewed-message arrays and the wormhole emitters; whether writing leaves any of
  that changed is not checked yet (`.data` matches after ticks 6,242, 15,242, but
  the heap lists are not compared). Since 2026-12-23 `IG2_SAVED` compares the
  story lists, fleets and waypoints with the original's later saves, and in freegame
  they match at all five; freegame has no story, so the story lists there are
  empty. A story recording with more than one `.blocks` would check them.
- Every save and load ends with `InitGameVariables` (UI timers only) and
  `CleanupGameResources` (save.c 935), which rebuilds every fleet's and planet's unit
  totals from the ship and tank lists. A fleet's tank strength (+0x68) is a running
  sum of truncated `sqrt(hull × firepower) × count` terms, so the rebuild can differ
  by one from the running total: in long2-2, fleet 1 went from 20 to 21 at the
  autosave of tick 87,242. Ported (the port's autosave runs the rebuild). Saving a
  game can therefore change a fleet's strength, and with it the AI's war targets.

### 15. The original stops in the war2 recording

- The `IG2REC_WAR=2` recording of 2026-12-13 ends in the middle of tick 17,241 with
  no error in the recorder's log. Whether the game crashed there (and on what) is
  not known yet. The port now matches every step before it (2026-12-13), so the stop
  is not a divergence the port can show; the recording's last tick would have to be
  replayed in the original under a debugger.

### 16. The computer barely expands in an autoplay game

- In the autoplay recordings each empire holds only 1-3 planets after years and the
  empires seldom meet: in the first war recording only empires 4 and 5 met, and they
  fought once. This is the original's behaviour (the port matches it), not a
  recorder effect that is understood: why the computer explores so little here is
  not traced. `IG2REC_WAR=2` works around it for battle recordings.

### 17. `crc.!` after every text read

- Every `text.dat` entry stores CRC 0, so each compressed read logs a "CRC error"
  to `crc.!` and carries on. The file only names the last file read; it is harmless.

### 18. Automatic ground battle paths no recording has run yet

- war3's one automatic ground battle with defenders (tick 14,776) matches, but it
  cannot have used every weapon. Paralyser, Manipulator, Detonator, Devastator, pod
  strikes, mines (explosions), fortress turrets and building damage
  (`DistributeDamageToGroup`, its healing branch) were ported from the machine code
  and are not yet confirmed by a recording. A battle in the colony view throws
  (its effects draw `rand()`).
  (Set off by the player in the colony view, the Detonator, the Devastator and both strikes
  are confirmed since 2026-12-22, by campaign2-end; the automatic battle's use other code.)
- A design cancelled or sold while a planet has tanks of it: `GrWar_SwitchGroupsToDesign`
  and `GrWar_DeleteUnitEntry` were ported from the machine code on 2026-12-23
  (frontend.md, "A planet's ground groups when a design is cancelled or sold"); no
  recording has run either yet.
- The float steps assume the x87 runs at double precision (53 bits). Every damage so
  far has matched; a recording with the Paralyser's `members × 40 / members` chance
  would test a division.

### 19. The story scripts

- **The engine is ported** (2026-12-19, `core/story.cpp`, read in the asm):
  - UpdateStoryState's pass: the module order, then its own scripts.
  - UpdateStoryState_Tail: the trigger flags; "just started" lasting one pass; the end
    queue, the pending starts and the research-done queue, each worked off with a pass
    of its own.
  - The helpers Story_Start, Story_IsRunning, Story_JustStarted, Story_WinMission (every
    end action; 0xc is an assert), Story_AddEndAction, the timers, Story_GetVar,
    Story_IsSpecialEvent and Story_GetValue.
  - The mission, pending, end-queue and history lists live in `Game::story_lists`.
    The image keeps their counts and heap markers.
- **Every single-player story has its script (2026-12-22).** 42 were ported by hand as the
  recordings reached them (`core/story_scripts.cpp`, listed below). The other 163 are
  translated by `tools/storydec.py` from the original's machine code
  (`core/story_scripts_*.cpp`, one file per original module), with what it cannot
  translate filled in by hand: records built on the stack (185, 230, 231, 310, 801), the
  ground units of 808 and 850, a switch (839), the Hungarian adjectives (824, 835).
  - Checked: the tool's versions of 39 of the hand-ported scripts replay campaign2 (84,245
    steps) and freegame (120,294 steps) without a difference.
  - **Not checked against the original:** the 163 themselves; none runs in a recording.
    `story_check` ran about half of their lines (random play, sanitizers) without a
    crash. Every event and choice without a recording is listed in
    [stories-to-record.md](../stories-to-record.md).
  - Still missing: the network stories 1001..1006 (a running one stops the game); videos
    and speech are only logged.
- **The engine's hooks around the stories (2026-12-22)**, read in the asm, not seen in a
  recording: a fleet through a wormhole, special events 0x12 and 0x14, expired messages,
  the forced ground battles (0x328, 0x32e, 0x338), story 0x6c's two battle set-ups, the
  shielded planet, an earthquake's start and end, a building's strength from story values
  0x5fb and 0x60f, a story's own spy missions (StoryScript_story_01 / _02), a colony
  whose last building goes (Planet_ChangeOwner to 0), the last rival (story 0x195).
  - Guess to check: the success value a killed story spy's report shows is stale stack in
    the original; the port gives 0.
- **The scripts ported by hand** are the stories that run in the story save (slot 11/12, the
  Solarian campaign start) and in campaign2:
  - 400 and 401: the campaign's own stories.
  - 6: a planet turns rebel. 10: grow a new colony in time. 118, 179 (0xb3),
    181 (0xb5), 199 and 242 (0xf2).
  - From the campaign2 recording (2026-12-21): 4 (the virus ship), 137 (0x89, an
    unexplored planet that gives a research) and 176 (0xb0, mercenaries for 3,000 a
    year).
- **The world helpers** are in `core/story_world.cpp` (2026-12-19, read in the asm):
  - Planets: Story_ResolvePlanet, the starting buildings and tanks, owner changes,
    Story_UnhidePlanet, Planet_AddInfoTag, FindBuildingByType.
  - Fleets: Story_ResolveFleet, Story_NewFleet (every placement mode: < 0, 1 with
    FindNearestPlayerObject, 2, 3, 4), CreateFleet, the fleet.txt fill, adding ships
    and units, the orders (to a planet, to a fleet, idle), FailStoryEvent and
    SuccessMissionObjective (the fleet sails off).
  - Messages and objectives: Story_NewMessage, Story_SetMessageParam,
    SetEventParameter, SetObjectDiscovered, UpdateMissionObjective,
    HighlightMissionObjective, FailMissionObjective (with GameInfo_AddActive and
    GameInfo_Remove).
  - Others: SetEventStatus (an empire picked), SetDiplomaticState,
    Story_FindNearestEmpirePlanet, Story_PlayerFleetFirepower,
    StoryTimer_DaysLeft.
  - Story_NewFleet's globals: 0xba2480 is the distance and 0xba2484 the angle
    (Ghidra's names had them swapped).
- **Slot 12** (from its tick-1200 snapshot, with `IG2_UNITS`): every step matches
  to tick 73,251 (2026-12-19), 10 ticks into the last battle of the recording
  (which then stays on the battle screen to its end, tick 199,000, about 1,200
  steps more). GrWar_DamageTarget's PlayRaceSpeech (tick 59,705) is still a stub.
  - **open, tick 73,251**: the player's one ship (class 4, design 44, group 1: template
    row 16, radius 0.0025) against 12 pirate ships (design 3) and their 60 wings. In
    the original wing 59 closes in (Fighter_AI_Update's -100..100 draws, 0x57f72c)
    one frame after the port has it at 30.10 and at 29.50 from its target, against a
    reach of 22.56 (0.0025 * 1024 + 20). Every draw before matches, the 17 fire draws
    (dist < 35) included, so the distances are likely the same and the original's
    reach is 29.50..30.10 (a radius of 0.0093..0.0099, in no template row), or its
    target is elsewhere (its ship moved). Fighter_AI_Update, Fighter_Steer,
    Fighter_PickNearestShip, FighterGroup_Update and Vector3Distance were compared
    with the disassembly and agree; the recording has no battle objects to compare.
    The player's ship stays at its formation cell (0, -27) in the port. Since
    2026-12-20 the recorder copies every space battle's objects, wings and shots at
    each step (`IG2REC_BATTLE`): a new recording of such a battle and
    `IG2_BATTLE_DUMP` + `tools/battle_diff.py` give the first differing field.
  - story 816 (0x625170), a pirate planet from fleet.txt, and story 403 (0x63d61a), its
    four guards (patrol on 8 points 60 around it every 30 days, a weighted chase of a
    player fleet within 50, a lost guard back every 150 days).
  - setup_check: a fleet snapshot the recorder wrote several times (slot12's 73,200:
    105 copies while the tick stood in the battle) is read up to its first copy only.
  - a script's failed check (LogCheckError, then a CStdString thrown with the mission
    id) lands in the script's own catch funclet: Story_WinMission(0, 1), then the next
    script (StoryCheckFailed in story_run_scripts); story 181 at tick 64,329.
  - Story_OnPlanetInRadar (0x5dd6da): the radar trigger and UpdateStoryState(1).
  - story 102, an escort (0x5eb014); its battle pulls in the player's fleets as 821's
    does, without NoPlayerRetreat (story_pull_player_fleets).
  - the virus: UpdateStoryState's daily check (0x641338), Planet_TryInfectWithVirus
    (0x524540, stream 8 inline), Planet_CureVirus (0x524210), the hospitals' info tag
    0x65 (Planet_UpdateProblems) and Planet_ChangeOwner's cure.
  - story 820, the pirate base (0x625a5a), with Story_TagPlanet (0x5d8f66),
    Story_SetPlanetRadarAlert (0x5d9021), FindPositionForNewPlanet (0x5d68ef),
    FindNearestPlayerObject (0x5d672a) and Story_GroundBattleEnded_At (0x642360).
  - story 821's AddFleetToSpaceWar loop runs to g_FleetUnitCount over g_Fleets: past
    the array (an original out-of-bounds heap read); the port takes those as not the
    player's.
  - SpaceBattle_LeaveView's story draws are logged as screen-frame draws (phase 1, view
    11) before the step; the port makes them at the step: the checker holds them.
  - story 150, a virus (0x5f5d2f), with Planet_InfectWithVirus (0x5244f0).
  - the slot12 recording logs no screen-phase draws but stream 12's: the spy screen's
    EstimateSpyEvadeChance (1000 trials, 3000 stream-0 steps with one counter-spy) at
    ticks 49,303, 49,424, 49,549, 68,047, 68,165 and 68,272 is taken over by the checker
    (stream 0 that many generator steps on, view 7, no stream-0 draw in the step). These run before that:
  - story 6 to its end, and story 10's colony goal;
  - 401's Story_GiveRivalsFleets, and the end actions 2, 4, 6 and 10;
  - story 23 (0x5e859e), from tick 22,708: a pirate fleet 0xe7 runs from the
    player's planets and fleets, and an escort 0xe8 comes for it;
  - story 179's mercenary fleet, bought at tick 26,650 (message 0x6ff, answer 2;
    "Eris Lucan"), placed by Story_NewFleet mode 1 after four tries.
  - story 22 (0x5e7dc7), from tick 28,790: the nearest unseen story planet
    (Planet_DistanceToEmpire 0x5d985a, which skips the last planet), 20,000 when
    the player gets there first.
  - story 680, the human campaign's line (0x1a91..0x1a97 timers start 0x326,
    0x334, 0x330, 0x327, 0x358, 0x359 and 0x35a; 0x35a's end wins), with
    SetSpecialEmpireStatus (planet 0x1fe0 to owner 10, then unhidden), and story
    501's seven timed messages 0x2166..0x216c.
  - story 854, the police revolt (0x630480), from tick 34,029: every 80..180 days
    the player's known planet with 5+ tanks and more people than police * 5,000
    and barracks * 7,000 (most tanks) loses one or two ready groups to owner 10,
    each design copied to a new owner-10 slot; the game pauses on the colony
    screen. At the battle's start each player group sits out (flag 4) unless
    rand(1..100) <= police * 5,000 * 80 / (people + 1), clamped to 25..75.
  - StoryCheckSpyCaught (0x5dcc1a) in GrWar_UpdateUnitGroup: a player group not
    busy attacks the nearest enemy (3 in 100), or a building (1 in 100, nearest
    by cell, a reservoir draw within 6 cells), else 5 in 100 clear 0x900.
  - story 170, a technology offered (from tick 40,728): CountAvailableMissions
    (0x5da12f, a reservoir draw over the categories with an item open) picks it,
    half its cost now (0x6a5) or at most that later (0x6a6); buying calls
    Research_SetStatus (0x5da3c6) with 5. Its answers have not come up here yet.
  - story 806, the mafia (0x62001c; Ghidra's decompile hides the arguments, read
    from the asm), from tick 41,819: a stream-0 RandomPick (Random_Range(stream, 1,
    total) <= weight) picks the player's planet; its buildings are marked (+0x19
    bit 4) two at a time on stream-5 picks; two working unmarked barracks end it
    with research 0x75..0x78 (else 0x71..0x74) done. With Planet_SetStoryLocks
    (0x5d8c4c), Story_RemovePlanetID (0x5d8bd7), Story_PickByDifficulty (0x642760),
    Planet_AdjustMoralePenalty (0x5d9817), and Story_WinMission's end action 8
    (the locks off; SetStoryLocks adds an action 8 again, which stays).
  - story 821, the pirates and the player's trader (0x625f08), ported ahead (from
    tick ~50,987): Story_FleetArrivedAtPlanet (0x642420), ActivateMission (0x5d8676:
    Fleet_SetOrder 1 to a planet), Story_SpaceBattleStarted_StoryFleet (0x642250),
    Story_SetFleetNotTargetable / Story_SetFleetStoryMark (+0x53 bits 1 and 0),
    Distance2D_Rounded (0x641ec0) and AddFleetToSpaceWar (0x5dc45c).
  - tick 44,015: the spy screen's ProcessSpyUIAction draws GetRandom(0, 1, loyalty + 3)
    (and GetRandom(0, 1, 2) for fates 5 and 6) before it sends the player's 0x4a for a
    caught spy; the recording has no draw for it (stream 0 one step on in a paused
    tick), and the command's P line follows that tick's T line. setup_check looks ahead
    from each T line for such a P line and draws (unless the tick's D lines have them:
    the freegame recording logged them as phase-0 draws from 0x595154 and 0x5951b9).
  - story 134, an uncharted planet (0x5f1571), from tick 47,053: Story_RevealNearestHiddenPlanet
    (0x5d5b3a: of story planets 11001..11015 the player does not know, the nearest to
    Empire_GetKnownPlanetCentre 0x5d74e9) and its end at the player's fleet's arrival.
  - story 22's arrival check read 0xba247c (the target fleet's story id, mode 2 only)
    where the original reads g_StoryTrig_ArrivedTarget (0xb986c8): its reward was never
    given; found at tick 48,555 (the original's story message set speed 1).
- **The colony screen places the ground groups it shows** (InitializeColony3DScene,
  UpdateGroundWarObjects): +0x1dc is the height under the scene's terrain, not
  the simulation's (90 where the simulation has -8.99 on planet 66), and shots
  aim at it. The port's simulation keeps its own. tick-vectors now writes `U
  planet slot x y z` from the held groups, and `ig2rec.py unit-heights` writes
  them with ticks for `IG2_UNITS` (old vectors). The checker takes the height
  where its group stands at the same x, y. Without it slot 12 parted at 34,153
  (one shot from z -19 instead of 80 landed two updates late).
- **Answering a story message is a screen action too.** MessagesUI_ChooseAnswer
  calls Story_OnMessageAnswered, then appends the answer to the record's list
  (g_StoryMsg_AnswerCount 0x9f3d28 + i * 0x54, the answers from +4).
  - `tick-vectors` now writes those lists.
  - The checker calls Story_OnMessageAnswered for each answer added, before the
    next line that is not a W or D line.
  - The story's draws on the screen (phase-0 D lines from callers 0x5d0000..
    0x650000) are held until then. The port then makes them, and the checker
    compares each stream with the state after the recorded draws. With no answer,
    they are stepped as recorded, unless the port has made them already (a read).
  - Story 179's branches are ported: the fleet bought, refused (another empire
    gets it), the yearly pay (Story_FindDesignInFleets) and its battle bonus.
  - Story 179's and 181's ends (GetStoryValue 0x5db705: the mercenary ships and
    tanks go to empire 10 or the empire that sent them), all of 181 and 242 (the
    mercenary designs: a weighted random pick, RandomPick_Offer, the offer's texts,
    the pay, the battle bonuses), and 118's rewards are ported. None of these has
    run in a recording yet.
- **Reading a story message is a screen action, not a command.** The messages screen
  sets the record's done and viewed bytes (+4, +5) and calls Story_OnMessageViewed,
  which runs the stories. `tick-vectors` now writes those bytes as W lines (the
  checker's screen ranges), and the checker calls Story_OnMessageViewed when +5 goes
  to 1. In slot 12, story 6's message is read at tick 3,651 and story 10's (0x65) at
  13,307. The second sets story var 0x66, so story 10's daily pass picks a building
  (FindBuildingByType, stream 5), first at tick 18,785.
- **Later in that recording** these stories draw too: 23, 854, and the spy checks
  (StoryCheckSpyCaught). Story 242's design offer draws at tick 30,729.
- `Story_TickTimers` forgets an earthquake 10,000 ms of wall clock
  (`g_CurrentTickCount`) after the colony screen first showed it (ported), which a
  recording cannot replay exactly.

### 20. Loading the original's saves (`core/original_save.h`, `tools/convert_save`)

The port now reads the original's saves the way `ProcessGameSaveLoad` mode 1 does
(`InitializeGameSession(0, 5)` with its draws, `ProcessSaveData`'s blocks,
`CleanupGameResources`) and keeps what the original's load keeps, losses included
(ig2source `docs/network-and-saves.md`, "What a load does not bring back"). Checked:

- **Slot 12** (`ig2rec-20261212-220319.bin`, a campaign): the set-up matches byte for
  byte (`setup_check --load`, which also finds `InitMessageSystem`'s `time(0)` for a
  load's seed 0), and so does the whole image at tick 1 after the load, except screen
  state (panels, music, the spy screen's numbers, the frames' `rand()`). The run then
  stops at tick 5 on the story scripts (19).
- **Slot 1** (`ig2rec-20261211-084401.bin`, a free game, older recorder format without
  a start snapshot: the whole load from a new game): 1,315 simulation steps match.
  At tick 1,325 the original's planet 52 has a trade building the player placed on
  the colony screen; the recording does not hold such screen actions (21).
- **An autosave of an autoplay run** (war4's `t15242-slot24.sav`, converted, against
  the port's own autosave at that tick; `tools/save_compare`): fleets, fleet units,
  designs, buildings, the colony battles' objects, the info lines, the notice board,
  waypoints and story lists are the same. What differs is what the original's load
  does not bring back (turret values, loss lists, freed groups' objects) and
  start-up data (22). The converted save then runs on through war4's recording
  (`IG2_LOAD_AT=15243:FILE`, streams re-synced) for 98,000 steps to the unported spy
  revolt at tick 113,342. The empires' choices part from the live run's, as they would
  in the original: a loaded game is not the game that was saved.
- All 2,901 original saves on disk (the game's Saves folder and every save the recordings kept) convert without an error.

Still open:

- **A long check of a load.** No recording yet loads a save of an autoplay run and
  plays on. The recorder could load a slot by itself (like `IG2REC_CONSOLE` saves
  one); a war4 autosave loaded that way would check thousands of steps after a
  load.
- **Stale pointers in unused unit slots.** The original keeps the saving game's
  pointers there; the port has no object, and `unit_at` throws if one is read. Nothing
  read one in the runs above.
- **Options are not game state.** A converted game has the options of a new port game
  (Auto Save off: `g_Option_AutoSave` is set by `Options_SetDefaults` and the
  registry, neither ported). `tick.cpp` reads Auto Save; the game program has to set
  the options before it runs a converted save.

### 21. Checking human-played sessions (played battles, stories)

- Every new-game recording so far is computer-played, so no played battle (the
  battle screen, view 0xb; the colony view's ground battle), story script or player
  command has been checked. The human sessions (slot 1 and slot 2 plays, slot 6, ...)
  have all of them, but start from a save. The port loads those (20); what stops a
  check is the player's screen actions (building, switching buildings off,
  colonising from the colony screen), which the older recordings do not hold. The
  checker applies the speed buttons from the tick records (`SetGameSpeed`).
- Done (recorder format 9): with `IG2REC_STATE=1` the recorder writes, with each
  snapshot, the game's own save blocks (`ProcessSaveData(2)` into a buffer of its own,
  `REC_STATE`) and what a save leaves out (battle loss lists, proximity grids;
  `HEAP_LOSSES`, `HEAP_PROXIMITY`). `ig2rec.py start-state` takes them out at a
  snapshot, and `setup_check --state PREFIX run/game` builds the game from them
  (`load_recorded_state`: the blocks as a load reads them, then the snapshot's
  `.data` and the heap copies laid over) and checks the ticks after it. The
  tick vectors now carry the commands that arrived (`P` lines); the checker names
  each command type it meets once as not ported and goes on.
- Checked on an autoplay war recording made with `IG2REC_STATE=1`
  (newgame-20261213-state, 26,800 ticks): started at ticks 2000, 9500, 14000 and
  20000 (the last with two battle loss lists), every step to the end matches
  (24,800, 17,300, 12,800, 6,800 steps). At tick 2001 the started game equals the
  new-game run's in every heap list but the fleet tables' sizes; the snapshots differ
  only in drawing, screen and network-timing state.
- Writing the state is not free for the recorded game: `ProcessSaveData(2)` re-sizes
  the fleet and fleet-unit tables to their count + 100, makes the wormhole effects
  again, re-sizes the design tables and writes log lines. None of it draws or changes
  the simulation (the new-game check of the same recording matches all 26,008 steps),
  but a new-game check of an `IG2REC_STATE` recording has smaller fleet tables than
  the original from the first state on.
- The slot 12 play (2026-12-12, 76,151 ticks from a load of the Solarian campaign
  start) was replayed with `IG2REC_STATE=1` and snapshots every 1,200 ticks
  (`recordings/slot12-state.bin`); the replay matches the original in every tick. From
  its tick-1200 snapshot the checker runs to tick 3,345, where story 6 starts (19);
  the first command it meets is type 29.
- A played skirmish (free game, no story) was recorded with `IG2REC_STATE=1`:
  `recordings/freegame-state.bin`, 198,640 ticks, 3.8 GB, 2,650 command blocks of 34
  types, 168 snapshots with state, many played ground battles. The command types in
  order of first use are in `run/vectors/freegame-commands.txt`.
- The port now has the step's command queue (`core/commands.h`: GetMultiplayerMessageByID
  and GetMultiplayerMessage) and runs the processors in the original's order
  (`net_step_commands`). Ported: 0x16 colonize/terraform, 0x1b delete an empty fleet,
  0x1f build a building, 0x26 colony screen open, 0x132 building off/on, and the spy
  commands 0x47..0x4c. Other commands are taken and named as not ported. The checker
  feeds the P lines to it and now checks the commands step's draws (phase 3) like
  the simulation's instead of stepping them.
- Now also ported: 0x15 fleet order, 0x19 tax level / auto-build mode / priority,
  0x29..0x2b research, a terraformer arriving (`MoveAllFleets`, with the starmap's
  planet sprite lists), `ResumeNormalGameSpeed`, and what `MainGameLoop_Update` does
  on a tick without a step: `g_GameTotalTickCount`, and on the colony screen
  `g_MainLoop_UpdateTimer`, whose every 60th tick runs `RecalculateEmpireEconomy(0, 0)`
  (`tick_pass`, `paused_tick`).
- Then ported: 0x1c units between fleets or planets, 0x1d production queue changes,
  0x20 demolish, 0x21 repair off/on, the diplomacy commands 0x3d..0x41, the design
  command 0x33 (`design_commands`: a refit in place or into a new slot, with
  `FinalizeDesignProcess` and the queues' work rescaled to the new price), the
  purchase 0x51 (`HandleTradeBuyMessage`) and a bought design's arrival
  (`ProcessTradeCompletion`, `UnitDesign_IsSame`).
- Then also: the war declaration (`Diplomacy_SendWarDeclaration`), the full
  `JudgeOffer` and `ValueItem`, 0x34 (scrap or sell a design's units, with
  `Design_DeleteUnits`), the budget commands 0x5b and 0x5c, and the colony view's
  wreck and dirt markers (`g_Colony_EffectObjectList`, see below).
- From the tick-1200 snapshot of the skirmish the checker runs to tick 98,353 (54,890
  steps). At 98,185 the player invades a planet; the played ground battle is decided at
  once (`GrWar_StartBattle` -> `EndColonyGroundBattle` with the played branches, now
  ported). At 98,251 a played space battle starts: `StartFleetBattle` ->
  `InitSpaceBattle` is ported (port/src/core/spacewar.cpp) and its set-up draws all
  match (the asteroid field, one planetary gun, 13 ships with their weapons' first
  reloads, 30 fighter wings). At 98,353 the player unpauses and the first
  `SpaceBattle_RunStep` comes. The step is ported as far as the battle has needed
  it. The battle (steps 1..13,204) matches the original object by object and shot by
  shot (`battle_diff.py` over replay dumps to tick 102,120), ends at tick 101,844
  (empire 7 wins) and finishes when its screen closes at 101,925. A second battle
  follows at 102,591 and ends at 102,804 with the player invading. The played ground
  battle on planet 87 that starts there is ported as far as it has needed (landing,
  path finder, move and attack commands, the pods), and the checker now runs to the end of the recording from the
  tick-178,800 start state (`run/vectors/freegame/s178800`; start states at 1,200,
  102,000 and 148,800 too, each made with `ig2rec.py start-state ... --tick T` in
  under a second). While a battle is played no day runs
  (`g_Net_SpaceBattleActive`): the step only calls `UpdateGlobalCombatStatus`, and
  the same holds on the colony screen of a planet the player has taken
  (`IsPlanetOccupiedByPlayer`); the port's step now has that branch and reads the
  screen from the T line. The recording ends at 195,149. After 98,185 it is
  mostly played battles: 54,000 ticks on the colony screen and 21,000 on the battle
  screen.
- The two played battle engines are what is left for this recording:
  - Space (src/spwc.c, spacewar.c): `InitSpaceBattle` -> `ClearSpaceBattleSlot`
    (heap lists; the asteroid field's 4 draws), `SpaceBattle_SetupForces` (the sides'
    ship lists, orbital structures, formations `felallas0/1`,
    `SpaceBattle_DeploySideFormation`, `AddShipsToBattle`, `SpaceBattle_SetupScene`);
    then each tick `SpaceBattles_UpdateAll` -> `SpaceBattle_RunStep` (weapons,
    `FighterGroup_Update`, `Fighter_AI_Update`, `Projectile_HitTarget`, movement and
    path finding, `SpaceBattle_CheckEnd`). About 10,000 decompiled lines without the
    drawing. The first battle (98,251 to 101,925) makes about 580,000 stream-6 draws,
    85% of them `FighterGroup_Update`. The battle objects (600 bytes each) and the
    shot lists live on the heap (the port's heap arena, so the offsets carry over).
    Still to see: what the battle screen's set-up (`SpaceBattle_SetupScene`, from the
    view switch to 0xb, with `rand()` only) leaves that the steps read; it sets
    +0x1f7c, which turns on `UpdateParticles` and the end's invasion in `RunStep`.
    The set-up's `SpaceBattle_DeploySideFormation` leaves the direction unset with
    three or more empires (stack garbage; the port throws).
  - Ground (src/grwar.c): the colony screen's part of `GrWar_Tick`, `GrWarAI_Update`
    (1,228 lines) and `GrWar_UpdateProjectiles` (1,631), with `GrWar_UpdateUnitGroup`
    (1,048) and their helpers, plus the ground battle commands (0x22..).
- What it took (2026-12-13), each found by a stop:
  - Tick 2,714: the population growth range came out 30..90 against 45..135 because
    the planet a terraformer reached kept its surface type.
  - Tick 5,592: research finished 3 ticks early. The cause was the paused colony
    screen's recalculation, which adds the labs and spy centres again.
  - Tick 11,939: the trade delivery days (`rand() % 20 + 20`) came out 32 against 23.
    The weather roll before it skips the planet on screen, and the port's
    `g_CurrentPlanetID` was stale: 14 `rand()` calls fewer. `tick-vectors` now writes
    `W` lines (the screens' writes the step reads), and the checker applies them.
  - Tick 12,854: research finished 2 ticks early. The paused colony screen's timer
    also counts the ticks without a step that are not paused (`g_UI_AnimInProgress`
    in single player). Without them it ran 4 ahead by tick 12,000, so the
    recalculation after the player switched a ship lab back on came a timer step too
    early: 8 steps of one lab more, 30.72 credits.
  - Tick 21,461: a fleet's range 15,066 off: the building demolished (0x20) was still
    there.
  - Tick 26,310: the diplomacy AI took the "plot against" branch. The diplomacy
    matrix's shared views and attitudes drifted from 24,000 because a refit (0x33)
    was not ported; after it, the player's strength as others see it was ~100 low
    from 25,200: planet 4's tank production queue was empty in the port, filled by
    0x1d at 22,525.
  - Tick 29,461: a market draw the port did not make; the player's purchase (0x51)
    was missing. Tick 29,604: the market's design range was 2 short; the two bought
    designs had not arrived (`ProcessTradeCompletion`).
  - Tick 63,900: a market draw (110..130) the port did not make: the player sold a
    design's units (0x34).
  - Tick 70,719: the speed stayed 1: the money limit and budget commands (0x5c, 0x5b)
    were taken but not applied.
  - Tick 75,521: four stream-0 draws from 0x439fb0. That is the tick of a 0x24-byte
    colony view marker (vtable 0x67e3c0) on `g_Colony_EffectObjectList`, made when
    a building is removed on the colony screen being shown (`RemoveBuildingFromPlanet`
    -> `ColonyView_RemoveBuilding` -> `BuildingBlast_Construct`) or a ground group
    dies there (`ApplyDamageToUnit`). `Colony_TickBattleEffects` ticks each marker
    `g_BattleSpeedMultiplier` times per step; each tick draws 0..99 and fades it a
    step on < 10, and at 255 it goes. So a demolish draws the simulation's stream 0
    for about 2,550 ticks only when the player watches the planet. The port keeps the
    fade counters (`Game::colony_wrecks`). The screen frees them on entering or
    leaving a colony; the port clears them when the planet on screen changes.
    Because the checker keeps `g_CurrentViewMode` at the start state, it now hands
    the port the T line's view (`Game::screen_view`), and only the markers read it.
  - Tick 95,006: stream 9 three draws ahead. `GetDiplomaticRelationship` (the
    diplomacy screen's tone of an answer) saves stream 9 and puts it back. The
    checker now restores it after that function's screen-frame draws.
  - Tick 95,126: the speed 16 against 1, on a tick without a step. A screen paused
    the game and set speed 1. On ticks without a step the checker now takes the T
    line's speed.
  - Tick 98,519: a weapon 9 shot hit the player's cloaked ship 10 steps before the
    original's. Nothing the recording holds tells where the battle's ships are, so
    the original was replayed from the player's save at 97,903 (`ig2rec.py script
    --from-save 97903 --slot 14 --to 98600`; `--to` keeps the script's memory small)
    with the recorder's new `IG2REC_BATTLE_FROM`/`_TO` dumps (the battle record, its
    objects and every shot list each tick, `HEAP_BATTLE*`). Its draws matched the
    recording's to the end. The dumps showed the computer's ships never closing in:
    ship 1 stopped 6 units short of its formation point, still under its move order,
    so the AI's attack turn, which picks only idle ships, left it where it was. In the
    port it arrived, went idle and chased. The paths parted at step 12: the original
    detoured around another ship's box. The model table's grid extents (+0x28 across,
    +0x2c in height) that `SpaceBattle_FindPath` builds the boxes from are
    `(scale * 1024 / cell + cell) / 2 + 1` and `(... + cell height) / 2`
    (`AddShipToSpaceBattle` 0x573241); the port had left out the `+ cell`, which made
    every box empty in height, so nothing blocked.
  - Ticks 98,616..103,154 (2026-12-13, all found with the battle dumps): a ship's
    explosion only counts steps (+0x17c) for the simulation; commands 0x71 (attack a
    ship), 0x72 (retreat, `SpaceBattle_ProcessRetreat` with `Fleet_StepTowardHome`),
    0x73, 0x74, 0x76, 0x77; a retreating ship leaves by `RemoveShipFromSpaceBattle`.
    A single-player played battle does not set `g_Net_SpaceBattleActive` (the port did,
    which stopped the days after it). The step that ends the battle on its screen
    calls `ResumeNormalGameSpeed`, which cuts that tick's run of steps short; the
    checker had taken the T line's speed 1 for a button press before the step and run
    one step where the original ran two. The end on the screen (`SpaceBattle_CheckEnd`'s
    scene branch: ships sent to the planet; the request back to the starmap; the
    invasion) and `SpaceBattle_LeaveView`/`SpaceBattle_Finish`/`InitSpaceBattleData`
    when the checker sees the view leave 0xb. Command 0x18 (a satellite over a planet).
  - Ticks 103,154..105,875 (2026-12-13, the played ground battle on planet 87):
    - The landing clicks are notes, not commands: `L kind planet x y empire frames`
      lines (tick-vectors) land troops in the port (`grwar_land_unit`,
      `grwar_land_troops`); `frames` is how many of the tick's screen frames came
      before the click (the recorder's note says "after N frames").
    - The pods fall and rise in the screen frames, not the step:
      `ColonyView_Tick` adds 1 to `g_GameTime_Frames` (0x830440) every frame and
      `GrWar_UpdateEffects` runs `GrWar_UpdateGroupArrival` for every planet's groups
      in frames that are multiples of 5. The counter is now in
      `CHECKER_SCREEN_RANGES`, and at its W line the checker runs the frames
      (`grwar_screen_frame`). A pod back in orbit rolls its next height with stream 0
      (`GetRandom(0, 0, 499)` at 0x4329cb): the checker hands the recorded draws over
      (`PodDraws`). Until a pod lands the group keeps 0x8000000 (in orbit).
    - The recorder's state save at each snapshot changes the game it records:
      `GrWar_SerializeUnitGroup` sets each group's turret rate (+0xe0) to 0.65 and
      clears +0x125 when saving too, so a group made by `AddTankToPlanet` (rate from
      the chassis table) has 0.65 after the next snapshot. The checker does the same
      at each snapshot (`recorder_state_save_effects`).
    - The path finder (`FindPath`, the path maps per planet, built on first use,
      freed after 600 idle ticks) and commands 0x22 (move), 0x24 (attack), 0x25
      (stop).
    - The C runtime's `rand()` is shared by the screen's particles and the
      simulation: the landing pods' first heights (`AddTankToPlanet`: `rand() % 500
      - 1650`) are rolled at the end of the step that ends the space battle, after 188
      particle calls of that step's four `SpaceBattle_RunStep`s. The port now makes
      the particle emitters' calls (shot trails with or without a scene, engine
      exhaust with one; `crt_skip`, `CrtRand::skip`). Every step of the battle's last
      46 now leaves the recorded state. The C lines carry each frame's start state
      too, and `IG2_DBG_CRT=1` prints the steps whose `rand()` count differs.
    - A ground group destroyed on the colony screen being shown makes 50 `rand()`
      calls for its blast, and `DrawParticle` 2 more per particle while the battle's
      +0x334 (the self-destruct timer, -1 when none) is not 0.
    - `update_unit_position` had +0x150 from the wrong element of the slope matrix.
- Still open on the way:
  - **Tick 105,875 (the third played battle, planet 87, step 7), solved:** six enemy
    wings were idle in the original and still on the player's ship 28 in the port.
    The player had picked formations 9, 8, 7 and 6 in the formation phase (ticks
    105,671..105,735); the battle screen's tick (`SpaceBattleUI_Tick`) applies a pick
    (+0x2dd8 differs from +0x2ddc) through `SpaceBattle_ApplyFormation`, which deploys
    the player's ships again: 8 live objects in another place (and 5 dead ones left
    behind) where the port had felallas1's 7, so no ship was where the six wings
    aimed. Not a cloak: the cloaked battleships were the same in both. The pick is a
    screen write, now a `W` line (`CHECKER_SCREEN_RANGES`: battle +0x2dd8 in each of
    the 10 records), and `setup_check` runs the port's `space_battle_apply_formation`
    on it, from stream 6 as it was at the redeploy's first screen draw
    (`AddShipToSpaceBattle` 0x573773 and `ModifyShipWeaponSlotCount` 0x5776a4, 4 per
    ship), checking it ends where the recorded draws end. On screen the redeploy also
    selects the player's ships again (`SpaceBattle_SelectAllOwn`); the models and
    radar lines are screen only. Found with the replay of the tick-97,903 save
    (`battle_diff.py` at step 1).
  - **Ticks 107,541..108,326, solved (2026-12-14):**
    - A building or fortress destroyed with the colony view up: its blast is 73 (49 for
      a fortress) C `rand()` calls, plus 2 in each `DrawParticle` (24, or 16) while
      the battle's +0x334 is not 0. `DrawParticle` runs on the battle record (ecx) and
      adds a kind-7 effect to +0xd8 (not kept by the port, as for a destroyed group).
    - A P line of 2,411 characters (step 107,786) was cut by the checker's 1,024-byte
      line buffer: now 64 KiB.
    - Ground weapon 7 (the ray, tank 2400..2600, range 14) hits at once: live members
      × roll, turned by the hit side for a group. `TransformCoordinate_GridToView`
      picks the target's model along the shooter-to-target line, so the side is the
      same as from the target's point. The bolt (`CreateCombatEffect`, 12 points) is
      60 `rand()`; its tick (`CombatEffect_Update`) draws more, not mirrored.
    - A removed building hit again (a laser fired in the same weapon loop as the ray
      that destroyed it) is destroyed again, with no blast: the blast needs the
      building's screen object, which the first removal cleared. The port made a
      second wreck marker (a stream-0 draw too many at 107,807).
    - The gun (weapon 4, 400..600, range 5): 18 shells into `g_GrWar_Projectiles`
      (moved and dropped by `Colony_TickBattleEffects`, nothing reads them), 147
      `rand()`, and the damage at once: members × (members × roll), the member count
      twice (a bug, kept).
    - Building heights: the colony screen writes each building's z (+0x14) when it
      builds the scene (`InitializeColony3DScene`, `GetTerrainHeight` under the
      model's vertices, `g_pTempObjectPool`) or adds a building. Shells aim at it
      (z − 10). The port had 0, so a shell landed a pass late (108,326: 4 turret hits
      instead of 8). Now `Z` lines in the tick vectors from the recording's held
      building tables.
  - **Ticks 109,624..110,331, solved (2026-12-14):**
    - Command 0x134 (planet, group, on) sets the group's mine laying (+0x250) with no
      check.
    - The Mine-layer lays one mine when it enters another cell: weapon 2's roll
      (stream 2) × live members, passed to `GrWar_PlaceMine` (0x4291e0), which never
      reads it (the mine's damage roll is thrown away). The mine is a one-member group
      (flag 0x20000; the hit points by kind 3,000 / 5,000 / 10,000 / 20,000, weapon
      0x4000 / 0x8000 / 0x100 / 2), made like a turret (`new_ground_unit`: 1 C
      `rand()`), none if a mine is on that cell. Its `UpdateGroundWarObjects` on the
      colony screen is not ported (no draw seen).
    - A mine that explodes with the colony view up: `CreateVisualEffect` and 16
      `DrawParticle`, 49 `rand()` (+32 with the battle's +0x334), then a wreck
      (vtable 0x67e3c0) unless the group is a turret.
  - **Tick 111,679, solved (2026-12-14):** a mine's height (+0x1dc) is written only by
    the colony screen (`UpdateGroundWarObjects`: `GetTerrainHeight` under the mine's
    model, when it is laid in view or the scene is built). Shells aim at it, so with 0
    a tank's shell at mine 34 landed a pass late. Now `G planet slot x y hex` lines in
    the tick vectors (from the held objects with flag 0x20000; the held record's planet
    is the planet number), applied by the checker once a mine stands at that slot
    and cell.
  - **Tick 112,103, taken as observed (2026-12-14):** `AI_AssignUnitsToGroups` reads
    post 0 (`[esp+0x2c]`, never written) for the owner's turrets whose building is
    not a post. The word is whatever deeper calls left 0x3f0 bytes below
    `GrWarAI_Update`'s return address; the recording shows 0 (+0x24c of turrets 26..29
    on planet 63). Taken as 0; a recording with another value would show it here.
  - **Ticks 119,157..119,323, solved (2026-12-14):**
    - Command 0x12f (planet): the retreat. Frees the planet's colony grid and view
      lists, then toggles the retreat flag (+0x89e + empire) of `g_CurrentPlanetID`'s
      battle, not the command's planet (a bug, kept).
    - `GrWar_RetreatUnit` (0x420110), from `GrWar_UpdateProjectiles` for groups of a
      retreating side: away from the buildings (proximity 0) the group stops and its
      pod comes for it (+0x278 0x42); near them it is sent to the nearest free cell
      outside their rings (`Colony_FindTankSpot`, `UpdateTankPosition`) once.
    - A pickup (pod flag 0x40) rolls `GetRandom(2, 0, 19)` in the screen frame
      (0x431af4): under 6 the pod explodes and the group is removed. The checker hands
      the recorded value over (`PodDraws::pickups`).
    - The colony screen asks `GrWar_GetWinner` twice a frame: `ColonyView_Tick` first,
      `TopBar_UpdateButtons` (in `Game_DrawFrame`) after the pods. When the last pod
      reaches orbit, that second call starts the end countdown (+0x148 = 0x50), so the
      next step's clock stands. The port's frame now makes both calls.
  - **Tick 128,309, solved (2026-12-14):** `Planet_ResolveRevolt` (0x521750) ported
    (`planet_resolve_revolt`), for the spy missions 9 and 12 and the economy's revolt
    counter (all three pass "no morale stop", so the morale roll is drawn but never
    stops it; the economy's result 2 or 3 triggers story event 0x15 or 0x16).
  - **Tick 142,180, solved (2026-12-14):** the commands of a step ran after the
    window's screen frames in the checker. The original runs them in Net_AdvanceStep at
    the end of the main loop's pass that ran the previous step, before the next screen
    frames: a move order (0x22) to a group whose pod touched down in those frames was
    refused there (+0x278 bit 8 still set) but taken by the port, and the group drove
    off. The checker now applies them at the window's first W or L line (else at its T
    line); their draws stay the step's first. Checked from tick 1,200 too.
  - **Tick 149,260, solved (2026-12-14):** ProcessShipWeaponry drew stream 6 0..20
    (a new shot) in the original where the port drew 0..1: in the port a ship captured
    at step 732 (object 3 of battle 0, weapon 10) survived with 110 hull, while the
    original's had died. Its unit's crew level was 29 in the original and 0 in the
    port (fleet unit 16, from the tick-148,800 state), and the level scales shot
    damage (+0x1a4). The levels come from `SpaceBattle_UpdateStatus` (0x58d7b0), which
    the battle screen's tick runs every 6th frame: once per battle (+0x2de8, set by
    `ClearSpaceBattleSlot`, which the port now does too) it gives the last object's
    units one level per battle object (the bug in bugs.md). It is the only writer of
    the empires' strength (+0x54) too, which the ported retreat check reads. Now:
    - `space_battle_update_status` ports it (not the panel totals +0x2014..+0x204c,
      screen-only);
    - tick-vectors writes its fields as W lines (`CHECKER_SCREEN_RANGES`: +0, +0x54
      and +0x68 of each empire block, and +0x2de8); not the whole blocks, as the
      screen's battle clean-up frees the group lists (+4, +8, +0x5c) and the port
      keeps its own;
    - the checker runs the port's function when a W line clears +0x2de8, for the crew
      levels on the heap.
    `run/vectors/freegame/ticks.txt` was made again (the old one is
    `ticks.pre-status.txt`); made with `--snapshots 0` and the N lines put back
    after their T lines, as the `.snapN` files did not change. A run without the N
    lines stops at 103,211: they put the heap pointers back.
    Ruled out on the way: the target choice (no near ties), the damage path
    (`ApplyDamageToShip` matches the machine code), the global shot lists; a replay
    from the slot-15 save (tick 142,785) drifts from the recording at 149,165.
  - **Tick 152,822, solved (2026-12-14):** `GrWar_FindEnemyInRange` read past a
    smaller target's member list (heap memory, bugs.md). Bracketing the value (0 and
    0x7fffffff, stop when the picks differ) got to 152,977, where a group of two
    aimed at another one-member group than in the original (its shot then hit a group
    one hit early: stream 2 0..0 at 0x41224a, `ApplyDamageToUnit`): the heap value
    was outside the bracket. The recorder has written each such read's value since
    version 8 (`REC_STRAY_READ`, `STRAY_MEMBERS`); tick-vectors now writes them as
    `S site ok index x y` lines, the checker queues them (`Game::stray_members`) and
    the port takes them in order, stopping when one is missing or left over. Without
    a recording the bracket stays. (212,800 S lines in the freegame vectors.)
  - **Tick 157,092, solved:** `CloseDiplomacyEventForEmpire` (0x4807d0, not 0x47f6a0
    as the comment had it) with the conversation open: ported (it resets the
    conversation globals and `g_CurrentDiplomaticEventIndex`).
  - **Tick 156,589 from the tick-1,200 start, solved:** `SpaceBattle_SetupForces` read
    a tank stack's design from the fleet owner's design table before checking the
    stack is the fleet's; another empire's design index ran past it. The original
    computes the address but reads it only after the fleet check.
  - **Tick 161,998, solved:** the port drew stream 2 0..4 (a ground tank's reload)
    where the original drew nothing more in the step. The half-year autosave at
    161,788 writes the ground battles through `SaveGroundWarState` /
    `GrWar_SerializeUnitGroup`, which set every group's turret rate (+0xe0) to 0.65
    and clear +0x8cc / +0x125 on the way; the port's autosave did not. The effects
    the checker already applied at the recorder's snapshot saves
    (`save_write_effects`, was `recorder_state_save_effects`) now also run in
    `game_day_began`'s autosave. Found by comparing the port's planet 41 groups
    (`IG2_GROUND_BIN`) with the recording's held records.
  - **Tick 178,395, solved:** the Anti-matter ray's area damage in
    `ShotEffects_MoveTypeShots` (weapon 0xb: every unit of every ship within a third
    of the shot sprite's scaled size, `ApplyDamageToShip` each step).
  - **Tick 179,401, solved:** the original paused for a ground battle on planet 58
    that the port's fleet 38 reached 450 steps late. The player's fleets use
    waypoints from 175,419 on; `Fleet_AddWaypoint`, `Fleet_PopWaypoint`,
    `Waypoint_Alloc` and `Waypoint_FreeChain` are now ported (`fleets.cpp`, the
    records in `game.fleet_waypoints`). A start state at 178,800
    (`run/vectors/freegame/s178800`) reproduces this stretch in seconds.
  - **Tick 180,408, solved:** a computer player's air strikes in a ground battle.
    Ported `FireSpecialWeapon`, `GrWar_SpawnLaserAirStrike`,
    `GrWar_SpawnFighterAirStrike`, `GrWar_SpawnFighterBomb`,
    `ApplyAreaDamageToUnits`, the fighters' flight in `GrWar_UpdateProjectiles`
    (+0x32c) and effect kinds 1 and 2 (the beams and the bombs).
  - **The end of the recording:** from the tick-178,800 start state the checker runs
    the rest of the freegame vectors (12,002 steps) with no difference. What is
    left on the way is screen-side only (`AddGameMessage`, `PlayRaceSpeech`, the
    colony screen's lists and building blast).
  - **Command 0x14, solved: split a fleet** (`UpdateStarmapVisuals`). If the sender
    owns the fleet, `g_NewFleetCreationCounter` goes down by one and
    `CreateNewFleet` makes an empty fleet at the fleet's place. The new fleet gets
    the default name and the old fleet's story id, and the old fleet stops
    (`Fleet_SetOrder(fleet, 0, ...)`). For the player the transfer window opens
    with the two fleets. When the screen closes that window, `Transfer_Close` deletes
    an empty side of the player's at once (single player, no command). The tick
    vectors now carry the window's flag and fleets (`CHECKER_SCREEN_RANGES`), and
    the checker runs the port's `transfer_close` when the flag goes to 0. The
    freegame vectors were regenerated for this (no other line changed; the
    regenerated `F` lines now also list the autosaves, which the checker skips).
    From tick 1,200 the full run has no difference and no fleet record differing.
  - **Ported 2026-12-21: the lightning weapon (0xc) in space battles** (`core/bolt.cpp`, and
    `lightning_damage`, `lightning_spread`, `lightning_jump_step` in `spacewar.cpp`; the
    drawing in `ui/space_battle_mouse.cpp`). A shot has seven bolts; each step it hurts every
    unit of its target, and lightning jumps from the target to every other ship and wing, of
    either side, within a quarter of the shot's length (ship +0x244, the shot at +0x248, the
    bolt's point 9 at +0x24c; wings +0x90, +0x94, +0x98). It hurts them in
    `SpaceBattle_MoveShips` and `FighterGroup_Update`. The campaign2 battle at tick 132,016
    has it from 132,278 on: no difference. The drawing was looked at, not compared with the
    original's picture.
  - **The player's saves.** Writing any save changes the game, not only the
    half-year autosave: the ground battles' save effects, the fleet lists resized
    and `CleanupGameResources` rebuilding the fleets' strengths (+0x68 is a sum of
    truncated terms, so it can change). `ig2rec.py tick-vectors` now writes an
    `F slot tick` line after the tick a save follows. The checker runs
    `game_save_effects` for slots other than 24 (the port's step makes the autosave
    itself). The freegame recording has player saves at 86,245, 97,903 and
    142,785; the fleet strengths that differed from 98,400 to 102,000 and at
    142,800 now match. (The three F lines were put into the existing
    `run/vectors/freegame/ticks.txt` by hand.)
  - **Solved: the fleet positions at 66,000 to 68,400** (from the tick-1,200 start
    state). The cause was research. When the player's research finishes,
    `UpdateResearch` sets speed 1 (`ResumeNormalGameSpeed`) partway through its loop
    over the empires, and it reads the speed again for each empire. The port read it
    once before the loop. At tick 14,895 (speed 16) the player's research finished,
    so empire 8 got 1 point instead of 16 on item 91. It finished 15 steps later and
    started item 83 later, ending up 50 money and 15 points apart from the port.
    That small difference later moved some of its fleets. Found with the checker's
    new `IG2_WATCH_DOUBLE=addr,...`, which prints each change of those doubles per
    tick. From 1,200 the whole run now has no fleet record differing.
  - The checker now says when a snapshot file is missing (it is named after the
    vector file: `ticks.txt.snapN`), instead of reporting 0 bytes differing.
  - Kind 0 effects (the lasers of `CreateLaserAttackEffect`) make three `rand()`
    calls per step for their trail in the original, which the port does not count.
    Kinds 1 and 2 count theirs. The checker sets the CRT state from each tick's C
    line, so this shows only with `IG2_DBG_CRT`.
  - ~~The remaining `rand()` users of a played space battle's step~~ Done with krahen3
    (2026-12-22): the explosions, the 40 debris slots, the hits and the captains' cries.
  - ~~The colony screen's part of `GrWar_Tick`~~ Done: `grwar_tick` has it
    (`grwar_ai_update`, `grwar_update_projectiles`, the tactic table cleared without a
    ground war), and the checker now sets `g_CurrentViewMode` to 3 for every colony
    screen, not only one opened through `g_RequestedViewMode` (the planet shown comes
    in the W lines). The run from s1200 stays at 0 differences, and the snapshots have
    29,949 fewer differing bytes in all.
  - `Fleet_AddWaypoint`, `AddGameMessage`, the unit orientation matrices.
  - The 16 colony-screen ticks without a step that the T lines cannot tell apart
    from `IsPlanetOccupiedByPlayer`'s no-step path (`Planets_RepairBuildings` and
    `UpdateGlobalCombatStatus` without a step). The tick start's anim and init
    flags are in the recording (`REC_TICK_START`), but not in the T lines.

### 22. Start-up data a new port game does not load (solved 2026-12-23)

`Game::open_game_dir` loads the data files, the texts, the colony terrain and (now)
the auto-build lists (`AutoBuild_LoadLists`). The checker's new-game runs start from
the original's start-up snapshot (`.before`), so they never needed more. A game that
starts in the port itself (a converted save, later a new game from the menu) lacks
what the rest of `InitializeApplication` sets. Compared with the original after
start-up:

- ~~the options~~ Done: the frontend runs `Options_SetDefaults` and
  `Options_LoadFromRegistry` at start-up (`ui/options.cpp`, from `app/main.cpp`);
- ~~`BuildingModel_InitBlockGrids`~~ Done in the frontend (`Colony::init_block_grids`,
  when the colony screen is built). The colony path maps (`g_PathMaps_*`) already match
  the original's start-up snapshot;
- ~~text-loaded names in data tables~~ Done for `LoadGameTextFiles`' own copies
  (2026-12-23): the 47 default unit designs' names (`g_DefaultUnitDesigns` +0, text
  17/7) and the 193 item names (`g_DefaultItemTable` +0, texts 17/7/1 and 17/8..17/11).
  All 240 match `war4/setup.txt.before` byte for byte. The diplomacy lines, the
  problem, tax and priority names and the other text tables in .data are set by other
  start-up code. The port's core reads none of them from memory: it takes them from
  `Game::text`;
- ~~every planet's ground battle record +0x1e8 is -1 in the original and 0 in the port~~
  Done: the C runtime's static constructors set it. `GrBattle`'s constructor (0x465d40)
  runs over the 200 ground battle records (0x789240), 0x465bb0 over the 200 records at
  0x76cb80 (+0xbc = -1) and `SpaceBattle_Construct` (0x58fb60, which is
  `SpaceBattle_ClearRecord`) over the 10 space battle records (0xa9e6c8). The exe's
  data section has them all zero. `Game::open_game_dir` now runs the three, and all
  three arrays match the original's start-up snapshot (`war4/setup.txt.before`) byte
  for byte. The other constructor arrays are strings (`StringConstructor`) or zero;
  the rest of the start-up difference is screen tables (fog, sqrt, the colony effect
  tables), the texts and the items above;
- ~~`g_Language`~~ Done: `Game::open_game_dir` sets it from `init/config`'s lang (4,
  Hungarian, with the install's texts).

What is left of the start-up difference is screen, sound and D3D state, the C
runtime's own data, UI element tables, and text tables that only the screens read.

### 23. Ground battle units that fire at a destroyed tank

Seen while playing the skirmish of `recordings/freegame-state.bin` (2026-12-13):
during a played ground battle, tanks sometimes kept turning towards and firing at
enemy tanks that were already destroyed. It did not seem to change the battle.

Ruled out so far:
- Every place that destroys a whole group (`GrWar_UpdateUnitGroup`'s weapon slots,
  `ApplyDamageToUnit`'s linked group, `GrWar_DamageTarget`'s turret loop, the mine,
  pod and strike paths) calls `RemoveUnitGroup` and then
  `GrWar_ForgetGroupAsTarget(slot)`. `RemoveUnitGroup` clears the slot at once, and
  the forget clears flag 0x100 of every group aimed at the slot.
- None of the recording's 168 snapshots has a group with flag 0x100 aimed at a slot
  that is gone or has no living member (57 aimed groups in all; scan in
  `run/vectors/freegame-stale-targets.txt`). Whatever it is, it lasts less than
  1,200 ticks or is not a group target.

Still to check: shots already in flight (`GrWar_UpdateProjectiles` keeps flying to
the target's place), the destroyed fortress's turrets (bugs.md: forgotten under the
slot, not -slot, so groups aimed at the building keep their target), and a member's
death inside a group that lives on (bugs.md: the dying tank removes the next tank's
stack). A recorder probe that logs `GrWar_UpdateUnitGroup` firing at a group with no
living member would settle it.

## The space battle at 1024x768 (2026-12-23): not seen in the original

The user reported, from the port at about 1024x768: a dark red square left of the
centre, the minimap's frame away from its picture, a dark octagon at the bottom right,
and dark weapon buttons without their clocks. In the code these come from the original:

- The square is the battle minimap's background, `DrawRotoSprite` from (274, 388) to
  (368, 455) given as screen pixels (SpaceBattle_DrawLineOverlay 0x56fe50). The
  outline and the dots are scaled by (W - 1) / 639.
- The camera's glide sets the screen centre (+0x2010, copied to `g_ScreenWidthHalf`
  each frame at 0x583102) to a fixed 320.0 or 160.0 (0x58af66, 0x58aff8, 0x58b15d,
  0x58fe51). `Scene_RenderView` uses it unscaled, so the 3D view and the starmap's
  minimap frame (a view-space model) move to x = 320 pixels on a wider screen.
- The buttons' icons (ikon<n>.xvb) and the retreat button (the octagon) draw black:
  0x40000 is forced on the icon object and inherited by its parts (mask 0xfffeffff),
  so they take none of the icon's ambient light, and `Render_DrawObject` (0x5053d9)
  zeroes a lit vertex with no lights.

To do: a space battle of the original at 1024x768 (a screenshot, or a run of
battle98400.rpl), to see whether it looks the same. If it does not, one of the readings
above is wrong.

## The scenario, campaign and tutorial starts: ported, not checked against a recording

`core/scenario.cpp` reads the .scn files (Scenario_LoadFile, 0x52c817) and starts the
.dsc scenarios (Scenario_StartSinglePlayer), the campaign (MainMenu_StartCampaign,
InitializeCampaign) and the tutorial maps (Tutorial_StartGame). They load headless:
the twelve scenario\*.scn files (the planet, fleet and building counts match the
files' lines), the five tutorial maps, and the campaign for all three races.
Kémkedés starts on screen from the scenario panel. No recording starts a scenario, a
campaign or a tutorial, so none of these starts has been compared step by step with
the original. A recording of each (from the main menu, with `IG2REC_WAR` off) would
settle the reader's field stores, the GetRandom order of InitializeCampaign (story
lines 0x50c, 0x518, 0x532, 0x533) and the start's later steps.

Still missing on these paths:
- Story_Start: the "story" key in five scenarios (intruders, lightheart, neighbors,
  protect, swarm), the campaign's main storyline, the tutorial's debug story;
- Tutorial_StartScript (the tutorial's script engine);
- the campaign intro videos.

The campaign screen in the menu is ported too (2026-12-18) and starts the human
campaign on screen. No recording opens it. Two things in it need the original:
- the races not chosen take, while a race moves in, the z of the race placed before
  them; before the chosen race that is a stack word whose low three bytes are 0xffffff
  (the hover light's colour) and whose top byte is never set. The port takes 0 (z about
  2.3e-38), so those emblems sit at z 0 until the chosen one is placed;
- the galaxy's sprites draw over the emblem as it flies to the camera; whether the
  original's do is not known.

## Winning, losing and the high scores (2026-12-18): no recording

`core/endgame.cpp` ports Game_Win, the player's defeat (HandleEmpireDefeat's
Net_ExitToMainScreen path), Net_ExitToMainScreen and the high scores
(Scenario_LoadHighScores, Scenario_SaveHighScores, HighScore_Qualifies,
HighScore_Add). The menu's name entry (field 0x99) adds the score. On screen this was
checked with IG2_INPUT's `win` action only: no recording loses a game or
wins a scenario. campaign2-end wins a campaign (below).
- Game_CheckVictory's two Game_Win calls and the defeat now return to the main menu
  (view 0xf) where they used to stop the port. A recording that ends in a win would
  check the frame on which the view changes and what the core does in between. In
  campaign2-end the port calls Game_Win in the same step as the original (tick 55,303);
  the recording has nothing after it but the menu.
- The crc is the port's reading of Checksum_XorBytesIntoRing (the bytes of the ten
  scores and names XORed round a ring of three ints). No original registry with
  scores has been compared, so a score the original wrote may fail the port's crc
  and fall back to fabscr.txt.

## The openings' laser boxes: the game's rand() while a screen opens

UI_DrawLaserBox (ported 2026-12-18, `ui/laserbox.cpp`) takes up to 87 CRT `rand()`
calls a box each frame. That is 3 for the beams' colour, then for each of the 4 points
20 for the sparks' speeds (2 for each of the 10 sparks; fewer when fewer of the 1500
slots are free) and 1 for the flare's size. The boxes draw while the
research, design, help and options screens open. So a player who opens one of these
screens moves the game's random numbers, in the original as in the port. The
setup_check vectors never open these screens. A recording that opens each of them
during a game (and then plays on) would check how many draws the opening makes, and
in what order.

## The message's map (2026-12-18): no recording

No recording or save shows a story message with a map, so `ui/messages_map.cpp` was
checked only with IG2_INPUT's `msgmap` on a free game. Open:
- GDI's StretchBlt of mesmap.bmp onto the map's size: the port takes source pixel
  (x * sw / W, y * sh / H). GDI's own choice of pixels (and its default BLACKONWHITE
  mode when shrinking) may differ by a pixel row or column.
- MessagesUI_DrawMapMarkers draws with DrawPixel → DrawDot, which takes 640x480 units,
  at g_MessagesUI_MapX + x, which are screen pixels. Above 640x480 the blinking markers
  land outside the map (by 1.6 at 1024x768). Ported as read; worth a look in a
  recording of the original at 1024x768 with a campaign message that has a map.
- The rings' cos/sin and ftol run in x87 extended precision in the original; the port
  uses long double for the sums, double for cos and sin.

## The tutorial (2026-12-19): no recording

No recording plays a tutorial, so `core/tutorial.cpp` was checked only on screen
(IG2_INPUT `tutorial:1`). Open:
- The original's quirks kept: Tutorial_CountPlayerTanks counts every planet's ground
  tanks whoever owns them; GIVE KILLER/KOLONIZALO FLEET pick the player's last planet
  but never the galaxy's last one; TIME reads its second number twice (v * 61);
  PLAYWAV leaves g_Option_SoundVolume at 60; TYPE stores the character after a CR LF
  even when it is the closing '"'; DISABLE TRADERS gives the traders story id 0x29a;
  the echoes of DISABLE ALL BUILDINGS ("ENABLE BUILDINGS") and DISABLE NEW SPIES
  ("MAKE AN EMPIRE IRRITATING ME"); GAMESPEED's force argument is a leftover register
  (the port passes false); "research laser 2.0" sets 0x9840e5 + player to 3.
- The speech sets the typing speed (text length / file size * 8000): the port reads
  the mfx file's size on disk while not playing it.
- Starting with no planet of the player, GIVE ... FLEET reads an uninitialised planet
  number in the original; the port takes 0.
- A ground slot used with no object (after an original save's load) is skipped by the
  tank count; the original reads its stale pointer.

## The cheat console (2026-12-19): no recording

No recording types a console command, so `core/console.cpp` is unchecked against the
original. Read in the asm: r's CompleteResearch(player, item) for items 192..1, and
dgo's __ftol of the float at +0x44 for kinds 1 and 2. Open:
- dlakossag and dgenciv draw the C runtime's rand(). That stream is not one the
  checker compares.


## The fleet icons and the profiler grid (2026-12-19): read in the asm

- Starmap_DrawFleetIcons: Sprite_DrawFrameClippedBlend's third argument is x. The asm
  passes ftol(sx - 14) there, and ftol(sy - 10) as y; the port had the two swapped. The
  icon frames are 30 x 22, so the asm's offsets centre them. Not compared with the
  original's screen.
- The fleet names, the cheat's line and the +0x52 & 0x84 mark are unchecked: no
  recording has them.
- Debug_DrawProfilerGrid: nothing in the exe adds to g_Debug_ProfilerCounters, so the
  grid is always 1..80 with a 100 at 1.
- Starmap_UpdateWormholeEffects calls the C runtime's rand() for each glow, every 5th
  tick. It is not ported; it waits for the effect list and the campaign (wormholes come
  only from story 239).

## The player's commands the front end sends (2026-12-19): read in the asm

No recording gives these commands, so each one was read in the asm only.
- **Starmap** (UpdateStarmapVisuals, 0x5c7490):
  - 0x17 (planet, slot) removes an orbit unit for its sell value. Any empire may
    remove any planet's unit.
  - 0x1a (planet, 0x40 bytes) copies a production queue when the sender owns the
    planet.
  - 0x400 (planet, target) writes the redirect byte +0xac.
  - 0x406 and 0x407 set the speed and the pause, forced.
  - 0x40f (planet), the console's dgy, sets the work left of both production entries
    to -1.
  - 0x3fc and 0x3fd (text) show the notice "name: text" in colour 3, or "name text"
    in colour 7.
- **Colony** (ProcessColonyViewCommands, 0x462dd0):
  - 0x23 adds a waypoint to the ground group's list. The port keeps that list now
    (GroundUnit::waypoints, port save format 3). GrWar_UpdateUnitGroup moves the
    group to the next waypoint.
  - 0x27 starts the self-destruct countdown at 399 ticks; 0x12c sets it to -1.
  - When the countdown reaches 0, DestroyColonyBuildings (0x409120) runs. It is ported
    with its rand() counts on the colony screen: 46 per building, plus 30 once the
    countdown is not 0. Its wreck markers made off the colony screens wait for the next
    colony screen (colony_wrecks_planet -1).
  - 0x133 pays off a building's damage. The cost is
    ftol(damage * g_Item_Price / hit points); the status line shows text 3/2/10 when
    the money is short. Then AdjustUnitHealth runs six times.
- **Space battle:** 0x75, the console's allweapons, adds one of each weapon 0..19 to
  each of the empire's objects in the 10 battles. The console sends it, then 0x3fd
  "added all weapons", through Game::send_command.
- **Still unported:**
  - 0x6f, a network battle start.
  - 0x401..0x405, network only.
  - The console's destroy (0x76).

## The solarian5 recordings (2026-12-23): storyline 560 with the volcano ignored

From slot 15, solarian4's autosave of 2336-07-01. **solarian5: 769 steps; solarian5-2: 8,206 steps; 0
with differences, nothing changed.** Archived in `~/ig2-recordings/2026-12-23-solarian5/`.

- Message 8020 ran out unopened after 120 days (story 802's expiry branch); 8021, automatic and
  without an answer, then opened by itself. The recorded pictures show it (solarian5-2, tick 874).
- The volcano erupts (8228), 802 ends, and story 560 takes its other branch: 5611 and story 804, which
  ends with the third pirate planet taken (planets 100, 101 and 103, clock 42157760).

## The solarian4 recording (2026-12-23): the Solarian campaign, storyline 560, to its victory

From the rich slot 12, 100,526 ticks. **62,855 steps, 0 with differences, without a change to the
port.** Archived in `~/ig2-recordings/2026-12-23-solarian4/`, vectors in `run/vectors/solarian4`.

- Tick 64,994 (the checker's fault): a trader's choice of a planet (stream 14) had one planet more in
  the port. At tick 64,782 the player sent the giga-bomb to planet 44: the star map's command 0x12
  raises story event 0x12 without a game command. Story 402 takes the planet away 60 days later. The
  checker now passes events 0x11, 0x12 and 0x19 on alike (for 0x11 it also removes the unit).
- The first message that ran out: 1722, never opened, 50 days (StoryMsg_RemoveExpired). Which offers
  can be left and which open by themselves is in stories-to-record.md.
- Storyline 560's messages 5613, 5614, 5615 and 5617 cannot come: nothing starts timer 0x1ff7. An
  oversight of the original, kept.
- The victory is story 858's, as in campaign2-end, in the step after the last tick (seen with a made-up
  tick after the last). Empires 2 to 7 were gone; empire 8 still had 7 planets, the player 84.

## The shinari2 recording (2026-12-22): the Shinari campaign to its victory

From the rich slot 11, 132,305 ticks, 32 game years, storyline 550. **76,733 steps, 0 with
differences.** Archived in `~/ig2-recordings/2026-12-22-shinari2/`, vectors in `run/vectors/shinari2`.

- Tick 92,839 (the checker's fault): the original's speed fell to 1 and the port's did not. The
  hired ship of story 242 (fleet 43) had been dismissed in the fleet panel at tick 92,659. The
  panel raises story event 0x19 (fleet, design), which removes the ship; the checker did not pass
  it on, so the port's ship lived and held up another fleet for a tick. `ig2rec.py` now writes
  the event's record (0xba33f8, 0xba4234, 0xba4238) and setup_check runs the event.
- The star map raises events 0x11 and 0x12 as well (`ui/starmap_mouse.cpp`); the checker passes
  them on since solarian4, which has a 0x12. 0x11 is not in any recording yet.
- Tick 122,738 (fixed, a bug of the port): stories 861 and 862 took the Kra'hen's name through the
  original's pointer (g_Empire_RaceNames_Krahen), which points into the original's own heap. The
  port stopped with an exception. Both now use `race_name(game, 5)`; only 861's is seen.
- Two stories end at their own check, in the original too: 22 (the treasure map) finds no planet
  the player has not seen, because slot 11 has them revealed; and 139.
- **The victory is the third kind:** in the step after the last tick only the Solarians are left
  (2 planets), allied with the player since message 8613 ("Help the Solarians"), so
  Game_CheckVictory wins with only allies left. Seen in the port with a made-up tick after the last.

## The krahen-force recording (2026-12-22): the campaign won by force

From krahen3's last autosave (slot 24), 5,329 ticks. **3,855 steps, 0 with differences, without a
change to the port.** Archived in `~/ig2-recordings/2026-12-22-krahen-force/`.

- Empire 1 without a planet from tick 5,022: its days (0x99c638) fall from 100 to 1 at tick 5,328. The
  next day's step defeats it (HandleEmpireDefeat), Game_CheckVictory finds no rival and calls
  Game_Win. The port does so in the same step (seen with a made-up tick after the last); the
  original is in the main menu 7 frames later. So Game_CheckVictory's first win is checked.
- No win video in the sound log: `Anim` links to a drive that was not mounted, and PlayVideo
  goes on when it finds no file. In krahen3 and campaign2-end the menu comes 98 frames after.
- Empire 8's defeat runs in this recording too, and matches.

## The krahen-refuse recording (2026-12-22): the last surrender refused

From krahen3's last autosave (slot 24), 4,318 ticks. **2,684 steps, 0 with differences, without a
change to the port.** Archived in `~/ig2-recordings/2026-12-22-krahen-refuse/`.

- Message 9200 answered with 3 at tick 2,575: nothing happens, story 405 only waits for the 2.
- Empire 1's last planet falls at tick 3,735. It would be defeated after 100 days without a
  planet, or from the 5th day when its strength (0x99c588) is 1, no fleet left. The recording
  ends 4 days on, so Game_CheckVictory's win with no rival left is not in it (krahen-force has it).

## The krahen3 recording (2026-12-22): the Kra'hen campaign to its victory

From the rich slot 10, 197,492 ticks, 32 game years, storyline 710. **107,661 steps, 0 with
differences.** Archived in `~/ig2-recordings/2026-12-22-krahen3/`, vectors in `run/vectors/krahen3`.

- Tick 15,113 (fixed, a bug of the port): the warrior hired by message 2220 (story 222) flew to
  planet 0 instead of 18. `fleet_set_order(story_new_fleet(...), ..., g_StoryNewFleet_Planet)` read
  the planet before the fleet was made: C++ leaves the order of arguments open. The 15 places in the
  story scripts now make the fleet first.
- Tick 48,849 (the checker's fault): a story's draw while the battle screen closes was
  counted twice.
- Tick 162,018 (fixed, a bug of the port): the 20 landing groups on planet 58 fell from other
  heights. The battle's last step had 8 `rand()` calls fewer in the port, and the heights come
  after them. Now counted in the step: a destroyed ship's explosion (three per flash, one per
  sound, 40 in 100 steps at random), its debris (6 each, only while one of the 40 slots is free; a
  piece flies 80 steps), a hit (4 and 3, and 1 for the sound), and `PlayRaceSpeech`, the captains'
  cries (1, at most one in 30 frames, and a phrase rests about 110 frames).
- `SpaceBattle_EmitExplosionFlash` (0x5721f0, before 2026-12-22 PlayExplosionSound) makes a flash, not a sound.
- With `IG2_DBG_CRT` what is left in the battle view is the screen's: `SpaceBattle_ScaleScene` once
  as a battle closes (36 per missile trail), one a frame while paused, and the answers to
  the player's orders (`PlayRaceSpeech` from the mouse; the port moves only its clock there).
- The win: message 9200 answered with 2 (Accept), story 405's timer 0xfd3 a day later calls
  Game_Win in the step after tick 197,492. The recording ends inside that step (the recorder's
  sound log has `brutal_win.bik`); with a made-up tick after it the port calls Game_Win there too.
- 4552 is the Kra'hen message of story 155, which the checklist did not have.

## The captain-money recording (2026-12-22): the pirate captain asked for a dowry

- 2,842 ticks from slot 9 (2346-07-01), archived in
  `~/ig2-recordings/2026-12-22-captain-money/`, vectors in `run/vectors/captain-money/`. **It
  matches at once: 1,613 steps, 0 with differences.** Message 6840's answers 3 and 5 ran for
  the first time.
- Answers 5 (50,000 credits) and 6 (not interested) share one branch (0x620eb6..0x620ef4,
  Story_WinMission): the story ends and no money is paid. That is meant: the captain's reply
  to 5 is "You insult me!". Answer 6 is all that no recording has of story 807.

## The silveda-nofight2 recording (2026-12-22): Silveda's challenge refused

- 834 ticks from slot 8 (2347-01-01), archived in
  `~/ig2-recordings/2026-12-22-silveda-nofight2/`, vectors in `run/vectors/silveda-nofight2/`.
  **It matches at once: 438 steps, 0 with differences.** Story 807's answer 4 to 6841 and
  the story's end by it ran for the first time.
- In campaign2 message 6840 arrives at tick 58,869 (middle of September 2346) and 6841 at
  62,611 (middle of October 2346); the player only read 6841 in March 2347. So slot 8 has it in the
  inbox already, and slot 9 (2346-07-01) comes before both.

## Slot 3 comes after the answer to 6841 (2026-12-22)

- campaign2 answers message 6841 at tick 69,715 and writes save3 at 70,007, so 6841's answer 4
  cannot be given from slot 3 (the checklist said it could). silveda-nofight.bin (4,023 ticks
  from slot 3, first part looked at) has no answer in it; the port matches its 3,193 steps.
  Slots 8 and 9 now hold the autosaves before 6841 and before 6840.

## The silveda-leave recording (2026-12-22): Silveda told to leave the empire

- 2,524 ticks from slot 7 (2349-01-01), archived in
  `~/ig2-recordings/2026-12-22-silveda-leave/`, vectors in `run/vectors/silveda-leave/`.
  **The whole recording matches at once: 1,729 steps, 0 with differences**, nothing changed
  in the port or the checker.
- Ran for the first time: story 807's answer 4 to 8074 (the relations, fleet 0x1f88, the
  story's end). The battle (371 steps copied, 56 orders given) differs only in the copies
  in which an order arrives.
- Of story 807 only the pirate captain's first offer (6840: two answers) is still from the
  code only (answer 4 to 6841 ran in silveda-nofight2).

## The silveda2-2 recording (2026-12-22): the battle with Silveda lost

- 8,471 ticks from slot 7 (2349-01-01), archived in `~/ig2-recordings/2026-12-22-silveda2-2/`,
  vectors in `run/vectors/silveda2-2/`. **The whole recording matches: 6,140 steps, 0 with
  differences**, nothing changed in the port. The five recordings before it still match.
- Tick 1,421 (fixed, the checker's): a menu opened over the battle and closed again (ticks
  1,156-1,166) locks the speed buttons (`g_SpaceBattle_SpeedLocked`, SpaceBattle_LeaveView)
  until the camera's glide ends (0x58a691). `setup_check` freed them only when a speed
  button was pressed, so the battle's end could not set speed 1 and ran on. It now frees
  them when the glide (0xabebb8) reaches 1.
- Ran for the first time: message 8079 and the end of story 807 with it; answer 4 to 8562.
- Open, small: in the battle object 8's rotation matrix (+0xe4..+0x104, the drawn tilt) goes
  its own way at one step between 762 and 766 and is back at the original's some 100 steps
  later. Its place, heading, shots and hits are alike throughout. Probably the bank at the
  end of SpaceBattle_PlaceObjectModel (0x570cf0): its 0.01 thresholds let a last-bit
  difference skip or take one step of it. Same cause as silveda2's +0xe8, not found yet.

## The krahen1 recording (2026-12-22): slot 7 again, played to a defeat

- 32,462 ticks from silveda1's autosave of 2349-01-01 (slot 7; the name is misleading, it is
  the Solarian game) to early 2358, archived in `~/ig2-recordings/2026-12-22-krahen1/`,
  vectors in `run/vectors/krahen1/`. **The whole recording matches: 21,148 steps, 0 with
  differences**, after three fixes in the port and two in the checker. silveda1, silveda2,
  campaign2-end and campaign2 still match.
- Tick 1,064 (fixed, the port): `ship_class_index` (0x572c60) gives hulls 0xc, 0xd and 0xe
  (Transport, Colony ship, Terraformer) the classes 4, 5 and 6; the port halved their
  number like a warship's, so fighters chose their target among the wrong ones.
- Tick 27,265 (fixed, the port; no draw differed, only fleet 53's record in the snapshot of
  tick 30,000): story 856's alien fleet flies to its planet plus two draws of -10..10. The
  first draw is y's (arguments are evaluated from the last), the port gave it to x. The
  other pairs of equal draws in the story scripts were checked against the machine code:
  all in the right order.
- Fixed, the port: ApplyDamageToShip counts the explosion (+0x17c) on all of its
  kill paths. The port did not where a stack of several ships dies at once, so those
  would have gone without an explosion. Nothing in the simulation reads it.
- Tick 1,111 (fixed, the checker's): the battle's end sets the speed back only when no
  screen change plays (0x96e40c). The recording starts in the middle of a load, where the
  flag is set; `ig2rec.py` tick-vectors now writes it.
- `ig2rec.py` start-state skips the battle copies (heap kinds 7..10) a snapshot may hold.
- **`tools/battle_diff.py --battles`** compares every battle of a recording. The 19 here
  (about 5,900 of their steps are copied) are alike in every object, wing and shot. Only
  the copy in which an order arrives differs (it is taken before the order, the port's
  after it), and last bits of floats.
- The defeat: empires 3 and 2 take every planet (ticks 20,815-22,817), planet 17 is taken
  back twice, the player sets off its self-destruct (command 0x27, gone at 32,154), and
  after 100 days without a planet HandleEmpireDefeat runs on the day step of tick 32,463:
  there the original plays temetes.bik and the recording ends, and with one more tick the
  port reaches `game_lose`.
- Ran for the first time: 8071; stories 117 (answer 3) and 118 (1191, 1181); story 856's
  answers 3 to 8562, 4 and 7 to 8563, and 8569.
- (807's answers 4 to 8074 and 4 to 6841 ran later, in silveda-leave and silveda-nofight2.)

## The silveda2 recording (2026-12-22): Silveda as fleet leader, and eight years on

- 32,209 ticks from silveda1's autosave of 2349-01-01, archived in
  `~/ig2-recordings/2026-12-22-silveda2/`, vectors in `run/vectors/silveda2/`. **The whole
  recording matches: 20,129 steps, 0 with differences**, nothing changed in the port.
- Tick 3,275 (fixed, the checker's): the battle at planet 19 ended 25 ticks early.
  SpaceBattle_CheckEnd's turn, one in 100 steps, is skipped while the battle camera glides
  (0xabebb8 between 0 and 1); the port does so too, but the checker did not get the camera's
  value. `ig2rec.py` tick-vectors now writes it. campaign2, campaign2-end and silveda1 still
  match with it.
- Ran for the first time: 8074's answer 5 with timer 0x1f8a, message 8075, her fleet and its
  +10 damage in a battle, the story's end when her ships are gone; story 304's message 3042;
  story 856's answer 3 to 8563 with timer 0x2175 and message 8568.
- **Recorder:** IG2REC_BATTLE wrote no copies in single-player games: it waited for
  `g_Net_SpaceBattleActive`, set in network games only. It now goes by the battle's own
  running flag (+0x1f7e). Checked with a replay of silveda2's first 800 ticks. Recordings of
  games someone played before 2026-12-22 14:00 have no battle copies.
- Open, small: in that replay object 2's +0xe8 (its turn matrix) is one last bit off the
  port's at battle step 5; +0x12c is an unset stack word. No draw or hit differs from it.

## The silveda1 recording (2026-12-22): story 807 again, from campaign2's save3

- 10,296 ticks, archived in `~/ig2-recordings/2026-12-22-silveda1/`, vectors in
  `run/vectors/silveda1/`. **The whole recording matches at once: 6,404 steps, 0 with
  differences**, nothing changed in the port.
- Story 807's allowed-fleet branch ran for the first time: fleet 0x1f86 made and beaten in
  a battle played on the screen (ticks 5,570-6,852; the port's own battle gives the
  winner), message 8074, answer 3, the pirate fleet 0x1f88 sent out. A second played battle
  at 9,745-9,988.
- Still from the code only: 807's answer 4 to 8074 (answer 5 ran in silveda2), a lost
  battle (8079), no fleet (8071), answer 4 to 6841.
- Story 304's message 3041 ran too.

## The campaign2-end recording (2026-12-22): the same campaign, from save6

- 55,303 ticks, archived in `~/ig2-recordings/2026-12-22-campaign2-end/`, vectors in
  `run/vectors/campaign2-end/`. **The whole recording matches: 31,670 steps, 0 with
  differences.**
- It ends with the campaign won: story 858's timer 0x218d calls Game_Win in the step of tick
  55,303, `human_win.bik` starts, three Esc, the main menu. A campaign offers no high
  score (g_Scenario_FileName is empty). Run one step past the vectors, the port calls
  Game_Win from the same story in the same step.
- Ported for it: the player's commands 0x130 (FireSpecialWeapon, already there for the
  computer) and 0x12d (DetonateObject 0x429940, from the machine code, with its rand()
  counts: 700 or 1,400 for the fireball on any screen, 73 for each blast on the colony
  screen, one per sound). 31 strikes and 13 detonations check them.
- The port's colony screen sent the strike's kind as a float (1.0, so a laser strike would
  have been unknown); the recording has an int. Fixed.
- The user saw "a strike" hit their own tanks in the last battle (planet 15). It was the
  Devastator button (tick 53,555) and the Detonator button (53,782), each followed by a
  click on the map: three groups blew up each time among the player's own 17 selected
  groups. The battle had no strike command. No bug of the original.

## The campaign2 recording (2026-12-21): the user's Solarian campaign, slot 1

- `recordings/campaign2.bin` (format 11, 154,161 ticks, snapshots every 6,000) and its
  74 saves are archived in `~/ig2-recordings/2026-12-21-campaign2/`. Vectors are in
  `run/vectors/campaign2/` (`s0` = tick 1, `units.txt`, `tv.txt`). Run:
  `IG2_UNITS=$V/units.txt IG2_FLEETDIFF=1 IG2_TICKS=$V/tv.txt build/port/setup_check --state $V/s0 run/game`.
- All 79 saves load in the port (`convert_save`: no "not ported").
- Stories running in its saves: 4 6 118 124 176 179 199 242 305 311 315 316 400 401 403
  501 680 806 807 816 820 821 854 856 857 858, and 137 in play. Ported now: 4, 124,
  129, 137, 176, 311, 315, 316, 807, 856, 117, 305, 857, 858.
- **Tick 7,048, solved:** a stream-0 draw too few (a wreck marker's tick, 0x439fb0).
  The start state was saved just after a load, with `g_ViewSwitchPending` (0x990a61)
  still set. The main loop (0x4c2280) clears it on its next pass without a screen
  change, but the checker never did, so RemoveUnitGroup made no blast and no wreck
  marker on the colony screen. `setup_check` now clears it on a tick whose view
  did not change.
- **Solved, no fault:** from the snapshot at tick 18,000, fleet 18's name and flag 8 at
  +0x53 differ. The fleet is the player's (owner 1): it was renamed "Flag" on the
  starmap. The text edit writes the fleet record directly, with no command, so the
  vectors do not have it.
- Story 124 (0x7c: an empire's fleet chasing a trader) and 315 (0x13b: a research
  setback) are ported, and the fleet radar event (Story_OnFleetInRadar 0x5dd5fd: the
  radar sets g_StoryTrig_RadarFleet / FleetInRadar and runs the stories).
- **Tick 44,038, solved (checker):** story 820's draws when its message is read
  (Story_ResolvePlanet, FindPositionForNewPlanet) are recorded as screen-frame draws
  (phase 1). The checker stepped them as recorded and then the port made them again
  at the message's W line. Story-code draws of phase 1 are now held like those of
  phase 0 and stepped only if the port has not made them.
- **Tick 46,368, solved:** an AI empire's colony ship took another slot. At tick 43,413
  AI_ProcessColonization's last branch (no planet wanted: Design_DeleteUnits of the
  colony and outpost designs) was not ported; it is now. Design_DeleteUnits reads the
  design of another empire's unit in the empire's own list (past its end for a higher
  index); the port tests the owner first (no effect).
- Story 311 (0x137: a trader with a raider after it) is ported, and a story fleet's
  arrival (+0x18 bit 1: special event 0x10, Fleet_Delete) in the fleet pass.
- Story 129 (0x81: a hidden planet with a research) is ported, with ActivateMission,
  TriggerStoryEvent and Research_PrerequisitesDone.
- Story 807 (0x327: an escort fleet, the pirate fleet 0x1f86, the empire-9 relations) and
  story 316 (0x13c: a planet with radar raised to 2 for 360 days) are ported. Story 316
  loops while the planet picked has *no* radar (its first reading had it reversed).
- Story 856 (0x358: the locked planet, the empire-5 fleet and the tank and ship losses)
  and story 117 (0x75: a trade agreement offer, with Empire_PickRandomAtPeace) are
  ported. Story 856's fleet 0x2171 is ordered at fleet `g_FleetCount + 1` (the loop's
  end, not the nearest fleet found): the original's.
- Story 117 and the one before it passed the race-name pointer as a data-image address;
  both now give race_name().
- Tick 97,000 (fixed): the player pressed x16 on a played battle's screen, and the
  checker's speed change was refused because g_SpaceBattle_SpeedLocked was still 1. The
  battle screen releases the lock once its entry glide is done. With no screen in the
  checker, a speed pressed on view 0xb now clears the lock (and restores the options
  lock from g_SpaceBattle_SavedScreenLock13) first.
- Tick 97,164 (fixed): the player left the battle for the options screen (view 13) at
  96,871 and came back at 96,899. The port's space_battle_leave_view stands for both of
  SpaceBattle_LeaveView's calls, but it did not free the scene (+0x1f7c stayed set). So
  the return skipped SpaceBattle_SetupScene: +0x2008 stayed 1, and the scene was not
  animated or its ships selected again. A fighter wing then fired one battle frame late.
  The leave now frees the scene state.
- Tick 99,574 (fixed, checker and vectors, not the port's path search): the enemy
  tanks of planet 57 turned at 0.7 in the port and 0.65 in the original, so they stood
  elsewhere and blocked other cells for the player's tanks. The recorder's state save
  at tick 96,000 sets every group's +0xe0 to 0.65 (GrWar_SerializeUnitGroup). The
  checker repeats that at each snapshot (N line), but tick-vectors wrote only the
  first 8 snapshots by default, to 42,000. Vectors of a long recording need
  `--snapshots 100`. Opening the colony screen also places the groups again and sets
  their +0x150 (the speed on the slope): 6 to 3 at tick 99,354. The U lines now carry
  +0x150, and the checker takes it with the height.
- tick-vectors searched the 798 screen ranges for every write; a sorted search makes
  campaign2's vectors in 20 s instead of over 20 minutes, byte for byte the same.
- `IG2_UNITDIFF=1` prints the ground groups whose place after a step is not the
  original's. Off the colony screen the recorder looks at the groups only every 10th
  tick, and those lines are a step apart, not real differences.
- Tick 103,426 (fixed): stories 152, 153, 155 and 156 ported (152, the earthquake, runs
  in campaign2; the other three were read from the code and have not run).
- Tick 113,161 (fixed): stories 857 and 858, the human campaign's last two, with what
  they need: Diplomacy_AddSpecial / RemoveStoryOption, Story_OnDiplomacyAnswer, the end
  actions 3 and 7, Diplomacy_SetNonaggressionPact. 857's start matches; its answers and
  858 have not run in a recording.
- Tick 122,412 (fixed, a bug of the port): a space battle at another moment than the
  original's. It began at tick 115,873, where planet 57 revolted to empire 7 inside the
  economy pass. The original reads the planet's owner again at each use, the port kept
  the owner from before the revolt: the planet's auto-build and taxes counted for the
  old owner in that pass, and empire 7 built elsewhere.
- Morale 10 too high for one economy pass (fixed, a bug of the port; ticks 52,808,
  79,242, 88,351): exp(log(x) * 1.5) of a square number is truncated, and the double
  log gave 215,999.99999999962 for 3,600. The original's log leaves an extended value on
  the x87 stack. Long doubles give the original's truncated value for every x to 40,000
  (the inverse: to 4,000,000), compared with the exe's own code run in a 32-bit process.
- `ig2rec.py pages REC LO:HI -o FILE` writes the recorder's page hashes, and
  `IG2_PAGES=FILE` prints the ticks where a page of the port's stops or starts being the
  original's. This finds the tick of a difference that a draw shows thousands of ticks
  later. `IG2_PAGES_SOLVE=TICK` also solves the hash for one differing word.
  `IG2_FLEET_TRACE=TICK` prints each fleet's changes of owner, order and target. The
  planet pages 0x970000..0x979fff of campaign2 match at every tick to 123,420.
- **The whole recording matches (2026-12-21): 84,245 simulation steps to tick 154,161, 0 with
  differences.** The last two stops were story 305 (123,420) and the lightning weapon (132,278).
- **Story 305** (0x131, the news of a trader's fleet) ran in it; **307** (0x133, the way through a
  wormhole) is from the code only. 307's original clears the weighted pick inside its loop, so the
  last fitting wormhole is taken, not a random one.
- **Money over 2^31, solved:** the port showed $-2147483648 for the user's 10 billion. `__ftol` stores
  64 bits and returns the low 32; the port's `ftol` helpers did an int conversion. All of them now go
  through int64_t. The original's bar shows a positive number too (the low 32 bits, cut
  to the bar's length).
- `Starmap_UpdateSimulation`'s mark on the fleets of a running space battle (+0x52 bit 0) is ported.
