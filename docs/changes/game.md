# The original game: what is changed, and how

## On disk: nothing

`ig2nt.exe` (PE timestamp 0x3F563B54), its DLLs and data files are never modified.
The only file-level change is in the working copy (`run/game`, see
[files-and-environment.md](files-and-environment.md)): the game's own `binkw32.dll`
is renamed `binkw32_real.dll`, and the recorder is put in its place as `binkw32.dll`.
The game loads it from its own folder like any Bink DLL. The recorder forwards all
68 Bink exports to the real one.

## In memory: how changes are made

In `DllMain`, before the game's first instruction, the recorder:

1. checks the exe's PE timestamp, and the exact bytes at every place it will patch;
   if anything differs it patches nothing and writes a note into the recording;
2. installs **hooks** (`recorder/hook.c`): the first bytes of a place become a jump
   to a stub that saves all registers and flags, calls a C function, restores them,
   runs the replaced instructions and jumps back. A hook may read anything; a few
   (marked below) also change registers or stack values;
3. replaces a few **import slots** (the game's pointers to Windows functions);
4. makes a few **code patches** that change what the game does (last section).

## Hooks (`g_hooks` in `recorder/ig2rec.c`)

| Hook | Address | What it is for | Changes the game? |
|---|---|---|---|
| `GetRandom` | 0x525170 | records every draw | no |
| `Random_Range` | 0x525110 | records every draw | no |
| `InitRandomTable` | 0x5250d0 | records the seed; a new-game replay gives it the recorded seed | replay only |
| `Net_AdvanceStep` | 0x4e7f40 | the tick record, heap hashes, held ground state; the replayer's per-step work | replay: puts state back |
| `Multiplayer_ProcessGameData` | 0x4e6c30 | records every step's commands | no |
| `SingleStartGame`, `MultiStartGame` | 0x4e8d30, 0x4e8af0 | game starts | no |
| `ProcessGameSaveLoad` | 0x529e3c | a save is loaded: slot, size, hash | no |
| `Multiplayer_SendData` | 0x4e60a0 | the replayer swaps in the recorded commands | replay only |
| tick start | 0x4c1441 | values a tick is about to use | replay: forces them |
| frame start | 0x4c1281 | counts screen frames; `rand()` state per frame | replay: sets `rand()` |
| main loop pass | 0x4c1147 | pass records; the replayer's frame and tick pacing | replay: sets the loop's timers |
| step done | 0x4c16c0 | end of a step; copy of `.data` for screen writes | no |
| `SyncMultiplayerState` | 0x4e5fd0 | where each command was queued from | no |
| fatal message | 0x523096 | the text of "Generate exception?" | no |
| `GrWar_SetCameraTarget`, `UpdatePlanetViewPosition` | (ig2.h) | colony camera state for clicks | no |
| `MainWndProc` | (ig2.h) | hides `WM_ACTIVATE` from the game, so focus changes are ignored | replays, autoplay without input |
| `Game_DrawFrame` and its exit 0x4ba680 | (ig2.h) | drawing leaves `rand()` as it found it (replay) | replay only |
| new tank / turret / mine / loaded object | 0x40c345, 0x40d0e1, 0x429292, 0x42e379 | every new ground object (format 6) | replay: writes the recorded bytes into it |
| heap block | 0x661873 | zeroes fresh heap blocks (see below) | **yes, always** |
| enemy members read | 0x43a0d6 | a read past an enemy's member list (format 8) | replay: hands the recorded value |
| guard post read | 0x43a9d5 | a guard post read past the unit list (format 8) | replay: redirects to the recorded cell |
| terrain fit, vector normalize, matrix multiply | 0x408e20, 0x401c60, 0x401750 | debug notes on unit matrix writes (`IG2REC_TRACE_FROM`/`TO`); the terrain fit's return goes through a stub that notes its result | no |
| battle glide | 0x58a2c0 (`SpaceBattle_StepCameraGlide`) | debug notes on a space battle's leaving glide: the clock, the last draw's clock, the float start (`IG2REC_TRACE_FROM`/`TO`) | no |
| inline random steps | 0x521988, 0x521a9d, 0x521bd3, 0x52477d, 0x524889, 0x5253aa | draws compiled inline (revolt, virus, weighted pick) | no |

## Import slots

| Import | Slot | Replaced by | When |
|---|---|---|---|
| `GetMessageA`, `PeekMessageA` | 0x67e1f8, 0x67e1fc | logging versions; in a replay the player's mouse and keys become `WM_NULL`, and the replayer hands over recorded messages | always (hooked runs) |
| `GetTickCount` | 0x67e19c | a clock N times faster, from `QueryPerformanceCounter`, never going back; in replays a game clock of 10 ms per screen frame | replays, `IG2REC_SPEED` |
| `FindWindowA` | 0x67e214 | reports no other game window, so several copies can run at once | replays, recordings with `IG2REC_SPEED` > 1 |

## Code patches that change what the game does

| Patch | Where | What | When |
|---|---|---|---|
| **Zero fresh heap blocks** | 0x661873 (CRT block allocator, only called by `__nh_malloc`) | its return goes through a stub that zeroes the block before `malloc` or `operator new` hand it out | always, recordings and replays (since c75ff56) |
| **Drop move orders for a cleared battle** | 0x579870 (`SpaceBattle_OrderMove`) | first instruction replaced: if the battle's object list (+0xc20) is null, return (`ret 0x10`) and count it; else go on | always (since c75ff56); noted as `space battle: dropped N move order(s)...` |
| Page flip throttle | 0x470a2f (`Screen_Flip`'s call to `IDirectDrawSurface::Flip`) | flips only every `IG2REPLAY_FLIP_MS`/`IG2REC_FLIP_MS` ms of real time; drawing still happens | replays, `IG2REC_SPEED` |
| Window held active | `g_Window_IsActive` (0x9961f4) | set to 1 at every main-loop clock read (the game runs screen input and drawing only while it is 1) | replays, autoplay without input |
| Autoplay: quick start | 0x4ca156 (`push 4` → `push 0`) | demo mode starts the game's own quick start (mode 3) instead of an empty galaxy | `IG2REC_AUTOPLAY=1` |
| Autoplay: no demo script | 0x4ca1a7 (call `Tutorial_StartScript("demo")`) | redirected to the recorder's `autoplay_start`: all empires to the computer, starmap opened | `IG2REC_AUTOPLAY=1` |
| Autoplay: war | `autoplay_start` | relation 1 (war) for every pair of major empires; with 2 also the met flags and every planet's knowledge for them | `IG2REC_WAR=1` or `2` |
| Autoplay: no demo model | 0x64e280 (`DemoMode_ShowModel`) | first byte becomes `ret` | `IG2REC_AUTOPLAY=1` |
| Stack fill (debugging) | — | zeroes unused stack at each tick and frame start | `IG2REC_STACK_FILL` > 0 (off: it made runs differ more) |

### The two game bugs the recorder removes

Both are described in ig2source `docs/bugs.md`. They are removed because they make
two runs that play the same way differ, so no replay could match its recording:

- **Leftover memory.** The game reads and saves fields of new heap blocks it never
  sets: unit guard posts (+0x24c, used as a unit index), particle effect records
  (0x20–0x34, written into saves), the spare building table entry. Zeroing every new
  block makes those values the same in every run. Not covered: `calloc` (already
  zero), the grown tail of the CRT's `realloc`, direct `HeapAlloc`, and the stack.
- **Move order for a cleared space battle.** A move order whose battle has no object
  list (freed by `InitSpaceBattleData`) crashes at 0x579db0. Seen when a replay that
  had already split from its recording delivered a recorded click.

Recordings made before c75ff56 ran without these two patches; replays of them now run
with them. That is fine for the patched cases (zeroed memory replaces values the
recording held at random), but a replay cannot reproduce a crash the original had
there.

### Game bugs the recorder works around without changing them

- **Target pick reads past the enemy's member list** (`GrWar_FindEnemyInRange`,
  0x439fe0) and **guard posts read past the unit list** (`GrWarAI_ReturnGroupToPost`,
  0x43a940): the recorder records what each read gave (format 8) and a replay hands
  the game the recorded value. The game still makes the read.
- **Unset fields in new ground objects:** the recorder records each new object's
  bytes (format 6) and a replay writes them into its own new object.
