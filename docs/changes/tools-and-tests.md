# Tools and tests

## `tools/`

| Tool | What |
|---|---|
| `ig2rec.py summary REC` | what a recording contains, its notes |
| `ig2rec.py check REC` | follows every random stream; counts resets, restores and unexplained changes |
| `ig2rec.py dump REC [--from N --to N] [--rng --commands --screen --input --all]` | prints ticks and their records |
| `ig2rec.py diff A B [--sim] [--start K --start-b K] [--wait-snapshot]` | first difference between two recordings (commands, draw with source line, tick values, streams, `.data` pages, heap objects, saves) |
| `ig2rec.py script REC -o FILE.rpl [--start K] [--from-save TICK --slot N] [--to TICK]` | builds a replay script (version 13); streams the recording (`load_for_script`); `--to` stops reading after that tick, so a short replay of a long recording takes little memory |
| `ig2rec.py held A B [--show N] [--buildings] [--commands] [--ulps N] [--fields]` | ground state of a replay against its recording, tick by tick (format 7). Unit matrix floats (+0x1c..+0x87) may differ by `--ulps` (default 4) units in the last place of 1.0, counted apart; everything else is exact. `--fields` lists the fields that differ |
| `ig2rec.py rng-vectors REC -o FILE [--ticks N]` | every random draw and seed, as text for the port's `rng_check` |
| `save_reveal.py SAVE [-o OUT] [--planets-only] [--dry-run]` | edits a save so the player knows every planet and has met empires 1–8 (`--planets-only`: planets, no meetings); the others learn nothing about the player (keeps `SAVE.bak`) |
| `ig2rec.py setup-vectors REC -o FILE` | a new game's seed, planet positions (first snapshot) and stream 1 state, for the port's `setup_check` |
| `ig2rec.py tick-vectors REC -o FILE [--snapshots N --snapshots-every K]` | a session's ticks as text for `setup_check`: `T` tick values and stream states, `D` draws, `C` the `rand()` state at each tick start and at each screen frame's start before it, `P` commands, `L` the colony screen's landing clicks (with the frames before them), `W` the screens' writes between ticks to what the step reads (`CHECKER_SCREEN_RANGES`: the planet on screen, the starmap view mode, the diplomatic event records, the battle options, the screen frame counter, the formation picked in a space battle, the battle screen's status fields: each empire's strength, crew level mark and can-act flag, and the once-per-battle flag +0x2de8), `Z planet slot hex` a building's height (+0x14, written by the colony screen; from the held building tables, before the tick's T line), `G planet slot x y hex` a mine's height (+0x1dc, written by the colony screen; the checker applies it once the mine stands at that slot and cell), `S site ok index x y` what a ground battle's read past a list gave (`REC_STRAY_READ`; the checker hands `GrWar_FindEnemyInRange` its values), `N` snapshots. Streamed |
| `ig2rec.py shots REC -o DIR [--from-tick N --to-tick N]` | the recorded pictures of the screen as PNG files, named by tick, time, view and why it was taken (format 11; pictures stored as differences are rebuilt from the first) |
| `ig2rec.py sounds REC` | each recorded sound call: tick, function, its six stack words, `ecx`, the caller and the file name an argument points to (format 11) |
| `ig2dis.py START END`, `--data ADDR [N]`, `--name NAME` | the original's machine code with ig2source's names on calls and globals (needs `ndisasm`), constants as int, float and double, a name's address and back |
| `make_gamedir.sh` | the working game folder ([files-and-environment.md](files-and-environment.md)) |
| `run.sh` | runs the game or setup under Wine (sets `IG2REC_STATE=1` for a game someone plays) |
| `save_watch.sh` | copies every save version out of the game folder |
| `replay_parallel.sh N SCRIPT ORIGINAL ARGS` | N replays at once in separate folders, then diffs |
| `compare_runs.py A B ...` | replays of one script against each other: frames, clock, `rand()` |
| `profile.py FILE --names ...` | names the hot spots of an `IG2REC_PROFILE` sample file |
| `battle_diff.py ORIGINAL.bin PORT.dump [--from STEP --to STEP --max N --all]` | a played space battle's objects, fighter wings and shots, the original's (any recording from format 10, or one made with `IG2REC_BATTLE_FROM`/`_TO`) against the port's (`setup_check` with `IG2_BATTLE_DUMP`), lined up by the battle's step count: the first step that differs, word by word. Words that differ from the first step on (the scene's set-up) are a baseline; the sound and drawing fields are left out (`IGNORE`). Streams both files |

`setup_check` options added 2026-12-13: `IG2_BATTLE_DUMP=FILE[:FROM:TO]` (the current
battle's record, objects and shot lists at each tick start in that tick range, for
`battle_diff.py`) and `IG2_PEEK=addr[:len],...` (those image bytes at each snapshot, the
port's and the original's). `IG2_GROUND_BIN=planet:tick` (added 2026-12-14): after
that step, the planet's used ground groups to `ground<planet>_<tick>.bin` in the
current directory, each as its slot (u32) and the group's 0x290 bytes, to compare
with the recording's held records (`REC_HELD` kind 1).
- `IG2_WATCH_DOUBLE=addr,...`: prints each change of those doubles (8 bytes each) with the tick, e.g. an empire's money (`99c010 + empire*8`). The original's values are only in the snapshots, so this finds when the port's value moves, to compare with them.

Script-building details in `ig2rec.py`: `SCREEN_SIM_RANGES` (what screens may write
into the simulation, each with its reason), `START_OPTION_RANGES`,
`HELD_SCREEN_STATE`, `INJECT_MOUSE_VIEWS`, `STREAM_CARRY_TICKS` (50), `SAME_LOOP_MS`
(2), `unexplained_streams` (stream states a tick must start from), `held_bytes`
(held records with pointer words zeroed for comparison).

## Build and tests

```bash
make          # build/binkw32.dll (clang i686-pc-windows-msvc, lld, llvm-dlltool)
make test     # all tests below
```

| Test | Checks |
|---|---|
| `tests/test_hook.c` (32-bit Linux) | the hook stub: registers, flags, replaced bytes |
| `tests/test_hook_bytes.py` | every hook's expected bytes against the real exe (`IG2_EXE=run/game/ig2nt.exe`; skipped without it) |
| `tests/test_record.c` + `test_ig2rec.py` | the C writer and the Python reader agree on every record type, including held state and stray reads; `held`'s matrix tolerance; recorded passes in the script (`RecordedPassTests`) and a replay that runs them (`test_replayer_follows_recorded_passes`, which also checks each pass's clock); the replay clock set at each tick start (`test_replayer_follows_recorded_clock`) |
| `tests/test_hook_bytes.py` (needs `IG2_EXE`) | every hook's expected bytes are the exe's; reads byte-list macros (`LCG_STEP`, `NEW_OBJ_SITE`) and checks every `g_hooks` entry was parsed (it used to expect a fixed 20) |
| `tests/test_replay.c` (32-bit Linux) | the replayer on a fake game memory (0x788000–0x800000 mapped): commands, streams, writes, inputs, held members, guard post reads; `tests/replay_fake.h` gives it a fake `operator new`/`free` |

