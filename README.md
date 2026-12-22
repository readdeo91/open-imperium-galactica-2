# ig2port

Tools for a native 64-bit (Linux and Windows) port of Imperium Galactica 2 that behaves
exactly like the original, built on the decompilation and names in
[ig2source](../ig2source). Private: the work is derived from a copyrighted executable,
and the game's data files are not part of it.

[docs/porting-guide.md](docs/porting-guide.md) is the working method: how the original
is recorded, how the port is checked against it and how a difference is traced, with
every tool. [docs/records-and-replays.md](docs/records-and-replays.md) tells how the recorder and
replayer got where they are, and what is open.
[docs/to-reproduce.md](docs/to-reproduce.md) is the checklist of what still has to be played and recorded.
[docs/changes/](docs/changes/README.md) lists everything they change: in the running
game, in saves and files, and the formats, tools and tests, with where replays stand.

The first piece is the **recorder**: it records what the original `ig2nt.exe` does,
tick by tick, so a port (or any rewrite) can be checked against it and the first
difference found automatically. The **replayer**, in the same DLL, plays a recording
back into the original, so two runs of the original can be compared too.

## Layout

| Path | What |
|---|---|
| `recorder/` | the recorder and replayer, a stand-in `binkw32.dll` (32-bit Windows, no C runtime) |
| `tools/ig2rec.py` | reads recordings: `summary`, `check`, `dump`, `diff`, `script`, the vectors for the port's checker, `shots`, `sounds` |
| `tools/ig2dis.py` | the original's machine code and constants, with ig2source's names |
| `tools/make_gamedir.sh` | makes a working copy of the installed game with the recorder in it |
| `tools/run.sh` | runs the game or its setup under Wine from that copy |
| `tests/` | native tests of the hook code, the file format and the replayer |
| `port/` | the port: C++20 and SDL3 ([port/README.md](port/README.md)) |
| `run/` | (not committed) working game folder and Wine prefix |

## Build and test

Needs Clang, LLD and the LLVM tools (`llvm-dlltool`), and 32-bit Linux support for
the hook test (`clang -m32`). No MinGW or Windows SDK.

```bash
make          # build/binkw32.dll
make test     # hook test (32-bit), C writer + Python reader tests
IG2_EXE=run/game/ig2nt.exe python3 -m unittest tests.test_hook_bytes -v   # hooks vs the real exe
make port-test   # the port (CMake, Ninja, a C++20 compiler; SDL3 for the game program)
```

## Recording a game

Running the original needs Wine (on Arch: `[multilib]` enabled, then `pacman -S wine`).
Players of the finished port will not need it.

```bash
make
tools/make_gamedir.sh "/path/to/Imperium Galactica 2"   # once; again after make
tools/run.sh setup    # once: setup.exe writes ig2.ini
tools/run.sh          # play; the recording goes to run/game/recordings/
tools/ig2rec.py summary run/game/recordings/ig2rec-*.bin
```

The original install is never written to: the working copy in `run/game` has its own
`Saves/`, `ig2.ini` and logs; only `Anim/` (videos) is a symlink.

Recorder settings (environment variables, passed through Wine):

