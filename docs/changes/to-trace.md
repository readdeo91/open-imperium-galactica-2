# Things still to trace

Open questions found while making replays match. Each entry says what is seen, where,
what is known, and how to go at it. When one is solved, move what was found into the
file it belongs to (game.md, saves.md, ig2source `docs/bugs.md`, ...) and delete the
entry here. Started 2026-12-12.

## Replays

### 1. Unit floats differ between a reference and its replays (highest priority)

- **Seen:** slot 6 reference `n7ref` against `n7a`/`n7b` (and earlier `l7*`, `m7*`):
  from tick 2,718, about 560 of 7,284 ticks leave different ground state on planet
  92. Almost all are the last bits of floats at object offsets 0x2c–0x5c (a rotation
  matrix) of a few units; e.g. tick 2,919, unit 29: 1.0000020 against 1.0000021.
- **Known:** the two replays agree with each other exactly, so something the
  reference's run had is not put back in replays. The x87 control word is 0x27f in
  all runs (the `fpu:` notes), so it is not precision or rounding mode.
- **Suspect:** the units' 3D scene objects. The pointer fields the hold skips (0x94,
  0x160–0x178, 0x19c, 0x234, 0x270) point at memory that is not held. If the
  orientation is computed from a scene object's matrix, replays start each tick from
  their own.
- **How:** find the code that writes object +0x2c–0x5c, list what it reads, and check
  each input against what the hold covers. `scratchpad/helddiff2.py REF REPLAY TICK
  1,92,UNIT` prints a unit's fields before and after a tick.
- **Matters because:** a port check would see these as ground battle differences.
  It may also mean a recorder change, so recordings made before the fix might need
  redoing for ground battles.

### 2. A few real ground state differences in the same runs

- Tick 2,718: landing units (objects 15, 21–25): drop heights.
- Tick 3,634: planet 90's units 0–42: flags +0x188 differ by 0x20020000 / 0x60020000
  bits, +0x284 by 0x01000000, and +0x150 for some.
- Tick 4,757: planet 91 units 9 and 12: +0xec, +0xf0, +0xf4.
- Probably the same cause as entry 1 or a missing input of their own; look at them
  once 1 is solved.

### 3. Every run ends in a crash at its last tick

- **Seen:** `n7ref`, `n7a`, `n7b` all crash at 0x463259 reading 0x188 (a null
  pointer + 0x188) in their last tick. Before fresh heap blocks were zeroed, the same
  runs crashed at 0x463482 reading a different leftover address each time.
- **Unknown:** whether it is the game's own bug or how the scripts end the game. The
  stack's first entries are in the CRT (0x661832, 0x661f70) then 0x466c64.
- **How:** read the code at 0x463259 and 0x466c64 and what calls it at the end of a
  script.

### 4. Slot 2 runs split at tick 93,974

- About every other replay of the 86-minute slot 2 session diverged at the planet 87
  ground battle (tick 93,974). Not re-checked since format 8, held state and zeroed
  heap blocks. Probably the same leftover-memory causes; replay it twice to see.

### 5. Old user recordings past their first ground battle

- The slot 1 sessions of 2026-12-11 cannot be replayed past tick 125,066 (planet 92):
  they have no held state and no reads past lists. Not fixable after the fact; a new
  recording replaces them.

## Game bugs, only partly known

### 6. Guard post read past the unit list has never been caught

- `GrWarAI_ReturnGroupToPost` (0x43a940) reads a unit at an unset post index; the
  recorder hooks it (format 8), but no recording has had such a read yet. Unset posts
  (0x01010101, 0x09090909) were seen in memory. With zeroed heap blocks an unset post
  is now 0, which points at building 0: check whether that path still happens at all.

### 7. How long a click can wait before it is carried out

- A space battle move order for a cleared battle crashes the game (now dropped by
  the recorder). In normal play the window is the time between the click and the
  command being carried out, in single player and over a network. Not measured.

### 8. Do the leftover save bytes matter after a load?

- Particle records' fields 0x20–0x34 and the spare building entry are saved with
  leftover bytes (now zeroed by the recorder). Not checked whether anything reads
  them after a load.

### 9. Three save values that differ between a reference and its replays

- Save blocks 197 and 198 (floats, e.g. 13.25 against 21.7) and 2001 (an int, 4
  against 11) near the start of the save. Two replays agree; the reference differs.
  Not identified: map the blocks to `ReadWriteSaveData` calls (`scratchpad/savenp.py`).

## Names and memory not settled

### 10. What `g_Planet_BuildingSlotsAlloc` (0x99e5f4) counts

- `recorder/ig2.h` says "table entries − 1"; `realloc_or_array_resize` allocates
  count + 2 entries and the save writes count + 1. Settle it and fix the names.csv
  note in ig2source.

### 11. Memory the zeroing does not cover

- The grown tail of the CRT's `realloc`, direct `HeapAlloc` calls, and the stack.
  If a run-to-run difference turns up in a field none of the holds cover, check
  these. (Zeroing the stack every tick made runs differ more: `IG2REC_STACK_FILL`.)
