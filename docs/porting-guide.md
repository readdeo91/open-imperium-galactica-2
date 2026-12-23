# How the port is made

This is the working method and the tools, in the order they are used. What each piece
changed and where it stands is in [changes/](changes/README.md); how the recorder came
to be is in [records-and-replays.md](records-and-replays.md); the screens' plan is in
[frontend-roadmap.md](frontend-roadmap.md).

## The aim and the rules

The port is a native 64-bit Imperium Galactica 2 (C++20, SDL3, Linux and Windows
desktop) that does **exactly** what the original `ig2nt.exe` does, tick by tick and
random draw by random draw, bugs included (ig2source `docs/bugs.md`). "Exactly" is
not a goal to approach: every simulation step is compared with a recording of the
original, and the first difference is a bug in the port.

- **Port the original's code, not its behaviour.** Each ported function names the
  original and its address in a comment, and follows its logic in the same order:
  the same float precision (float vs double, `ftol`), the same loop bounds, the same
  reads past the end of a list. Where the order of random draws matters, it always
  does.
- **The original's memory layout stays.** The port keeps the game's globals in one
  image of the original's data sections at their addresses
  (`port/src/core/memory.h`: `m.at<T>(addr)`), and its heap records keep the
  original's sizes and field offsets. So any global or record can be compared with a
  recording byte for byte, and a ported function can be checked against the
  disassembly line by line.
- **Keep the bugs.** A fix changes the game; the port reproduces them and
  `docs/bugs.md` explains them.
- **Saves:** the port loads the original's saves through `convert_save`
  (`port/tools/convert_save.cpp`), and has its own format for its own.

## The two repositories

| | What it holds |
|---|---|
| `ig2source` | the decompilation and everything known about the game: `decomp/` (Ghidra's pristine export), `names/names.csv` (every name given, with the evidence), `src/` (generated from the two: never edited), `docs/*.md` (one file per game system, and `bugs.md`), `ROADMAP.md` (the naming log) |
| `ig2port` | the recorder and replayer (`recorder/`), the tools (`tools/`), the port (`port/`), these docs, and `run/` (not committed: the working game folder, Wine prefix, vectors) |

### Naming in ig2source

Names are never changed by search-and-replace. Add a row to `replacements.csv`
(`FUN_00401000,NewName,evidence`, `OldName,NewName`, or `Function:param_1,localName`)
and run `python3 rename.py`: it checks the name is free, updates `names/names.csv`,
logs the row in `used_replacements.csv` and rebuilds `src/`. Other sessions queue rows
in the same file, so always run it after queueing. Edit `names.csv` itself only with
Python's `csv` module (notes hold commas). ig2source's `CLAUDE.md` says when to use
`graphify` (its knowledge graph) and when plain `grep`.

## The loop

1. **Record** the original playing (a person, or the computer in autoplay).
2. **Make vectors**: text files of what each tick did, from the recording.
3. **Run the checker** (`setup_check`) from a snapshot: it runs the port's simulation
   step by step and compares every random draw, every tick's values and the
   snapshots with the vectors. It stops at the first difference.
4. **Trace the difference**: find the original function that made the different draw
   or value (the draw's caller address and the names table), read it (ig2source
   `src/`, the disassembly with `tools/ig2dis.py`, or Ghidra headless), and compare it
   with the port's.
5. **Port or fix** that function, exactly.
6. **Run the checker again**, and the other recordings' checkers (the free-game one
   must stay at 0 differences), then update the docs (`changes/to-trace.md`, the
   ledger in `changes/frontend.md` or `game.md`) and commit.

The checker getting further along a recording is the measure of progress.

## 1. Recording

```bash
make                                   # build/binkw32.dll, the recorder
tools/make_gamedir.sh "/path/to/Imperium Galactica 2"   # once: run/game
tools/run.sh setup                     # once: the game's own setup
IG2_DESKTOP=off tools/run.sh           # play; the recording goes to run/game/recordings/
```

The recorder is a stand-in `binkw32.dll`: the game loads it, it loads the real one
(`binkw32_real.dll`) and hooks the game's code in memory. It writes one `.bin` file
per run (format in `recorder/record.h`, versions in [changes/recorder.md](changes/recorder.md)).
What it records by default:

- every random draw with its caller, every command, each tick's values and stream
  states, the player's input, the screens' writes to the simulation's memory;
- a `.data` snapshot every 6,000 ticks, and with `IG2REC_STATE=1` (which `run.sh`
  sets for a game someone plays) the game's save blocks and the heap with each, so the
  checker can **start from any snapshot**;