| Variable | Default | Meaning |
|---|---|---|
| `IG2REC_OUT` | `recordings\ig2rec-<date>-<time>.bin` | output file |
| `IG2REC_SNAPSHOT_EVERY` | 6000 | ticks between raw copies of `.data` (6000 ticks = 5 minutes; about 5.8 MB each); always one at a game start; 0 = only at game starts |
| `IG2REC_RNG` | 1 | 0 = do not log random draws |
| `IG2REC_SCREEN` | 1 | 0 = do not record what screens write between ticks |
| `IG2REC_INPUT` | 1 | 0 = do not record the player's input messages |
| `IG2REC_DISABLE` | 0 | 1 = only forward Bink calls |
| `IG2REC_HEAP_EVERY` | 10 | ticks between heap object hashes (fleets, every planet's ground objects); 0 = off |
| `IG2REC_STATE` | 0 (1 from `tools/run.sh` for a game someone plays) | 1 = with each snapshot also the game's save blocks (`ProcessSaveData(2)`, about 0.7 MB) and the battle loss lists and proximity grids, so the port's checker can start from that snapshot (`tools/ig2rec.py start-state`); writing them re-sizes the fleet tables as a save does |
| `IG2REC_COPY_FROM`, `IG2REC_COPY_TO` | off | raw heap object copies at every tick in this range (debugging) |
| `IG2REC_BATTLE` | 1 | 0 = do not copy space battles (their ships, fighter wings and shots at each battle step, for `tools/battle_diff.py`); `IG2REC_BATTLE_MB` (2048) caps what they take |
| `IG2REC_SHOTS` | 1 | 0 = no pictures of the screen (one when a screen has settled, one after each click or key at most once a second; `tools/ig2rec.py shots`); `IG2REC_SHOT_DELAY` (10 flips), `IG2REC_SHOT_INPUT` (1), `IG2REC_SHOT_EVERY_MS` (0 = off), `IG2REC_SHOT_MB` (2048). About 1 MB a picture at 1024x768x32 |
| `IG2REC_SOUND` | 1 | 0 = do not record the calls of the sound functions (`tools/ig2rec.py sounds`) |
| `IG2REC_TRACE_FROM`, `IG2REC_TRACE_TO` | off | notes on unit matrix writes in this tick range: terrain fit calls (`fit:`), where planet 92's unit matrices changed (`mats:`), normalize and multiply calls into them (`matw:`) and each frame of a space battle's leaving glide (`glide:`) (debugging) |
| `IG2REC_TRACE_TICKS` | off | up to 16 ticks, comma separated: `field:` notes on every change to ground objects' +0x150, +0x188, +0x264..+0x26c, +0x284 and ground records' +0x8d4 (planets 80–95) in each tick and the one before, naming where it happened (debugging) |
| `IG2REC_STACK_TICK`, `IG2REC_STACK_CALLER` | off | a note with the call stack of every `GetRandom` from that caller (decimal address) in that tick |
| `IG2REC_STACK_FILL` | 0 | bytes of unused stack zeroed at each tick and frame start (debugging) |
| `IG2REC_AUTOPLAY` | 0 | 1 with `ig2nt.exe demomode`: the computer plays all 8 empires of the quick start (mode 3, 80 planets) as an ordinary game, a recording of the simulation alone; window held active and input dropped |
| `IG2REC_AUTOPLAY_INPUT` | 0 | 1 = keep input and normal focus in an autoplay game (to watch it) |
| `IG2REC_WAR` | 0 | autoplay only: 1 = every pair of major empires starts at war; 2 = also met and every planet known (the computer barely explores in an autoplay game, so without 2 they seldom meet). Changes the game: for recordings with battles; check them with `IG2_AUTOPLAY_WAR` set the same |
| `IG2REC_SPEED` | 1 | game clock this many times faster (at most 64), for recordings nobody plays; not in replays, which set their own |
| `IG2REC_FLIP_MS` | 50 | with `IG2REC_SPEED`: let the page flip through only every this many ms of real time (1000 for unattended runs) |

`tools/make_gamedir.sh ... --logs` also turns on the game's own log files
(`init/config`: `nolog=0`, `singlelog=1`).

## How the recorder works

The game imports `binkw32.dll` from its own folder. The recorder takes that name,
forwards all 68 Bink exports to the real DLL (renamed `binkw32_real.dll`), and in
`DllMain`, before the game's first instruction, puts hooks on nine functions, on the
six places where the generator step is compiled inline into other functions, at
the top of the main loop's screen-frame and simulation-tick passes, right after
the tick pass's `Net_AdvanceStep` returns, on the fatal-error message and on
`SyncMultiplayerState` (20 in all). It also replaces the game's `GetMessageA` and
`PeekMessageA` imports, to see the player's input.
It first checks the exe's PE timestamp (0x3F563B54) and the exact bytes at every hook;
if anything differs it installs no hooks and writes a note into the recording. The
hooks only read; each saves and restores all registers and flags.

| Hook | Address | Records |
|---|---|---|
| `Net_AdvanceStep` | 0x4e7f40 | a **tick**: the end of every 50 ms simulation tick (single player: every tick, also while paused; network: every step and every wait). Step, clock, day, simulated-tick count, view mode, speed, pause and battle flags, the 21 random streams, and a hash of every 4 KB page of `.data` (only changed pages are written) |
| `GetRandom` | 0x525170 | every draw: stream, range, state before, caller, `__FILE__`/`__LINE__` |
| `Random_Range` | 0x525110 | every draw: stream, range, state before, caller |
| inline steps (`mov eax, 0x343fd`) | 0x521988, 0x521a9d, 0x521bd3 (`Planet_ResolveRevolt`), 0x52477d, 0x524889 (`Planet_TryInfectWithVirus`), 0x5253aa (`Random_WeightedPick`) | every draw made outside `GetRandom`/`Random_Range`: stream, state before, the containing function's caller; for `Random_WeightedPick` also the weight and running total |
| `InitRandomTable` | 0x5250d0 | the seed |
| `Multiplayer_ProcessGameData` | 0x4e6c30 | every machine's commands for a step (single player too: every action is a command) |
| `SingleStartGame`, `MultiStartGame` | 0x4e8d30, 0x4e8af0 | game starts (and a `.data` snapshot after the next tick) |
| `ProcessGameSaveLoad` | 0x529e3c | loading a save: the slot, and the save file's size and hash |
| `Multiplayer_SendData` | 0x4e60a0 | nothing; the replayer swaps in the recorded commands here |
| main loop, tick pass | 0x4c1441 | the values that decide what a tick simulates: pause, speed, view mode, colony planet, start-up and animation flags |
| main loop, frame pass | 0x4c1281 | counts screen frames |
| after `Net_AdvanceStep` | 0x4c16c0 | marks the end of the step for the draw phases, and takes a copy of `.data` |
| fatal message (`Log_Write`) | 0x523096 | the text of the game's "Generate exception?" box |
| `SyncMultiplayerState` | 0x4e5fd0 | every command as it is queued: type, empire, size, and the return addresses on the stack, so the function that made it can be named |
| `GetMessageA`, `PeekMessageA` imports | 0x67e1f8, 0x67e1fc | every window message the game takes: mouse, keys, with the tick, frame and game clock |

At the start of each tick the recorder also compares `.data` with the copy taken
when the previous step ended and writes every word that changed: whatever screens,
input handling and drawing wrote between the ticks (format version 3). Together with
the clock the tick saw, the input and the command origins, one recording holds what a
replay needs to reproduce player actions that write memory directly instead of
going through commands. A vectored exception handler notes access violations and
breakpoints with the tick and a short stack.

Format version 4 also records the C library's `rand()` state (`g_CRT_holdrand`) at
the start of every screen frame and at each tick start (`REC_FRAME_RAND`, `frame_rand`
in `ig2rec.py`), and the troop-landing notes give it too. Screen effects and the
simulation share `rand()` (a landing ground unit's height is `rand() % 500 - 1650`),
and runs of the slot 2 replay part in it during screen frames; tick boundaries alone
do not show where. About 30 bytes per tick.

Format version 5 adds:

- **Saves.** Every save the game writes (the player's, and the autosave the
  simulation makes every half game year, about every 28 s at full speed) is copied to
  `recordings\NAME-saves\t<tick>-slot<slot>.sav` and its size and hash recorded
  (`REC_SAVE`). A replay writes its saves to slot + 100 (`save124.sav`), never over
  the player's, and `diff` compares their hashes with the original's: an autosave
  holds the whole game state, heap included. `tools/save_watch.sh` also copies every
  save version from outside the game (`~/ig2-recordings/saves/<date>/`).
- **Main-loop passes** (`REC_PASS`, hooked at 0x4c1147 in `MainGameLoop_Update`): each
  pass that ran a frame or a tick or followed input messages, with its clock, frames,
  ticks and the number of messages taken before it.
- **Screen state with each message** (`RecInput` grows): the screen, the UI element
  under the mouse, the requested screen, and whether a switch or a screen animation
  was running.
- **Screen switches** (`REC_SCREEN_STATE`): every change of the screen, the requested
  screen, the switch flag or the animation flag, with tick, frame and clock.
- **Heap objects** (`REC_HEAP`): every 10 ticks the 101 fleets (0x80 bytes) and every
  planet's ground objects (0x290 bytes) are hashed and the changed ones written, with
  a raw copy of all of them at each snapshot (`REC_HEAP_COPY`). They contain pointers
  and screen-side fields, so `diff` reports the first heap difference as a note, not
  as a failure, until the copies show which fields to leave out.

Every random draw also records which pass made it (screen frame, tick,
`Net_AdvanceStep`, or anything else, such as drawing the screen), so draws from
screen code show up as such.

`.data` (0x694000–0xC27380, 5.8 MB) holds the game's globals. The file format is in
`recorder/record.h`; `tools/ig2rec.py` reads it.

## Checking a recording

```bash
tools/ig2rec.py check REC --names ../ig2source/names/names.csv --exe run/game/ig2nt.exe
```

follows every random stream: each draw must start where the previous one left it,
and each tick's stored stream values where the last draw left them. A break is
counted as a *reset* (stream set to 0), a *restore* (back to an earlier state) or
*unexplained*. Resets and restores are normal: `UpdateColonyVisuals` saves stream 12,
zeroes it, draws for the lake animation and puts it back, and the diplomacy code
peeks at stream 9 the same way, so cosmetic draws never move the simulation.
Unexplained breaks mean a draw the recorder does not see. The game's whole generator
is `GetRandom`, `Random_Range` and the six inline copies hooked above (plus the C
runtime's `rand`, used only by `InitRandomTable`).

## Comparing recordings

```bash
tools/ig2rec.py diff A.bin B.bin --names ../ig2source/names/names.csv --exe run/game/ig2nt.exe
```

Ticks are lined up from the first game start (`--start K` for a later one). The report
names the first difference, in this order within a tick: the commands, a random draw
(with its call site and source line), the tick's values, the random streams, then the
`.data` pages, with the named globals in each. `--wait-snapshot` goes on to the next
pair of snapshots and lists the differing bytes by global name. The diff reads both
recordings tick by tick (`iter_ticks`) and takes a few tens of MB; `load()` keeps a
whole recording in memory, several GB for an hour of play, so scripts that look at a
stretch of ticks pass `keep=` to keep the details of those ticks only. The reader keeps
at most 200,000 records of a kind per tick.

## Replaying a recording

```bash
tools/ig2rec.py script REC -o run/replay.rpl     # --start K: from a later game start
IG2_REPLAY=run/replay.rpl tools/run.sh game load3  # the command `script` prints
tools/ig2rec.py diff --sim REC run/game/recordings/replay-*.bin --names ../ig2source/names/names.csv
tools/ig2rec.py held REC run/game/recordings/replay-*.bin   # format 7: ground state, tick by tick
```

A replay starts where the recording's game started:

- **a loaded save** (best): start the game with `load<N>` for the same slot. The save
  file must still be the one the recording loaded (same size and hash), otherwise the
  replay refuses and says so. Saves store the random streams, so nothing else is needed.
- **a new game**: every reseed before the first tick gets the recorded seed; start a
  game with the same settings by hand.

Then, for every simulation tick of the script, the DLL gives the tick the recorded
pause flag, speed (with the battle speed multiplier `SetGameSpeed` pairs with it),
view mode, colony planet and start-up/animation flags (these decide
which parts of the simulation run), and puts the screen's own values back when the
tick reaches `Net_AdvanceStep`, unless the tick changed them itself. The commands
then run with the screen's values: forcing the recorded view and colony planet into
them made the game fail an assertion within a minute, since the replay's screens are
not the ones the recording had open. The commands of every step are replaced by the
recorded ones through the game's own `Multiplayer_AddDataToBuffer`. The player's own
mouse and keyboard messages are turned into `WM_NULL` while the replay runs (the game
reads input only from window messages), so nothing done at the keyboard can change a
replay; it also runs without focus. Screen code sometimes draws from the
simulation's random streams: picking a spy mission runs `EstimateSpyEvadeChance`, 4,000
draws on stream 0. A replay does not repeat the player's clicks, so the script carries,
for every tick, the state of each stream that screen code drew from since the previous
tick (scenery stream 12 aside), and the tick starts from it (script version 3). Screen
code also writes simulation state directly: reading the AI's message on the diplomacy
screen clears the empire's `g_DiplomaticEventFlag_Array`, and `ProcessDiplomacyAI`
sends the player no new message while it is set. The script carries the recorded
screen writes that land in the ranges `SCREEN_SIM_RANGES` in `tools/ig2rec.py` lists
(each with its reason), and the replayer makes them before the tick they preceded
(version 4); that list is also what a port's screens may write into the simulation.
It includes the C library's `rand()` state: screen code calls `rand()` for visual
effects all the time, and the simulation calls it too (a new ground unit takes its
landing height from it), so every tick starts from the recorded state. So does the
colony camera (`g_ColonyCam_*`): a click's map cell comes from it, and its glides
advance once per drawn pass, of which the original drew many per frame and a replay
few. A pause or
speed change the player made with a key is made in the screen frame the recording
read the key (`ui_frame`, version 5): screen code reads them too. On screens where
clicks change the simulation without a command, the replay hands the game the
recorded mouse messages at the frame the recording read them (`RplInput`, version 6;
`INJECT_MOUSE_VIEWS` in `tools/ig2rec.py`). So far that is the colony screen: in
single player, invading troops wait in orbit until the player right-clicks the map,
and land at the clicked cell; the game works the cell out from the mouse and camera.
The replayer stops a pass's frames where a recorded message is due and runs nothing
until the message loop has taken it; the pass after that runs one frame at most, as
the game running in real time did (screens handle a click after the pass's frames). The recorder notes every landing ("colony
right-click lands troops: planet ... cell ... in tick ... after ... frames"), so
replays can be checked against it. The script gives the landing the `rand()` state and
scene point from that note (version 10): the heights of the landing units come from
`rand()`. The original's drawing also calls `rand()` between screen frames and a
replay's does not, so every frame starts from the `rand()` state the recording had
there (`n_frame_rands`, version 10). A stream state a screen set is carried for 50
ticks after it last drew from it (`STREAM_CARRY_TICKS`), so a screen that runs a
frame late still gets it.
When the script ends, the game goes on by itself. The replay is recorded like any run,
under the script's name. `diff --sim` compares it with the recording: commands, tick
values, stream states and the simulation's own draws (in ticks and steps, scenery
aside), but not draws made by screen code or the whole-memory hash, which include
screen state a replay does not repeat.

`IG2_REPLAY` makes `run.sh` copy the script into `run/game/recordings/` and set the
recorder's `IG2REPLAY` (a path relative to the game folder). Replays run as fast
as the game can draw, about 230 ticks a second (11 times real time; 9 minutes for
the 86-minute slot 2 recording), with the clock 32 times faster by default
(`IG2_REPLAY_SPEED=N`, 1 = real time). What that takes:

- **Clock:** the recorder points the game's `GetTickCount` import at a clock that
  runs N times faster, counted from `QueryPerformanceCounter` and never going back.
  Wine 11's own `GetTickCount` froze for 20-50 s at a time during fast replays, and
  old readings came back after newer ones, which left the game waiting.
- **Screen updates:** `Screen_Flip` (the DirectDraw page flip, 60% of a replay's
  time under Wine) is let through only every 50 ms of real time
  (`IG2REPLAY_FLIP_MS`); the game still draws every frame.
- **Screen frames and ticks:** the main loop (`MainGameLoop_Update`) runs a screen
  frame for every 10 ms the clock is past `g_UI_CurrentRenderTick`, then a tick for
  every 50 ms it is past `g_UI_LastRenderTick`. Right after the loop reads the
  clock, the replayer sets both timers so the pass runs the screen frames the
  recording ran before the next tick (`frames` in each tick start, carried in the
  script since version 2), at most 49 a pass, and then exactly one tick. Screen
  code runs in frames (`ColonyView_Tick` ticks colony effects there), so frame
  counts are part of what a replay repeats. Replaying at speed 1 still uses this
  clock.
- **Screen switches:** while a switch is requested or running, no tick runs (the
  switch's enter and leave handlers call `UpdateGameLogic`, which would otherwise
  run ticks with a colony screen that is not built yet; that crashed a 16x replay
  in `Building_FinishConstruction`). Frames still run, at least one a pass:
  screen transitions such as the trade screen's sliding panels advance only in
  frames, and a replay that ran none there hung. These frames count towards the
  next tick, so ticks right after a switch can have more frames than recorded
  (leaving a colony takes about 100 in a replay against 3-5 in the original).
  Colony screens are opened one tick ahead like the others (opening them up to
  60 ticks early left a scene the simulation did not keep up to date, and a 32x
  replay crashed drawing it at tick 21,028). A requested switch holds ticks only
  once it can start (no screen animation running), and a tick the recording ran
  during a screen animation runs during the replay's switch too: entering a colony
  for a ground battle on the player's own planet waits for ticks. A replay whose
  ticks stop for 20,000 passes notes the screen state, and after 200,000 it ends the
  game.
- **Focus:** a replay runs the same whatever window has the focus. The recorder keeps
  the game's window-active flag (`g_Window_IsActive`, 0x9961f4, formerly misnamed
  `g_Network_IsEnabled`) at 1 and turns `WM_ACTIVATE` into `WM_NULL` for the window
  procedure, which would also clear held mouse buttons and make the window topmost.
  Alt-tabbing away still loses the DirectDraw surface ("DirectDraw error!").
- **Same result every run (not yet):** a replay's game clock is 10 ms per screen
  frame run; the recorder's own reads and the main loop's read do not move it. Runs of
  the slot 2 script still differ in the C library's `rand()` state during screen
  frames, and about every other run diverges at tick 93,974. See
  [docs/records-and-replays.md](docs/records-and-replays.md).
- **End of the script:** two passes after the script's last tick the replayer writes
  everything out and ends the game (exit code 3), before the main menu's intro video
  starts (a recording that ends with the player quitting has no later tick to notice
  the end by).
- **Crashes and hangs end the game:** in a replay (and an unattended autoplay
  game) an access violation ends the game straight after the recorder's crash note
  (exit code 5) instead of leaving Wine's "unhandled exception" dialog waiting for a
  click, and a watchdog thread ends it when neither the tick nor the frame count has
  moved for 180 s (exit code 6): a diverged replay looped inside one tick in
  `SimulateGroundBattle`, where the pass-count stall check never runs.
- **Output size:** the recorder stops writing at `IG2REC_MAX_MB` (default 8192) and
  ends a replay that gets there. A replay that diverged hung in a ground battle
  (`ApplyDamageToUnit` drawing for ever inside one tick) and wrote 60 GB before this.
- `IG2REPLAY_PEEK_MS=N` lets `PeekMessageA` through only every N ms. Off by default:
  it made replays slower.

The full 32x replay of the slot 2 recording can match the original (`diff --sim`) in
all 103,513 ticks (86 minutes of play), but not yet in every run. Each fix on the way was a way the screens reach the
simulation:

| first difference at | cause | fix |
|---|---|---|
| 21,028 (crash) | colony screens opened up to 60 ticks early | open them one tick ahead |
| 46,246 | `g_BattleSpeedMultiplier` left at 1 while the speed was forced to 16 | force it with the speed |
| 58,025 | the spy screen's `EstimateSpyEvadeChance`: 4,000 draws on stream 0 | stream states (script v3) |
| 64,622 | the diplomacy screen clears `g_DiplomaticEventFlag_Array` | screen writes (script v4) |
| 66,338 | the options screen turned auto space battles off | `g_Debug_*` battle switches added to the ranges |
| 67,874 | the player's invading troops never landed (a right-click on the colony map lands them) | colony screen mouse handed to the game (script v6); `g_GameTime_Frames` added to the ranges |
| 67,874 | landing heights come from `rand()`, which the screens also use | `g_CRT_holdrand` added to the ranges |
| 68,338 | troops landed a tick late: the pass after the click ran all the frames before the tick | one frame in the pass after a handed-over message |
| 68,562 | troops landed on another cell: the camera was still gliding | colony camera added to the ranges |
| 70,627 | the space battle's set-up panel changes the battle without commands | its mouse handed over too, with the original's 2 frames a pass there (script v7) |
| 71,600 (hang) | a requested switch waited for a screen animation that needs ticks | hold ticks only once the switch can start |
| 71,621 (hang) | entering a colony for a ground battle on the player's planet waits for ticks | ticks the recording ran during a screen animation run during a switch |
| 93,974 (about every other run) | real time still reached the replay clock: the recorder's own message log read it (each read moves it 1 ms), the main loop's passes moved it, and during a screen switch the replayer held frames for a due message while the game skipped its message pump until the switch was done, so Wine's own messages decided when the wait ended | the recorder's reads and the main loop's read leave the clock alone, `PeekMessage` is not held back during switches, and frames keep running during a switch |
| 93,987 (second run after the focus fix) | the colony screen timed button presses with the real clock, and took a press with the mouse move read in the same pass at a different spot | replays run on a game clock of 10 ms per screen frame; script v9 marks messages the recording read in one pass (`same_pass`) and hands them over together |
| 67,036, 93,977 (varied by run) | the replay's window lost the focus: the game ran its screens' input and drawing (`Game_DrawFrame`) only while `0x9961f4` (window active) was 1 | the recorder holds it at 1 and hides `WM_ACTIVATE` from the window procedure |
| 87,129 | troops landed one row off: the 3D pick under the same mouse position came out 3 units different, on a cell edge | the recording's mouse cell goes with each colony message, and landings use it (script v8) |

The second session, from slot 1 (2026-12-11, 3 hours, 216,506 ticks), found these, and
a 32x replay then matched it in all 216,506 ticks, in two runs in a row:

| first difference at | cause | fix |
|---|---|---|
| 101,419 (crash in `DrawText`) | the spy screen drifted without its clicks; handing it the clicks picked other spies, as its agent carousel turns while the mouse is near its edges | the spy screen's own state (selected spy, carousel angle and speed, open lists) added to the ranges |
| 122,132 | a ground battle auto-resolved that the original left to the player: auto ground battles off and no ground overrun had been set in the menus before the load, where no tick runs and nothing is recorded, and the save does not hold them | the script sets the battle options and console switches before its first tick, from the recording's first snapshot (`START_OPTION_RANGES`) |
| 125,119 | troops waiting over planet 29 never landed: the click that entered the colony came while the original's screen switch was still going on, so its colony screen never saw the release; the replay's switch was done, and the release opened the full-screen info panel, which took the landing right-click | the script holds the colony's info panel flag at its recorded value every colony tick (`HELD_SCREEN_STATE`): the original never wrote it, so there was no write to carry |
| 152,330 | a set-up click 1 ms before a tick acted before it: a mouse move 1 ms later came out of the same message loop, and the replay, which counted only messages with equal times as one pass, waited a pass for it | messages at most 2 ms apart with no frame between them count as one pass (`SAME_LOOP_MS`) |

The original read the clock once a pass, and its passes came about every 16.7 ms: a
message read at most 8 ms before the next tick's clock read was taken in the pass that
ran that tick, so its screen saw it after the tick (`pass_frames` 255). That puts a
move order from slot 2's tick 87,020 after the tick, as recorded.

Replays before the 66,338 fix crashed at tick 66,537 in `SpaceBattle_OrderMove`,
applying a recorded order to a ship of a battle that had been auto-resolved.

`IG2REC_PROFILE=FILE` samples the game's main thread about once a millisecond
(`recorder/profile.c`); `tools/profile.py FILE --names ...` names the hot spots.

Leave the game
window alone during a replay: clicks are dropped, and screens are switched by the
replayer. Notes from the replayer
(`replay: ...`) are in the recording; `ig2rec.py summary` shows them.

## Limits of this first version

- Only `.data` is hashed. Game objects on the heap are not covered yet; the random
  streams and commands still catch most divergences early.
- `.data` also holds UI and timing values that change with real time, so two runs of
  the original differ there even when the simulation matches. Masking them is next.
- The replayer handles single-player games only, and runs in real time.
- **Screens:** the game updates the colony screen's 3D scene from simulation code
  (`Building_FinishConstruction` and ~130 other colony-view checks), so the replayer
  opens the screens the recording had open (see above). Without that, the first
  replay crashed at tick 3,573 on a null colony scene.
- **Player actions with local side effects:** in single player some actions are only
  half a command. Sending a diplomatic message (`Diplomacy_SendOfferCommand`) queues
  command 0x3e, which the replay feeds, but also writes the message's details
  straight into memory on the sender's side, which nothing replays. With the screens
  followed, the 19.5-minute recording replays to the end without a crash and matches
  the original exactly (commands, every simulation draw, tick values, streams) for
  8,438 ticks; at tick 8,439 `ProcessDiplomacyAI` branches differently because of the
  two messages sent at ticks 4,593 and 4,698. Next: record the calls to such send
  functions and replay the calls instead of their raw commands.
- The game ends a replay of a recording that ended with quitting the same way; at
  that point it reported "DirectDraw error !" once (screen teardown).
- Screen-frame draws in that recording were all on stream 12 (colony animation,
  saved and restored) and 4 diplomacy peeks at stream 9 (restored): screen code did
  not move the simulation's random streams.
- The first real recording (16 minutes, 18,975 ticks, 54 MB) was made before the
  inline-step hooks existed: 110 of its 825,000 stream changes are unexplained, all on
  streams those hooks cover.
- The second (1 h 44 min of play, 124,801 ticks, 263 MB) has **0 unexplained** stream
  changes in 800,207 draws and 2.6 million tick values. `Random_WeightedPick` fired
  12,860 times (streams 14, 10, 4, 1); no revolt or virus happened, so the five inline
  steps in `Planet_ResolveRevolt` and `Planet_TryInfectWithVirus` have not fired in a
  real game yet (their bytes are checked against the exe).
- About 2.5 MB per minute of play, most of it random draws. Screen writes (version 3)
  add about 480 bytes a tick on the starmap (~35 MB an hour) once the draw buffers in
  `IG2_DRAW_BUFFERS` are left out; with them it was 29 KB a tick. Other screens
  (colony, battles) may have draw buffers of their own that are not on the list yet.
- The game reads all input from window messages (it imports no DirectInput and no
  cursor or key polling), so the input records hold every click and key.
