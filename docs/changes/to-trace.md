# Things still to trace

Open questions found while making replays match. Each entry says what is seen, where,
what is known, and how to go at it. When one is solved, move what was found into the
file it belongs to (game.md, saves.md, ig2source `docs/bugs.md`, ...) and delete the
entry here. Started 2026-12-12.

## Replays

### 1. Ground state differences between a reference and its replays (highest priority)

Most were screen code landing on the other side of a step; script version 14 makes
replays follow the recorded main-loop passes, which removed them (slot 6: 8 ticks of
7,284 to 4, two replays identical). What is left:

- **Drag selection differs between replays (seen at tick 4,757, planet 91):** the same
  mouse messages in the same passes (a left-button drag on the colony screen) select
  units 1, 9, 13 in one run and unit 11 in another, and the order goes to them
  (+0xec target 300 or 240, +0xf0, +0xf4). The old pacing did it too. Selection hits
  units by their drawn position (scene objects and camera, not held). How: find the
  selection code in `Colony_HandleInput` / `HandleGroundWarInput`, record what it
  selected (as the landing cell is recorded) and hand that over.
- **Another draw at tick 4,265 (planet 90), reference `v7ref`:** both replays agree
  with each other but not the reference: `GrWar_InitializeUnitGroup` drew in the
  reference, `ProcessUnitAttack` in the replays. Objects 2, 4–7, 35 differ in
  +0xa8..+0xdc (small floats, 30 before the tick). Find the writer of +0xa8 and what
  it reads.
- **Unit flags at tick 2,717 (planet 92):** after the landing click the reference's
  units have +0x188 bits 0x260 set, the replays' not; +0x150 differs. Probably the
  same click handling as the drag selection.
- **Colony background (ground record +0x8d4) at ticks 1,379 and 3,357:** re-picked
  with the weather in `RecalculateEmpireEconomy` (0x45fc90), `rand() % 20 + 1` steps
  from `g_ColonyBackground_Cursor`; the pick skips the planet on screen when
  `g_Starmap_CurrentViewMode` is 1. Planet 87 got another value at tick 2,717 and was
  skipped at 3,356 in a replay. Only drawing reads it.
- **Tools:** `ig2rec.py held --fields`; `scratchpad/heldbad.py REF REPLAY` (each
  differing field, before / reference / replay); `scratchpad/passes.py` and
  `scratchpad/inputs.py REC TICKS` (passes and messages); `IG2REC_TRACE_TICKS` for
  `field:` notes.
- **Note:** the slot 6 reference is a replay of the 2026-12-11 recording, which has no
  held state and leaves it at tick 2,902; each reference run plays on differently from
  there (7,284 or 4,797 ticks). A fresh recording would give a fixed reference.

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

- About every other replay of the 86-minute slot 2 session diverged at the planet 87
  ground battle (tick 93,974). Still so on 2026-12-12 with format 8, zeroed heap blocks
  and recorded passes: one of two replays matched all 103,513 ticks, the other drew
  in `GrWar_SwitchGroupsToDesign` where the original formed a unit group
  (`GrWar_InitializeUnitGroup`). Two replays of one script choosing differently in a
  ground battle, like the drag selection in entry 1: trace them together. The slot 2
  recording is format 4 (no held state), so the replay has nothing to put back there.
  Kept: `run/game/recordings/x7s2a.bin` (matched) and `x7s2b.bin` (split).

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