- the ground state of every planet each tick, heap object hashes every 10 ticks;
- every space battle's ships, fighter wings and shots at each battle step (format 10);
- a picture of the screen when a screen has settled and after each click or key, and
  every call of the sound functions with its arguments and file name (format 11);
- every save the game writes (`<recording>-saves/`).

The variables that change this are in the [recorder reference](recorder.md) and at the top of
`recorder/ig2rec.c`. A recording is large (gigabytes for a long game): never load one
whole in Python; the tools stream.

**What makes a useful recording:** a game that goes on past its battles, invasions,
spies and diplomacy, and a story game that gets far into the campaign (each new story
event brings a script to port). For the simulation alone, autoplay records the
computer playing all empires (`IG2REC_AUTOPLAY=1` with `demomode`, `IG2REC_WAR=2` for
battles, `IG2REC_SPEED=32` to run fast). Computer-only battles do not open the battle
scene, so battle copies need a person playing.

**Replays** (`tools/ig2rec.py script` + `IG2_REPLAY`) play a recording back into the
original, to check the original against itself (see [records-and-replays.md](records-and-replays.md)).

## 2. Vectors

Vectors live in `run/vectors/<name>/` (not in `/tmp`, which is a small RAM disk).

```bash
R=run/game/recordings/slot12.bin
tools/ig2rec.py start-state $R -o run/vectors/slot12/s1200 --tick 1200   # .tick .blocks .data .heap
tools/ig2rec.py tick-vectors $R -o run/vectors/slot12/tv2.txt --snapshots-every 1
tools/ig2rec.py unit-heights $R -o run/vectors/slot12/units.txt         # the colony screen's ground placements
```

`tick-vectors` writes one line per draw (`D`), tick (`T`), command (`P`), screen write
(`W`) and so on (the line types are listed in [changes/tools-and-tests.md](changes/tools-and-tests.md)),
plus `tv2.txt.fleetsN` fleet snapshots. A tick's `D` lines come before its `T` line.

## 3. The checker

```bash
make port                      # build/port/ (CMake, Ninja; -Werror)
IG2_UNITS=run/vectors/slot12/units.txt IG2_FLEETDIFF=1 IG2_TICKS=run/vectors/slot12/tv2.txt \
  build/port/setup_check --state run/vectors/slot12/s1200 run/game
```

It ends with `N simulation steps, M with differences`, or stops at the first draw
that differs and prints both sides (stream, caller address, state). A run of a long
recording takes minutes: run it in the background and wait. Useful switches (all in
`port/tools/setup_check.cpp`):

| Variable | Gives |
|---|---|
| `IG2_DRAWS_AT=t` | every draw of tick t, the original's and the port's side by side |
| `IG2_WATCH_INT=addr,...`, `IG2_WATCH_DOUBLE=...` | each change of those globals, with the tick |
| `IG2_SNAP_DIFF=lo:hi[:tick]`, `IG2_PEEK=addr[:len]` | differing words of a memory range at the snapshots |
| `IG2_PAGES=FILE` (from `ig2rec.py pages REC 970000:97a000 -o FILE`) | the ticks where a 4 KB page of .data stops or starts being the original's (planets: 0x970000..0x979fff); `IG2_PAGES_SOLVE=TICK` also names the word when only one differs |
| `IG2_FLEET_TRACE=TICK` | each fleet's change of owner, order and target from that tick |
| `IG2_FLEET_BIN=FILE` | with `IG2_FLEET_TRACE`: every fleet's 128-byte record at each tick from that tick, to compare with the recording's hashes |
| `IG2_FLEETDIFF=1` | the fleet records that differ at each fleet snapshot |
| `IG2_DUMP=FILE`, `IG2_DUMP_AT=t,...` | the port's memory image, for `tools/imagediff.py` (differences grouped by global name) |
| `IG2_BATTLE_DUMP=FILE[:FROM:TO]` | the space battle each tick, for `tools/battle_diff.py` against a recording's battle copies |
| `IG2_GROUND_DUMP`, `IG2_GROUND_BIN`, `IG2_DUMP_GW` | a planet's ground groups, to compare with the recording's held state |
| `IG2_MISSING_FROM=t` | every unported step from tick t on, not only the first of each |
| `IG2_TICKS_KEEP=1` | on a stream difference, take the recording's streams and go on |
| `IG2_SAVE_AT=t,...` + `IG2_SAVE_DIR`, `IG2_LOAD_AT=t:FILE` | save the port's game before a tick, or switch to a save |
| `IG2_AUTOPLAY_WAR=1|2` | for a recording made with `IG2REC_WAR` |

