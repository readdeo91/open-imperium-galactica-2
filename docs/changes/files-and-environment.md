# Files, folders and environment

## The working game folder (`run/game`, not committed)

Made by `tools/make_gamedir.sh "<install dir>"` from the installed game:

- every file copied, except `Anim/` (1.5 GB of videos, only read), which is a symlink. In the user's `run/game`
  it is a copy since 2026-12-22: the link's drive was not mounted after a restart;
- the game's `binkw32.dll` copied as `binkw32_real.dll`, and `build/binkw32.dll` (the
  recorder) copied in as `binkw32.dll`; run it again after every `make`;
- its own `Saves/`, `ig2.ini` (written once by `tools/run.sh setup`) and logs;
- `--logs` turns on the game's own log files (`init/config`: `nolog=0`, `singlelog=1`).

Never swap the DLL while the game runs (`pgrep -a ig2nt | grep -v defunct`).

## Running

- Wine (Arch: `[multilib]`, `pacman -S wine`), with its own prefix under `run/`.
  `tools/run.sh [game|setup] [args]`, e.g. `load6` to load slot 6.
- `IG2_REPLAY=FILE.rpl` makes `run.sh` copy the script into `run/game/recordings/` and
  set `IG2REPLAY`; `IG2_DESKTOP=off` runs without a Wine virtual desktop.
- Wine 11 quirks met: `GetTickCount` froze for tens of seconds and went backwards
  (hence the recorder's own clock); alt-tabbing loses the DirectDraw surface.
- Not changed: `ptrace_scope`, the display or KWin settings.

## Where recordings live

| Place | What |
|---|---|
| `recordings/2026-12-08-slot2/` (committed) | the 86-minute slot 2 session, compressed, with its save and checksums |
| `~/ig2-recordings/2026-12-08-slot2/` | the same, uncompressed |
| `~/ig2-recordings/2026-12-11-slot1-play/` | the 3-hour slot 1 session |
| `~/ig2-recordings/2026-12-11-slot1-f5/` | the 2.3-hour format 5 session and its 96 saves |
| `~/ig2-recordings/saves/` | `save_watch.sh` copies |
| `run/game/recordings/` | test references and replays, 50–160 MB each: the `f7*` to `n7*` series of 2026-12-11/12, and earlier ones; scratch, to be deleted once no longer needed (ask first) |

## Memory safety

Loading two hour-long recordings whole ran the 28 GB machine out of memory twice and
took the desktop with it. Readers stream tick by tick (`iter_ticks`), ad-hoc scripts
pass `keep=`, and long Python runs go under
`systemd-run --user --scope -p MemoryMax=10G -p MemorySwapMax=0`.
