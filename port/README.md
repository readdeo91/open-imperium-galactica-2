# The port

A native 64-bit Imperium Galactica 2 for Linux and Windows, in C++20 with SDL3. It
must do exactly what the original does, bugs included (ig2source `docs/bugs.md`);
it does not load the original's save files.

How it is checked: the recorder (`../recorder`) records the original under Wine,
draw by draw and tick by tick. Each piece of the port is checked against those
recordings, starting with the simulation, which runs without screen or sound
(`ig2core`). The tests that need recordings read them from `~/ig2-recordings` or
`../run/game/recordings` and are run by hand; `make port-test` runs the ones that
need none.

## Layout

| Path | What |
|---|---|
| `src/core/` | `ig2core`: the game without screen or sound |
| `src/app/` | `ig2`: the game program (SDL3); for now an empty 640x480 window |
| `tests/` | unit tests (ctest) |
| `tools/` | checks against recordings |

## Build

```bash
make port         # from the repository root: build/port/
make port-test    # unit tests
build/port/ig2    # the window (Esc closes it)
```

## What is ported

| Piece | Original | Port | Checked |
|---|---|---|---|
| Random streams | `g_RandomTable` (0x993eac, 21 streams), `InitRandomTable` 0x5250d0, `GetRandom` 0x525170, `Random_Range` 0x525110, inline copies of the step | `core/random.h`: `RandomTable` | `test_random`; `rng_check` on recordings: the 314-tick new-game recording (4,438 draws, all match from the seed on) and the first 50,000 ticks of the slot 1 session (1,368,539 draws) |
| The C runtime's `rand()` | MSVC `holdrand` | `core/random.h`: `CrtRand` | `test_random` |

Checking the random streams against a recording:

```bash
tools/ig2rec.py rng-vectors REC -o draws.txt [--ticks N]
build/port/rng_check draws.txt
```

Writes to the streams that are not draws show up as differences, and belong to the
functions that make them, not to the generator: a load seeds the table with 0 and
then reads the streams from the save (`Scenario_LoadFile`); `UpdateColonyVisuals`
(0x44f7d0) sets stream 12 to 0 for the scenery's draws and puts it back after;
`GetDiplomaticRelationship` (0x47d9c0) draws from stream 9 and puts the stream back.
In the slot 1 sample those are all of them (4,795 and 6 draws; two more are draws
the load makes before it reads the streams).