The other port tools: `rng_check` (the random table against a recording's draws),
`save_compare` (two port saves), `convert_save` (the original's saves to the port's).
Unit tests: `make port-test`.

## 4. Tracing a difference

- **Which function:** the draw's caller address is in the checker's output; name it
  with `tools/ig2dis.py --name 0x56c1e0` or ig2source's `names/names.csv`.
- **What it does:** ig2source `src/` (Ghidra's C with the names), then the machine
  code where the C is unclear or the precision matters:
  `tools/ig2dis.py 56c1e0 56c260` (named calls and globals),
  `tools/ig2dis.py --data 6fbe70 8` (constants as int, float and double).
  For Ghidra's own output of one function, `tools/ghidra/DecompileAt.java` headless
  ([tools/ghidra/README.md](../tools/ghidra/README.md)).
- **What the game knows:** ig2source `docs/` explains each system; `docs/bugs.md`
  lists the bugs the port keeps.
- **When the data is not in the recording:** extend the recorder (a hook, a copy), make
  a new recording, then compare. A space battle: `battle_diff.py`. A screen:
  `ig2rec.py shots REC -o DIR` writes the recorded pictures as PNG, and the port's
  `IG2_SHOT=FILE.bmp:N` (or `IG2_INPUT=...,N:shot:FILE.bmp`) writes its own frame.
  Sound: `ig2rec.py sounds REC` lists each sound call with its caller and file.

## 5. Porting

- The simulation (`port/src/core/`, `ig2core`) runs without screen or sound; the
  screens (`port/src/ui/`, `port/src/app/`) keep their state in the same memory image,
  so the simulation reads what it expects. Where a screen does something the
  simulation also does, it calls the core's code.
- A story script is one function per story id, listed in `core/story_scripts.cpp`
  (`kModules`, `kOwn`), with the helpers in `core/story_lib.h`. The files
  `story_scripts_*.cpp` came from `tools/storydec.py`; they are ordinary source now, so
  fix a wrong script there.
- When a script is wrong or incomplete compared with a recording, read its machine code
  (`tools/ig2dis.py`): the decompilation hides many call arguments.
- Stubs that are still missing are listed in [changes/to-trace.md](changes/to-trace.md).

## 6. Checking it still matches, and recording what was done

Before each commit:

```bash
cmake --build build/port -j16
IG2_TICKS=run/vectors/freegame/ticks.txt build/port/setup_check --state run/vectors/freegame/s1200 run/game
# must end: 120294 simulation steps, 0 with differences
make test                      # recorder, reader and replayer tests
IG2_EXE=run/game/ig2nt.exe python3 -m unittest tests.test_hook_bytes   # after changing hooks
```

Then update `docs/changes/to-trace.md` (what is open, where each recording's checker
stops) and the ledger ([changes/frontend.md](changes/frontend.md) for the port,
[changes/recorder.md](changes/recorder.md) for the recorder), and commit with the
paths named one by one (`run/` and scratch files stay out).

## The tools at a glance

| Tool | Use |
|---|---|
| `tools/run.sh`, `tools/make_gamedir.sh` | run the original with the recorder under Wine |
| `tools/ig2rec.py` | read recordings: `summary`, `dump`, `check`, `diff`, `script` (replays), `tick-vectors`, `start-state`, `unit-heights`, `setup-vectors`, `rng-vectors`, `held`, `shots`, `sounds` |
| `tools/ig2dis.py` | the original's machine code and constants with names |
| `tools/battle_diff.py` | a space battle, the original's against the port's |
| `tools/imagediff.py` | the port's memory image against a snapshot, by global |
| `tools/compare_runs.py`, `tools/replay_parallel.sh` | replays of the original against each other |
| `tools/save_reveal.py`, `tools/save_watch.sh` | edit a save to know every planet; copy every save as it is written |
| `tools/profile.py` | name the hot spots of an `IG2REC_PROFILE` run |
| `tools/storydec.py` | translate a function's machine code into the port's C++ (made for the story scripts) |
| `tools/ghidra/` | headless Ghidra: apply ig2source's names, decompile at an address |
| `build/port/setup_check` | the checker |
| `build/port/story_check` | start every story from a recorded state and play on at random, for crashes |
| `build/port/rng_check`, `save_compare`, `convert_save` | the random table, port saves, the original's saves |
| ig2source `rename.py` | give names, with their evidence |

Every tool's options are in [changes/tools-and-tests.md](changes/tools-and-tests.md)
and in the tool's own `--help` or header comment.
