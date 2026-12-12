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

### 11. What the first tick changes before the snapshot

- The recorder's first `.data` snapshot is taken after tick 1, so the set-up's
  result can only be compared once the tick is ported too. Seen in the 2026-12-12
  recording: computer empires 2-8 and 11-16 have 2 more unit designs, radar factor
  1.5 and upgraded radar levels, the diplomacy matrix (6,090 bytes), planet weather
  (672 bytes of `g_PlanetData`), info strings and chart history. A snapshot right
  after `InitializeGameSession` returns (caller of the session's last call) would
  split the two.

### 12. Unit designs are on the heap

- `g_EmpireUnitDesigns[empire]` points to heap arrays the snapshots do not hold;
  the port's designs are unchecked until something that uses them (fleets, saves)
  is compared.