State on 2026-12-12: `make test` passes (2 skipped: the exe-dependent ones when the
exe is not given).

## Scratch scripts (not committed)

The 2026-12-11/12 investigation used scripts in the session scratchpad
(`/tmp/claude-1000/s/676432732465/scratchpad/`): reference-plus-replays chains
(`f7chain2.sh` … `n7chain.sh`), `helddiff.py`, `heldclass.py`, `rplparse.py`,
`savemap.py`, `saveblocks.py`, `savenp.py`. They may be gone after a reboot; what
they found is in these docs.

## The port (`port/`)

C++20 with CMake and Ninja (SDL3 for the game program): `make port`, `make port-test`
(ctest: `test_random`, `test_galaxy`). `build/port/rng_check FILE` steps the port's random table
alongside a recording's draws; `build/port/setup_check FILE` runs the new-game set-up from a recording's seed ([../../port/README.md](../../port/README.md)).
`IG2_SAVE_BLOCKS=1 build/port/convert_save GAME_DIR SAVE.sav OUT` lists every block of an original
save as it is read: its number from 0, file offset, length, and the address of one read straight
into memory (2026-12-23; for mapping a save difference to a variable).

The port keeps the game's globals in one image of the original's data sections at
their addresses (`port/src/core/memory.h`, loaded from `ig2nt.exe`, which must be the
recorded build, timestamp 0x3f563b54), so `setup_check` compares any global with the
recording's first snapshot. `tools/ig2rec.py setup-vectors` writes that snapshot to
`OUTPUT.data`. As of 2026-12-12 the set-up matches the original through
`InitGameSubsystems` (3,331 draws); `PlaceBuildingOnPlanet` calls are queued, not placed.

### `tools/storydec.py`: machine code to the port's C++ (2026-12-22)

`tools/storydec.py --func FILE.asm NAMES.csv` prints one function (the output of
`tools/ig2dis.py START END` as FILE.asm) as C++ in the port's form: loops and conditions
rebuilt, ig2source's names, and the calls mapped to the port's functions by
`tools/storydec_calls.py`. Lines starting `//!` name what it could not read (a register
from outside, a string instruction). `--globals CSV FILES` writes the address constants the
files use (`core/story_globals.h`). It assumes the unoptimised code of the story modules
(locals on `ebp`); optimised functions come out only in part.

### `build/port/story_check`: the stories without a recording (2026-12-22)

```bash
build/port/story_check run/vectors/freegame/s102000 run/game 124 1 3000   # story, seed, steps
build/port/story_check --all run/vectors/campaign2/s0 run/game 5 3000     # all, 5 seeds
```

Each story starts from the state in its own process; messages are answered and fleets sent
at random, battles resolved automatically. It finds crashes and code that is missing, not
differences from the original. Build with
`-DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-sanitize=alignment,vptr -fno-sanitize-recover=undefined"`
to find memory errors as well. About 25 stories stop at step 0 by design: they assert that
their map's planet or fleet exists (360..375 the scenarios', others the campaign's).
