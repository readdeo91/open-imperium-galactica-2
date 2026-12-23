# Recordings and replays: what it took

This is the story of the recorder and the replayer so far: what they are for, what
had to be solved to make a replay of the original game repeat a recorded session,
where things stand, and what is still open. The [recorder reference](recorder.md) is the
reference (settings, hooks, file format, commands); this document explains why the
pieces are there. Written 2026-12-10, two days after the first recording.

## Why record and replay

The port has to behave exactly like the original `ig2nt.exe`, bugs included. To check
that, we need the original's behaviour in a form a program can compare against:

1. **Record** a real session of the original: every simulation tick, every random
   draw, every command, the clock, the player's input, and what changed in memory.
2. **Replay** that recording back into the original, and check the replay does the
   same thing in every tick. This proves the recording holds everything that
   decides the simulation. If the original cannot reproduce itself from a recording,
   a port cannot be checked against one.
3. Later, feed the same recording to the port and find the first tick where it
   differs.

Step 2 is where nearly all the work so far went. The reference session is
`~/ig2-recordings/2026-12-08-slot2/ig2rec-20261208-221457.bin`: 86 minutes of play
from save slot 2, 103,513 ticks, with its save file and checksums kept beside it.

## The pieces

| Piece | What it does |
|---|---|
| `recorder/` (`binkw32.dll`) | Takes the place of the game's Bink video DLL, forwards the real Bink calls, and hooks the game before its first instruction. It records, and it also contains the replayer. |
| `tools/ig2rec.py script` | Turns a recording into a replay script (`.rpl`): per tick, the commands, the values the tick ran with, and everything else a replay must reproduce. |
| replayer (`recorder/replay.c`) | Reads the script inside the running game and steers it tick by tick. |
| `tools/ig2rec.py diff --sim` | Compares the replay's own recording with the original, tick by tick, and names the first difference with its source line. |

A replay is recorded like any other run, so checking it is just a diff.

## Stage 1: a recorder that sees everything (format 1 to 3)

The game's simulation advances in 50 ms ticks; the screens run in 10 ms frames in
between. The recorder hooks:

- **every random draw**: `GetRandom`, `Random_Range`, and six places where the
  generator step is compiled inline into other functions (revolts, viruses, weighted
  picks). A stream check (`ig2rec.py check`) follows every random stream from draw to
  draw. The second recording had 0 unexplained stream changes in 800,207 draws, which
  showed no draw is missed.
- **every tick** (`Net_AdvanceStep`): the 21 random streams, the tick's values
  (pause, speed, view, colony planet, start-up and animation flags), and a hash of
  every 4 KB page of `.data`, the game's globals.
- **every command** (`Multiplayer_ProcessGameData`). Even in single player, each
  player action goes through the network command queue.
