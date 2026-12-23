# Changes made for recording and replaying the original game

This folder is a ledger of everything the recorder and replayer project changed:
what it does to the running game, what the recorder writes, what the replayer
forces, which saves and files were touched, which tools and tests exist, and what
was changed in ig2source along the way. It lists *what* and *where*;
[../records-and-replays.md](../records-and-replays.md) tells the story of *why*,
and the [recorder reference](../recorder.md) is the user reference (settings, commands).

State as of 2026-12-12 (ig2port commit c75ff56 and later).

| File | Covers |
|---|---|
| [game.md](game.md) | The original game: files never changed; every runtime hook and every code patch the DLL makes in memory, including the two game bugs it removes |
| [recorder.md](recorder.md) | Record format versions 1–8, record types, recorder settings, notes it writes |
| [replayer.md](replayer.md) | Replay script versions 1–15 and everything a replay forces on the game |
| [saves.md](saves.md) | Save files: copies, replay slots, hashes, the save files restored or copied by hand, what differs between saves |
| [files-and-environment.md](files-and-environment.md) | The working game folder, Wine, where recordings live, what may be deleted |
| [tools-and-tests.md](tools-and-tests.md) | `tools/` scripts, `ig2rec.py` commands, the build and the tests |
| [ig2source.md](ig2source.md) | Changes made in the ig2source repository because of this work |
| [status.md](status.md) | Whether replays work now, and what is still open |
| [to-trace.md](to-trace.md) | Everything still to trace: what is seen, what is known, how to go at it |
| [../to-reproduce.md](../to-reproduce.md) | What to play and record next, as a checklist |
| [../stories-to-record.md](../stories-to-record.md) | Every story event and choice no recording covers |

Rules that held throughout:

- The installed game on the Windows partition is never written. Everything runs from
  the copy in `run/game`.
- `ig2nt.exe` and the game's data files are never modified on disk. All changes to
  the game happen in memory, in the running process, made by the stand-in
  `binkw32.dll`, and each is refused (not applied) if the bytes it expects differ.
- The port must behave like the original, bugs included. Where the recorder removes a
  game bug (see [game.md](game.md#code-patches-that-change-what-the-game-does)), it
  does so in recordings and replays alike, so the two stay comparable; the bug itself
  is documented in ig2source's `docs/bugs.md`, and the port will still reproduce it.
