# Things still to trace

Open questions found while making replays match. Each entry says what is seen, where,
what is known, and how to go at it. When one is solved, move what was found into the
file it belongs to (game.md, saves.md, ig2source `docs/bugs.md`, ...) and delete the
entry here. Started 2026-12-12.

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

### 2. Every run ends in a crash at its last tick

- **Seen:** the slot 6 runs `n7ref`, `n7a`, `n7b` (deleted 2026-12-12; any new
  slot 6 run shows it) all crash at 0x463259 reading 0x188 (a null
  pointer + 0x188) in their last tick. Before fresh heap blocks were zeroed, the same
  runs crashed at 0x463482 reading a different leftover address each time.
- **Unknown:** whether it is the game's own bug or how the scripts end the game. The
  stack's first entries are in the CRT (0x661832, 0x661f70) then 0x466c64.
- **How:** read the code at 0x463259 and 0x466c64 and what calls it at the end of a
  script.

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

### 5. Guard post read past the unit list has never been caught

- `GrWarAI_ReturnGroupToPost` (0x43a940) reads a unit at an unset post index; the
  recorder hooks it (format 8), but no recording has had such a read yet. Unset posts
  (0x01010101, 0x09090909) were seen in memory. With zeroed heap blocks an unset post
  is now 0, which points at building 0: check whether that path still happens at all.

### 6. How long a click can wait before it is carried out

- A space battle move order for a cleared battle crashes the game (now dropped by
  the recorder). In normal play the window is the time between the click and the
  command being carried out, in single player and over a network. Not measured.

### 7. Do the leftover save bytes matter after a load?

- Particle records' fields 0x20–0x34 and the spare building entry are saved with
  leftover bytes (now zeroed by the recorder). Not checked whether anything reads
  them after a load.

### 8. Three save values that differ between a reference and its replays

- Save blocks 197 and 198 (floats, e.g. 13.25 against 21.7) and 2001 (an int, 4
  against 11) near the start of the save. Two replays agree; the reference differs.
  Not identified: map the blocks to `ReadWriteSaveData` calls (`scratchpad/savenp.py`).

## Names and memory not settled

### 9. What `g_Planet_BuildingSlotsAlloc` (0x99e5f4) counts

- `recorder/ig2.h` says "table entries − 1"; `realloc_or_array_resize` allocates
  count + 2 entries and the save writes count + 1. Settle it and fix the names.csv
  note in ig2source.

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

### 12. Unit designs are on the heap

- `g_EmpireUnitDesigns[empire]` points to heap arrays the snapshots do not hold;
  the port's designs are unchecked until something that uses them (fleets, saves)
  is compared.

## The port's simulation tick

### 13. Single-player games queue network messages

- `g_Multiplayer_GameActiveFlag` (0x99c581) is 1 in the s50 single-player recording,
  so `SyncMultiplayerState` (misc.c 88440) appends its messages to the network
  buffer there too (`Multiplayer_AddDataToBuffer`). Who reads that buffer in a
  single-player game, and whether a queued 0x1b (empty fleet: `UpdateStarmapVisuals`
  deletes it) or 0x41 (a cancelled diplomatic offer) ever acts, is not traced. The
  port logs these sends as not ported (first at tick 8,534: an AI fleet emptied by
  `Fleet_RemoveUnit` that belongs to the player's empire).

### 14. The half-year autosave's other side effects

- `ProcessSaveData` (save.c 82) in write mode resizes `g_Fleets` and `g_FleetUnits`
  to count + 100 (ported). It also rebuilds the mission, story history, pending-story
  and viewed-message arrays and the wormhole emitters; whether writing leaves any of
  that changed is not checked yet (`.data` matches after ticks 6,242, 15,242, but
  the heap lists are not compared).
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
- The float steps assume the x87 runs at double precision (53 bits). Every damage so
  far has matched; a recording with the Paralyser's `members × 40 / members` chance
  would test a division.

### 19. The story scripts

- No recording has started a story yet (demo-mode games run none: the mission table,
  the end and start queues and the story messages stay empty in all six). The port
  runs the story pass only in that state (`update_story_state`), where it clears the
  trigger flags; a running story throws. The scripts themselves (0x5dd000–0x642000)
  are not ported. A campaign recording is needed before porting them.
- `Story_TickTimers` forgets an earthquake 10,000 ms of wall clock
  (`g_CurrentTickCount`) after it began, which a recording cannot replay exactly; it
  throws for now.

### 20. What the original's load changes

- The port's saves restore the state exactly, so a loaded game goes on as if it had
  not been saved. The original's load does more than read: `ProcessGameSaveLoad`
  mode 1 runs `InitializeGameSession(0, 5, 0, 0)` first, `ProcessSaveData` rebuilds
  some lists (every planet's ground battle lists are `malloc`ed again, so empty ones
  get a block), and every load ends with `InitGameVariables` and
  `CleanupGameResources`. A player who loads an original save can therefore see a
  game that parts from the one that was saved. Which of these changes reach the
  simulation needs a recording that loads a save the same run wrote (the recorder
  supports load starts, `START_LOAD`).
- The save's file-side globals (`g_CompressedData_Size`, `g_Save_BufferSize`,
  `g_Save_BufferOffset`) depend on the original's zlib output; the port does not set
  them.

### 21. Checking human-played sessions (played battles, stories)

- Every new-game recording so far is computer-played, so no played battle (the
  battle screen, view 0xb; the colony view's ground battle), story script or player
  command has been checked. The human sessions (slot 1 and slot 2 plays, slot 6, ...)
  have all of them, but start from a save, which the port does not load.
- Plan: start the checker from a snapshot of such a session instead of a new game.
  The snapshot's `.data` is complete; of the heap the recorder copies only fleets,
  ground objects (with member hit points and paths) and building tables
  (`REC_HEAP_COPY`, `HELD_*`). Missing for a start: the fleet-unit list
  (`g_FleetUnits`), each empire's unit designs (`g_EmpireUnitDesigns`), the
  proximity grids, the battle loss lists, and the lists `Game` keeps from files
  (diplomacy specials, mafia names, info strings). Steps: the recorder copies those
  with a start snapshot; `ig2rec.py` writes them as a port save (core/save.h); the
  checker loads it and checks the ticks after it. The sessions can be recorded again
  with the new recorder by replaying their scripts (`IG2_REPLAY`), which match the
  original.