- **game starts and loads** (with the save file's size and hash), crashes, and the
  game's fatal-error messages.
- **format 3** added what screens write into `.data` between ticks, the player's
  window messages, where each command was queued from, and the clock each tick saw.

## Stage 2: a replay that follows the simulation

The first replayer fed the recorded commands back and forced each tick's recorded
values. It crashed at tick 3,573 on a missing colony scene: the simulation updates the
colony screen's 3D scene directly (about 130 places check the current view). So the
replay has to open **the same screens** the recording had open, through the game's own
screen switch, one tick before the recording shows them.

From there, each run of the replay found the next place where the original's
**screens** change the simulation without going through a command. The table in the
README lists every first difference and its fix. In groups:

- **Random draws made by screens.** Picking a spy mission makes 4,000 draws on
  stream 0. The script carries each stream's state at every tick start (script v3).
- **Memory written by screens.** The diplomacy screen clears an AI message flag; the
  options screen switches auto-battles off; the colony camera decides which map cell a
  click hits. The script carries the recorded writes to a list of simulation ranges,
  each with its reason (`SCREEN_SIM_RANGES`, script v4). That list is also the
  contract for what a port's screens may write into the simulation.
- **The C library's `rand()`.** Screen effects use it constantly, and the
  simulation uses it too: a landing ground unit's height is `rand() % 500 - 1650`. Its
  state is in the ranges.
- **Keys that change pause or speed** take effect in the frame the recording read them
  (`ui_frame`, script v5).
- **Clicks that act without a command.** Invading troops wait in orbit until the
  player right-clicks the colony map, and land on the clicked cell; the space battle's
  set-up panel changes the battle directly; a story message's answer on the messages
  screen goes straight to the story scripts (slot 12 play: without it the replay
  missed two accepted missions and drew differently at tick 18,784). On those screens the replay hands the game
  the recorded mouse messages at the frame they were read (`RplInput`, script v6 and v7;
  `INJECT_MOUSE_VIEWS`). The 3D pick under the same mouse position can land on a
  neighbouring cell, so the recording's cell goes with each message and landings use it
  (script v8).
- **Frame and pass timing.** Screen code runs in frames, so each tick gets the number
  of frames it had in the recording. A screen sees a message only after the pass's
  frames, and the original read the clock once per pass of about 16.7 ms. So the pass
  after a handed-over message runs the frames the original did (`pass_frames`), and a
  message the original read just before a tick is handled after that tick. Messages the
  original read in one pass are handed over in one pass (`same_pass`, script v9).
- **The colony selection preview.** Opening a colony screen a tick early can build
  its scene while the planet's ground groups still carry the selection flag, with
  model pointers into meshes not loaded yet; `Colony_UpdatePreviewObject` then passes
  `FindResource`'s 0 on and crashes (slot 12 play, tick 35,226). During a replay
  the recorder skips the preview in such frames (`replay_update_preview`); it is
  drawn only.
- **Screen switches.** No tick runs while a screen switch is being set up (its handlers
  run ticks, sometimes against a half-built colony scene), except ticks the recording
  ran during a screen animation (entering a colony for a ground battle waits for
  them). Frames keep running during a switch, as screen transitions need them.

## Stage 3: a replay fast enough to use

Replaying 86 minutes in real time would make every check take 86 minutes. The replay
runs the game's clock 32 times faster, and now takes about 10 minutes:

- The recorder gives the game its own clock (`GetTickCount`). Wine's froze for tens
  of seconds under load, and sometimes went backwards.
- The DirectDraw page flip, which took 60% of the time under Wine, is let through only
  every 50 ms of real time.
- The replayer sets the main loop's two timers itself, so each pass runs the recorded
  frames and then exactly one tick, whatever real time says.

## Stage 4: the same result in every run

Runs of the same script diverged at different ticks (67,036 in one, 93,977 in
another). After the focus fix below, a replay matched the original in all 103,513
ticks on 2026-12-10, but the next run diverged at 93,987, and later ones at 93,974.
**A replay that matches only sometimes proves nothing**, so the work turned to making
runs repeatable. Everything found so far was a way real time reached the game:

| Found | How real time got in | Fix |
|---|---|---|
| window focus | The game handles screen input and drawing only while its window is active. A replay that lost the focus ran its screens differently from then on. | The recorder holds the window-active flag at 1 and hides `WM_ACTIVATE` from the game. |
| colony button timing | The colony screen takes a press released within 301 ms as a click, measured on the clock. | The replay's clock runs from frames (10 ms each), not from real time. |
| the recorder itself | Logging a message read the game's clock, and during a replay each read moved it. Wine makes up mouse moves at screen switches at real-time moments. | The recorder reads the clock without moving it. |
| `PeekMessage` throttle | To save time the recorder let message checks through only every few ms. Screen switches run on the game's own messages, so a switch took a different number of passes each run. | No throttle during switches. |
| switch standoff | The replayer held frames until the game took a due message, while the game skipped its message pump until its switch was done. Whatever came along first ended the wait. | Frames keep running during a switch. |
| clock reads between frames | The space battle times its camera glide and exit from clock differences; any stray read that moved the clock moved the battle's exit by up to two ticks. | Reads between frames move the clock only 1 ms per 1,000 (to end busy waits). |
| `rand()` between ticks | When the recording's screens had not touched `rand()` before a tick, the tick started from whatever the replay's own drawing left. | The replayer carries the state from the end of one tick to the start of the next. |
| `rand()` in drawing | The game draws once a pass and drawing calls `rand()`; a different number of passes per run left frame code (landing troops) with different numbers. | Drawing leaves the `rand()` state as it found it. |
| drawing in empty passes | Passes that only wait for a message still drew, moving the colony camera's per-draw glides. | Being tested: no drawing in passes that run neither a frame nor a tick. |

With the last four rows, two runs have identical clocks,
screen switches and simulation draws up to the planet 87 ground battle at tick 93,973,
but the `rand()` state still parts at tick 45,260 on the colony screen, and about every
other run still diverges at 93,974.

**How runs are compared now.** A run matching the original is not enough: two runs
of the same script are compared with each other, frames, clock steps and `rand()`
state at every tick (`compare_runs.py` in the session scratchpad; it should move into
`tools/`). The replay only counts as repeatable when those are identical.

## Tooling and safety that came out of it

- **Memory.** Loading two hour-long recordings in Python ran the 28 GB machine out
  of memory twice and the OOM killer took the desktop session with it. The diff now
  streams tick by tick (`iter_ticks`, tens of MB), ad-hoc scripts pass `keep=`, and the
  reader caps records per tick. **Never load a whole recording.**
- **Disk.** A diverged replay once looped in `ApplyDamageToUnit` inside one tick and
  wrote 60 GB. The recorder stops at `IG2REC_MAX_MB` and ends a replay that reaches it.
- **Stalls.** A replay whose ticks stop notes the screen state after 20,000 passes and
  ends the game after 200,000.
- **The end.** The slot 2 session ends with the player quitting, so no tick ever
  follows the last one. The replayer now ends the game two passes after the script's
  last tick, after writing everything to disk, before the menu's intro video starts.
- **Loads.** The draws made while loading a save carried the phase of whatever ran
  last, so one diff missed them; the recorder now marks them, and the diff counts all
  of a load's draws.
- **The game install** on the Windows partition is never written; everything runs
  from the copy in `run/game`.

## Stage 5: a second session (slot 1, 2026-12-11)

A 3-hour session from save slot 1 (216,506 ticks, kept in
`~/ig2-recordings/2026-12-11-slot1-play/`) used screens slot 2 hardly touched: the spy
screen, many space battle set-ups, and ground battles on enemy planets. The script
builder had to stop holding every tick's draws in memory first (`load_for_script`:
per tick it keeps only what the script needs). Then four replays each found one thing:

- **The spy screen.** Its agent carousel turns while the mouse is near the screen's
  edges, and a click picks the spy in front. Handing the replay the clicks picked
  other spies; without them it drifted and crashed. The spy screen's own state is
  now in the ranges like the colony camera's.
- **Menu options set before the load.** The player had switched auto ground battles
  off in the menus. No tick runs there, so nothing was recorded, and the save does
  not hold it: the replay auto-resolved a ground battle the original left to the
  player. The script now sets those switches before its first tick, from the
  recording's first snapshot.
- **State the original never wrote.** A click that entered a colony arrived while
  the original's screen switch was still going on, so its colony screen never saw
  it; the replay's switch was done, and the click opened a full-screen info panel
  that then swallowed the right-click that lands troops. A recorded write cannot
  undo that, as there is none. The script now holds such state at its recorded value
  every tick on its screen (`HELD_SCREEN_STATE`).
- **One message loop, two time stamps.** A click and a mouse move read 1 ms apart came
  out of one message loop; the replay took them in two passes, and the space battle's
  set-up acted on the click a tick early. Messages up to 2 ms apart with no frame
  between them now count as one pass.

Crashes and hangs no longer wait for someone: a replay ends on an access violation
(exit code 5) after the crash note, and a watchdog ends it when nothing moved for
three minutes (exit code 6).

**Format 4** (2026-12-11) records the `rand()` state at every screen frame start and
tick start, and in the landing notes, so the next recording can show where runs of
the same script part in it.

## Stage 6: a format 5 session (slot 1, 2026-12-11)

A 2.3-hour session from slot 1 (168,844 ticks, kept in
`~/ig2-recordings/2026-12-11-slot1-f5/` with copies of its 96 saves) is the first in
format 5, which adds heap object hashes and copies of every save the game writes.
Its replays found:

- **The spy report queue.** The spy screen pops reports off a queue the simulation
  fills; without its writes in `SCREEN_SIM_RANGES` the replay drew a report that
  was not there and crashed in `DrawText` (tick 78,977).
- **Troops landing in the right place.** A landing right-click is now pressed in a
  pass of its own, and the script carries the `rand()` state and the scene point the
  original's landing used, both from the recorder's landing note (version 10).
  A press that went with an earlier record is carried to the release's record.
- **Streams screens drew from, for 50 ticks.** An arrival on the colony screen took
  one frame more in the replay, and a stream state the screen set a tick late
  shifted every later draw. The script now carries a stream's state for 50 ticks
  after a screen last drew from it.
- **`rand()` at every frame.** The original's drawing calls `rand()` between frames;
  a replay's leaves the state as it found it. Ground battle code that runs in frames
  draws from it, so each frame now starts from the recorded state (version 10).
  That moved the divergence on 17 January 2367 (planet 92's ground battle) from
  tick 125,086 to 125,106.
- **Two replays of one script do not agree there.** Two runs of the same script
  part at tick 125,082 in the same ground battle: a unit picks a target in one and
  fires in the other. Their objects match at the 120,000 snapshot; the objects
  of the units that landed at 124,902 hold fields the game never sets, so what is
  left in the memory they were allocated from decides. Being found with
  `IG2REC_COPY_FROM`/`_TO` (object copies every tick in a range) and
  `IG2REC_STACK_TICK`/`_CALLER` (the call stack of a draw).

**Format 6** (2026-12-11) records every planet ground object (unit, turret, mine,
or one read from a save) the moment `operator_new` returns it, before its
constructor runs (`REC_NEW_OBJECT`, 0x290 bytes). Replay scripts (version 11) end
with these, and the replayer writes each into the game's own new object at the same
point, so fields the constructors leave unset hold what the original's held.
Pointers among those bytes still point into the original's memory; a field read
through one cannot be reproduced.

Checked by replaying from the slot 6 save (a menu save, written between ticks, so a
replay can start there): that replay matched the original up to the same battle, and
two replays of its own recording, with the objects copied in, then agreed with each
other for about 180 ticks longer than before. Each new object also records the
`rand()` state, since its constructor draws its drop height and a load is not a tick.
What still parts two replays: some defenders' guard posts hold values like 0x01010101,
which the game uses as an index into the planet's object list, reading heap memory far
past its end; what lies there depends on where each run's allocations went. Zeroing
the unused stack at every tick and frame (`IG2REC_STACK_FILL`) did not help.

**Format 7** (2026-12-12) holds ground state. Every tick, at `Net_AdvanceStep`, the
recorder writes each planet ground object, member hit-point array and path whose
contents changed since it last wrote them (`REC_HELD`; heap and stack addresses in
objects are left out of the comparison). Outside ground battles almost nothing
changes, so it costs little; in a battle it is about 50 KB a tick. Replay scripts
(version 12) carry it with every stream's state, and the replayer puts it back at the
same step, so each tick starts from the original's state. A replay's own records are
what its ticks computed: `ig2rec.py held REC REPLAY` compares them tick by tick and
lists the ticks that left different state or made different draws.

First check (a reference recorded from slot 6, then two replays of it): both replays
ran all 9,012 ticks of the script and agreed with each other exactly; against the
reference, draws and streams matched to tick 8,830 (stream 6 then differs; not yet
looked at). Of 9,012 ticks, 546 left different ground state: 543 by float rounding
only (rotation matrices off in the last bit, likely the FPU precision the drawing
code leaves set) and 3 for real (the landing units' drop heights, which advance per
screen frame, and one field twice). Building tables are not held yet: the size taken
from `g_Planet_BuildingSlotsAlloc` ran past them.

Tooling from it: `diff --start-b` and `--from-tick-a` align runs that start apart;
saves are compared by their own bytes only (the game writes them over the old file
without truncating it); crash notes walk the whole stack and list each return
address once; `script --from-save TICK --slot N` starts a script at an autosave
(abandoned for now: autosaves are written in the middle of a tick).

## Stage 7: game bugs that make runs differ (formats 7 and 8, 2026-12-12)

A replay of a ground battle could not match its recording, nor a second replay of
it, because the game reads memory it never set. ig2source's `docs/bugs.md` (Ground
battles, Space battles, Code-level bugs) describes each bug; the recorder handles
them like this, in recordings and replays alike:

- **Held ground state (format 7):** every tick the recorder writes the ground units,
  their member and path arrays, building tables and the battle part of each planet's
  ground record that changed; a replay puts them back after each step.
- **Reads past the end of a list (format 8, `REC_STRAY_READ`):** the target pick
  (`GrWar_FindEnemyInRange`) reads an enemy's member hit points with the attacker's
  count, and an unset guard post (`GrWarAI_ReturnGroupToPost`) is used as a unit
  index. The recorder writes what each such read gave; a replay hands the game the
  recorded value.
- **The game's state at a snapshot (format 9, `IG2REC_STATE`):** before each
  snapshot the recorder runs the game's save writer, `ProcessSaveData(2)`, into a
  64 MB buffer of its own (the `g_Save_*` globals set for a compressed save and put
  back after) and writes the blocks (`REC_STATE`), with copies of what a save leaves
  out: each planet's battle loss list and the colony proximity grids. A checker
  builds the game from blocks, `.data` and heap copies and goes on from there. The
  writer's side effects (fleet tables re-sized to count + 100, wormhole effects made
  again, log lines) happen in the recorded game too; they draw nothing.
- **Leftover memory:** every block that `malloc` and `operator new` hand out is
  zeroed first (the CRT's block allocator, 0x661873, returns through a stub). Two
  saves of identical play then differ only in stored heap pointers; before, unset
  particle fields and spare building entries differed too. Not covered: `calloc`,
  the grown tail of `realloc`, direct `HeapAlloc` and the stack (zeroing the stack
  at every tick made things worse).
- **A move order for a cleared space battle:** `SpaceBattle_OrderMove` crashes on a
  battle whose object list is null. The recorder drops such an order and notes
  `space battle: dropped N move order(s)`. A recorded click can reach a cleared
  battle when the replay has split from its recording; that is how it was found.

With all four, two replays of a slot 6 reference agree with each other in every
tick, and with the reference in every random draw (7,284 ticks). Each still differs
from the reference in a few units' floats from tick 2,718 (the last bits of their
orientation), which the x87 control word does not explain; all three runs end in the
same crash at the last tick (0x463259, reading +0x188 of a null pointer), which is
not traced yet. Before the zeroing, the last-tick crash came at 0x463482 and read a
different leftover address in each run.

## Where things stand

- A 32x replay of the 86-minute slot 2 session can match the original in all
  103,513 ticks: commands, every simulation draw, tick values and random streams.
- It does not yet do so in every run. The remaining variation is in the C library's
  `rand()` state during screen frames.
- A 32x replay of the 3-hour slot 1 session matched the original in all 216,506
  ticks in two runs in a row (2026-12-11). With the same changes, the next slot 2 run
  diverged again at the planet 87 ground battle (tick 93,974), as about every other
  run has.
- Not covered yet: heap objects (only `.data` is hashed), mouse input on screens
  other than the colony and space-battle set-up, network games, and new games
  (replays start from a save).
- A wrong name found on the way: `0x9961f4`, `g_Network_IsEnabled` in ig2source,
  is the window-active flag; it is now `g_Window_IsActive`. (A heap pointer that
  differed between runs at `0x7891f0` looked like retreat bytes, but it is
  `g_ColonyLight_WorldAmbient`, correctly named; the retreat names above it label
  planet-indexed arrays whose first slot is unused.)

### Unit matrices: compared with a tolerance

