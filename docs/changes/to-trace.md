# Things still to trace

Open questions found while making replays match. Each entry says what is seen, where,
what is known, and how to go at it. When one is solved, move what was found into the
file it belongs to (game.md, saves.md, ig2source `docs/bugs.md`, ...) and delete the
entry here. Started 2026-12-12.

## Replays

### 1. Ground state differences between a reference and its replays (highest priority)

- **Seen:** slot 6 reference `n7ref` against `n7a`, `ig2rec.py held --fields`: 8 of
  7,284 ticks differ beyond the unit matrices' tolerance.
  - tick 1,379: planet 92's ground record
  - tick 2,718: landing units 15, 21–25 (drop heights)
  - tick 3,357: planet 87's ground record
  - tick 3,634: planet 90's units 0–42, flags +0x188 (0x20020000 / 0x60020000 bits),
    +0x284, +0x150
  - tick 3,792: planet 90's units 21–28
  - ticks 4,785, 4,789, 4,792: planet 91's units 14–22, +0x264..+0x26c
- **Traced (2026-12-12, `IG2REC_TRACE_TICKS`, `field:` notes, run `s7ref`/`s7a`):**
  every one of these fields is written by screen code (drawing, the colony scene
  update, input handling), not by the tick. The reference and the replay run the same
  frames per tick, but not the same main-loop passes (576 of 4,797 ticks differ in how
  frames and ticks fall into passes, mostly around screen switches), so the screen code
  runs on the other side of a step. The replay is kept on track anyway: the held state
  it puts back at every step has the reference's values.
  - +0x188 bit 0x40, +0x150, matrices: `GrWar_UpdateSelectionVisuals` (0x41a4b0, per
    drawn frame from `Colony_UpdateScene`) clears 0x40 and recomputes +0x150.
  - +0x264..+0x26c (landing drop offsets): advanced by the scene update before drawing,
    not by the tick (no tick code writes them; the tick 2,718 frame came before step
    2,718 in the reference and after it in the replay).
  - +0x188 bits 0x200, 0x20 and +0x284: set in frame code, cleared at the start of a pass
    (tick 3,634: a screen switch, 110 frames in the reference against 214).
  - +0x188 bit 0x8: unit selection, set and cleared by `Colony_HandleInput` /
    `HandleGroundWarInput` (tick 3,792: cleared one pass earlier in the replay). Ground
    code reads it (selected units of the player).
  - Ground record +0x8d4 (`g_PlanetData_Background`): the colony background,
    re-picked with the weather in `RecalculateEmpireEconomy` (0x45fc90) as
    `rand() % 20 + 1` steps from `g_ColonyBackground_Cursor` (0x8304f4). The pick skips
    the planet on screen (`g_Starmap_CurrentViewMode` 1). Planet 87 at tick 2,717 got
    0xb in the reference and 4 in the replay; why the cursor or draw differed there is
    not traced. Only drawing reads it.
- **Open:** whether to make replays repeat the recorded passes exactly (the recording
  has them: `RecPass`), or to compare these screen-written fields apart from the rest.
- **How:** `ig2rec.py held --fields`; `scratchpad/heldbad.py REF REPLAY` lists each
  differing field with its value before, in the reference and in the replay;
  `scratchpad/passes.py REF REPLAY TICKS` compares the passes.
- **Matters because:** a port check would see these as ground battle differences.

### 2. Every run ends in a crash at its last tick

- **Seen:** `n7ref`, `n7a`, `n7b` all crash at 0x463259 reading 0x188 (a null
  pointer + 0x188) in their last tick. Before fresh heap blocks were zeroed, the same
  runs crashed at 0x463482 reading a different leftover address each time.
- **Unknown:** whether it is the game's own bug or how the scripts end the game. The
  stack's first entries are in the CRT (0x661832, 0x661f70) then 0x466c64.
- **How:** read the code at 0x463259 and 0x466c64 and what calls it at the end of a
  script.

### 3. Slot 2 runs split at tick 93,974

- About every other replay of the 86-minute slot 2 session diverged at the planet 87
  ground battle (tick 93,974). Not re-checked since format 8, held state and zeroed
  heap blocks. Probably the same leftover-memory causes; replay it twice to see.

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
