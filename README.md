# ig2port

Tools for a native 64-bit (Linux and Windows) port of Imperium Galactica 2 that behaves
exactly like the original, built on the decompilation and names in
[ig2source](../ig2source). Private: the work is derived from a copyrighted executable,
and the game's data files are not part of it.

The first piece is the **recorder**: it records what the original `ig2nt.exe` does,
tick by tick, so a port (or any rewrite) can be checked against it and the first
difference found automatically.

## Layout

| Path | What |
|---|---|
| `recorder/` | the recorder, a stand-in `binkw32.dll` (32-bit Windows, no C runtime) |
| `tools/ig2rec.py` | reads recordings: `summary`, `dump`, `diff` |
| `tools/make_gamedir.sh` | makes a working copy of the installed game with the recorder in it |
| `tools/run.sh` | runs the game or its setup under Wine from that copy |
| `tests/` | native tests of the hook code and the file format |
| `run/` | (not committed) working game folder and Wine prefix |

## Build and test

Needs Clang, LLD and the LLVM tools (`llvm-dlltool`), and 32-bit Linux support for
the hook test (`clang -m32`). No MinGW or Windows SDK.

```bash
make          # build/binkw32.dll
make test     # hook test (32-bit), C writer + Python reader tests
IG2_EXE=run/game/ig2nt.exe python3 -m unittest tests.test_hook_bytes -v   # hooks vs the real exe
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
| `IG2REC_DISABLE` | 0 | 1 = only forward Bink calls |

`tools/make_gamedir.sh ... --logs` also turns on the game's own log files
(`init/config`: `nolog=0`, `singlelog=1`).

## How the recorder works

The game imports `binkw32.dll` from its own folder. The recorder takes that name,
forwards all 68 Bink exports to the real DLL (renamed `binkw32_real.dll`), and in
`DllMain`, before the game's first instruction, puts hooks on seven functions and on
the six places where the generator step is compiled inline into other functions.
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
pair of snapshots and lists the differing bytes by global name.

## Limits of this first version

- Only `.data` is hashed. Game objects on the heap are not covered yet; the random
  streams and commands still catch most divergences early.
- `.data` also holds UI and timing values that change with real time, so two runs of
  the original differ there even when the simulation matches. Masking them is next.
- Two separate games of the original cannot be compared yet: a single-player game is
  seeded from the clock, and player input is not replayed. A **replayer** (feed a
  recording's seed and commands back into the original) is the next step; it also
  lets computer-only games be recorded unattended.
- The first real recording (16 minutes, 18,975 ticks, 54 MB) was made before the
  inline-step hooks existed: 110 of its 825,000 stream changes are unexplained, all on
  streams those hooks cover.
- The second (1 h 44 min of play, 124,801 ticks, 263 MB) has **0 unexplained** stream
  changes in 800,207 draws and 2.6 million tick values. `Random_WeightedPick` fired
  12,860 times (streams 14, 10, 4, 1); no revolt or virus happened, so the five inline
  steps in `Planet_ResolveRevolt` and `Planet_TryInfectWithVirus` have not fired in a
  real game yet (their bytes are checked against the exe).
- About 2.5 MB per minute of play, most of it random draws.
