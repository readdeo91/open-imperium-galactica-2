# Documentation

| Document | For |
|---|---|
| [../port/README.md](../port/README.md) | The port: its layout, what is ported and how each piece was checked, the simulation tick, saves |
| [porting-guide.md](porting-guide.md) | The working method: how the original is recorded, how the port is checked against it, how a difference is traced, with every tool |
| [recorder.md](recorder.md) | The recorder and replayer: building, recording a game, the settings, `tools/ig2rec.py`, how the hooks work |
| [records-and-replays.md](records-and-replays.md) | How the recorder and replayer got where they are, and what is still open |
| [frontend-roadmap.md](frontend-roadmap.md) | The screens: the order they are ported in and what each needs |

## Working notes

Kept current with every finding; they are the project's memory rather than
introductions.

| Document | For |
|---|---|
| [changes/](changes/README.md) | The ledger: everything the project changes or adds, in the running original, in saves and files, the formats, the tools and tests, and every front-end finding |
| [changes/status.md](changes/status.md) | Whether replays of the original work, and what is still open |
| [changes/to-trace.md](changes/to-trace.md) | Everything still to trace: what is seen, what is known, how to go at it |
| [to-reproduce.md](to-reproduce.md) | What still has to be played and recorded in the original, as a checklist |
| [stories-to-record.md](stories-to-record.md) | Every story event and choice no recording covers yet |

## Names and addresses

Function and variable names such as `MainGameLoop_Update` (0x4c1140) refer to the
original `ig2nt.exe`. They come from *ig2source*, a separate reverse-engineering
project with the decompilation, the names of the executable's functions and
globals, and a list of the original's bugs (`docs/bugs.md`); it is not public.
The addresses identify each function in any disassembler.
