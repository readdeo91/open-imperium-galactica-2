# Open Imperium Galactica 2

An open-source reimplementation of **Imperium Galactica II: Alliances** (Digital
Reality, 2000), the space strategy game, as a native 64-bit program in C++20 with
SDL3 and OpenGL.

The aim is **exactness**: the port does what the original `ig2.exe` does, tick for
tick and random draw for random draw, bugs included. Each piece is checked
automatically against recordings of the original running under Wine.

You need your own copy of the original game. The port reads the original's data
files, and this repository holds none of the game's files, art, text or music.

| Starmap | Colony |
|---|---|
| ![The starmap with its radar fields](docs/images/starmap.jpg) | ![A colony](docs/images/colony.jpg) |

> **Status: work in progress, not yet playable from start to finish.** The simulation
> and most of the in-game screens work; there is no sound, no video and no network
> play yet. See [What works](#what-works).

## Contents

- [What works](#what-works)
- [Getting started](#getting-started)
- [How exactness is checked](#how-exactness-is-checked)
- [Repository layout](#repository-layout)
- [Documentation](#documentation)
- [Contributing](#contributing)
- [Legal](#legal)

## What works

| Area | State |
|---|---|
| Simulation (economy, research, AI, diplomacy, espionage, trade, fleets, stories, space and ground battles) | Ported. A recorded game of the original is followed for tens of thousands of ticks with no difference in the game state |
| Loading the original's save files (`saveN.sav`) | Works; they are converted on load |
| Saving | In the port's own format (`.ig2save`), from the options screen's 24 slots |
| Main menu | The menus, Load, the scenario list and Skirmish, the tutorial maps, the campaign's race and difficulty choice. Not the credits or the network menus |
| Starmap, colony, research, design, diplomacy, spies, trade, messages, info, options, help | Done, each with a short list of missing details in [docs/changes/frontend.md](docs/changes/frontend.md) |
| Space battle | Scene, camera, orders, panels and HUD; no weapon effects yet |
| Ground battle | Units shown in the colony view; no HUD, effects or orders yet |
| Campaign and scenario story scripts at the start of a game | Not yet |
| Sound, music, speech | Not yet |
| Videos (intro, story films) | Not yet |
| Network play | Not yet |

The port is developed and tested on Linux. Windows is a goal of the project but is
not built or tested yet. It has been checked against one release of the game (the
Hungarian one); other language versions should work but are untested.

## Getting started

### 1. Get the game files

Install Imperium Galactica II (from your original CD, or a digital release) and find
the folder that holds `ig2.exe`. The port needs that folder and the `ig2.ini` that
the game's `setup.exe` writes there, which holds the video mode and other settings.
If you have never run the original's setup, run it once (on Linux, under Wine).

By default the port writes its saves, the monthly autosave among them, into the
game's `Saves` folder. Pass `--save-dir` to keep them elsewhere; nothing else in the
game folder is ever written.

### 2. Install the dependencies

- CMake 3.25 or newer and Ninja (or another CMake generator)
- A C++20 compiler: developed with GCC 16, also built with Clang 23; CI uses GCC 14
- SDL3, OpenGL and zlib (development packages)

On Arch Linux:

```bash
sudo pacman -S cmake ninja gcc sdl3 zlib
```

On Debian or Ubuntu, SDL3 may need to be built from source if your release does not
package it yet. Without SDL3, CMake still builds the simulation library, the tools
and the tests, but not the game program.

### 3. Build

```bash
git clone https://github.com/readdeo91/open-imperium-galactica-2.git
cd open-imperium-galactica-2
make port          # configures and builds into build/port/
make port-test     # runs the unit tests
```

Or with CMake directly:

```bash
cmake -S port -B build/port -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build/port
```

### 4. Run

```bash
build/port/ig2 GAME_DIR [SAVE | loadN] [demomode] [--save-dir DIR]
```

| Argument | Meaning |
|---|---|
| `GAME_DIR` | the folder of the installed game (with `ig2.ini` in it) |
| `SAVE` | a save to start from: one of the original's `.sav` files or the port's `.ig2save` |
| `loadN` | start from save slot `N`, as the original's own `loadN` switch does |
| `--save-dir DIR` | where the port writes its saves; by default the game's `Saves` folder |
| `demomode` | the original's demo mode switch |

Examples:

```bash
build/port/ig2 ~/games/ig2                                  # the main menu
build/port/ig2 ~/games/ig2 load3 --save-dir ~/ig2-saves     # continue save slot 3
```

The port's saves (`saveN.ig2save`) sit beside the original's (`saveN.sav`) and the
slot list shows the port's first. The original cannot read the port's saves.

## How exactness is checked

The original game cannot be changed or debugged in place, so this project records it
from the inside instead:

1. **The recorder** is a stand-in `binkw32.dll`, the video library the game loads from
   its own folder. It forwards every call to the real library and, in memory only,
   hooks the game's main loop, its random number generator and its input. While
   someone plays the original under Wine, it writes every random draw, every
   command, every input message and regular snapshots of the game's memory.
2. **The replayer**, in the same DLL, plays a recording back into the original, so two
   runs of the original can be compared too.
3. **The checkers** in `port/tools/` load a snapshot from a recording into the port,
   run the port's simulation with the recorded commands, and compare the game state
   and every random draw with the recording, tick by tick. The first difference is
   reported with the function it came from.

The port keeps the original's memory layout for the game state, so a snapshot of the
original and the port's state can be compared byte for byte. The screens are checked
by screenshots against the original.

[docs/porting-guide.md](docs/porting-guide.md) describes the whole method, with every
tool.

## Repository layout

| Path | What |
|---|---|
| [`port/`](port/README.md) | The port: C++20 and SDL3 |
| `port/src/core/` | `ig2core`: the simulation, without screen or sound |
| `port/src/ui/` | `ig2ui`: the screens; the original's Direct3D drawing done on OpenGL 2.1 |
| `port/src/app/` | `ig2`: the game program |
| `port/tools/` | checkers against recordings, `convert_save`, `save_compare` |
| `port/tests/` | unit tests |
| [`recorder/`](docs/recorder.md) | The recorder and replayer for the original (32-bit Windows DLL, no C runtime) |
| `tools/` | Python and shell tools: reading recordings (`ig2rec.py`), the original's disassembly with names (`ig2dis.py`), running the original under Wine, Ghidra scripts |
| `tests/` | Tests of the recorder: hook code, the file format, the replayer |
| [`docs/`](docs/README.md) | Documentation and working notes |

## Documentation

- [docs/README.md](docs/README.md): the index of all documentation
- [port/README.md](port/README.md): what is ported, and how each piece was checked
- [docs/porting-guide.md](docs/porting-guide.md): the working method
- [docs/recorder.md](docs/recorder.md): building and using the recorder, all its settings
- [docs/frontend-roadmap.md](docs/frontend-roadmap.md): the screens, done and to do

Function and variable names in the code and docs, such as `MainGameLoop_Update`
(0x4c1140), are the original executable's, with its addresses. They come from a
separate reverse-engineering project that is not public. The addresses identify each
function in any disassembler.

### Building the recorder

Only needed to record the original. It needs Clang, LLD and `llvm-dlltool` (no MinGW
or Windows SDK), plus 32-bit Linux support (`clang -m32`) for its tests. Running the
original needs Wine.

```bash
make            # build/binkw32.dll
make test       # the recorder's tests
tools/make_gamedir.sh "/path/to/Imperium Galactica 2"   # a working copy of the game with the recorder in it
tools/run.sh    # play the original; the recording goes to run/game/recordings/
```

See [docs/recorder.md](docs/recorder.md) for the details.

## Contributing

Issues and pull requests are welcome. The ground rules:

- **Port the original's code exactly**, its bugs included. Name the original function
  and its address in a comment.
- **Keep game state in the original's memory layout**, so the checkers can compare it.
- **Check the change**: run the unit tests, and the checkers against a recording
  where the change touches the simulation.
- The build uses `-Werror`, so the code must compile without warnings.

## Legal

This project is not affiliated with, endorsed by or connected to Digital Reality,
GT Interactive, or any other developer, publisher or current rights holder of the
game. Imperium Galactica is a trademark of its respective owner.

This repository contains no files of the original game. To play, you need a legally
obtained copy of Imperium Galactica II. The port is written from scratch to behave
like the original, for interoperability and preservation.

The code in this repository is licensed under the [GNU General Public License
v3.0](LICENSE).