After all of the above, a reference and its replays still differed in about 560 of
7,284 ticks of the slot 6 run, almost all in the last bits of ground units'
orientation matrices (+0x1c..+0x87). Traced with debug hooks (`IG2REC_TRACE_FROM`/`TO`):
the terrain fit `TransformCoordinate_ViewToGrid` (0x408e20) gets the same arguments
and height grid and gives bit-identical results in both runs. The difference comes
from `FUN_00419ee0`, which smooths +0x1c towards +0x40 and then rebuilds +0x40 from it
(the multiply at 0x41a258). Drawing calls it once per screen frame
(`GrWar_UpdateSelectionVisuals`, 0x41a4b0), and a replay draws a different number of
frames per tick than the original run did, so the matrix is rebuilt a different
number of times. It is drawing data that depends on the frame rate, and a 64-bit port
using SSE floats will not reproduce the x87's last bits anyway. So `ig2rec.py held`
now lets those floats differ by `--ulps` (default 4) units in the last place of 1.0 and
compares everything else exactly. With it, 8 of the 7,284 ticks still differ
(docs/changes/to-trace.md, entry 1).

### Recorded passes (script version 14)

The fields still differing after the tolerance (unit flags 0x40/0x200/0x20/0x8, +0x150,
landing drop offsets, +0x284) are all written by screen code: drawing, the colony
scene update, the start of a main-loop pass, input handling. The replay ran the same
frames per tick as the reference but grouped them into other passes (the game's
`MainGameLoop_Update` reads the clock, runs frames, then ticks), so that code ran on
the other side of a step. Scripts now carry each tick's recorded passes and the
replayer runs them one per pass; and the script knows which recorded pass took each
message (`RecPass.inputs`), so a press and its release taken in two passes are handed
over in two (the landing right-click at tick 2,718).

Slot 6, 7,284-tick reference: passes match in 7,272 ticks; 4 ticks of ground state
differ from the reference (566 before, 8 after the matrix tolerance), and two replays
are identical. On a reference that went another way after tick 2,902 (4,797 ticks)
the old replayer left 91 differing ticks and 817 matrix-only ones, the new one 25;
both make the same other draw at tick 4,265, and with both the two replays differ at
tick 4,757 (a drag selection on planet 91: to-trace.md).

### The replay clock follows the recording (script version 15)

Slot 2's replays split at a ground battle in about every other run. The first
difference between two runs was 5,000 ticks earlier: a space battle's exit at tick
88,975 came two ticks apart. Leaving a battle glides the camera out for 4,000 ms of
game clock, and the game stores the clock in a float; at the replay's clock values
(~570 million ms, from real time) a float holds 64 ms steps, so where the steps fell
differed with each run's start time. Scripts now carry the recording's clock at
each tick start and at each recorded pass, and the replay's clock takes those
values. Two replays are now identical (slot 2: 96,242 ticks; slot 6: 4,797), and on
slot 6 no draw differs from the reference (the other draw at tick 4,265 is gone).

Slot 2's recording has no pass clocks. The original drew about three times a tick,
between ticks, and a glide takes its start from one of those draws; the replay
draws once a tick, at the tick's clock, and ends the planet 62 glide two ticks late
(tick 87,744), which leads to the split at 93,974 in every run.

## Next

1. Make two runs of the slot 2 script identical at every tick, then commit the open
   changes and correct the README's "same result every run" section.
2. Record more sessions that use other screens (research, design, trade, more ground
   battles) and replay each until it matches in every run.
3. Decide the port's language, then port the simulation and check it against the
   recordings; screens come after.

## How to run a check

```bash
cd ~/repositories/ig2port
make && make test
tools/ig2rec.py script ~/ig2-recordings/2026-12-08-slot2/ig2rec-20261208-221457.bin -o SLOT2.rpl
IG2_DESKTOP=off IG2_REPLAY=SLOT2.rpl IG2REC_OUT='recordings\slot2-check.bin' IG2REC_MAX_MB=2048 \
    tools/run.sh game load2
tools/ig2rec.py diff --sim ~/ig2-recordings/2026-12-08-slot2/ig2rec-20261208-221457.bin \
    run/game/recordings/slot2-check.bin --names ../ig2source/names/names.csv --exe run/game/ig2nt.exe
```

The game ends by itself after the script. Leave its window alone while it runs.
Replay recordings are 0.6 to 2 GB each; delete old ones.
