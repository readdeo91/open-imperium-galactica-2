# The recorder

`recorder/` builds `build/binkw32.dll` (32-bit Windows, Clang, no C runtime). It
writes one recording per run to `run/game/recordings/` (`IG2REC_OUT` to choose the
name). The file format is in `recorder/record.h`; `tools/ig2rec.py` reads every
version. For what the recorder patches in the game, see [game.md](game.md).

## Format versions

| Version | Date | Added |
|---|---|---|
| 1 | 2026-12-08 | header, seed, game starts, commands per step, every random draw, tick record (step, clock, day, view, speed, pause, battle flags, 21 streams, hashes of changed 4 KB `.data` pages), `.data` snapshots, notes |
| 2 | 2026-12-08 | tick start record: the values a tick is about to use, and the screen frames before it |
| 3 | 2026-12-08 | screen writes (what `.data` changed between ticks), input messages, command origins (return addresses of whoever queued a command), the clock each tick saw |
| 4 | 2026-12-11 | the C library's `rand()` state at every screen frame and tick start (`REC_FRAME_RAND`); in landing notes too |
| 5 | 2026-12-11 | copies of every save written (`REC_SAVE`), main-loop passes (`REC_PASS`), the screen with each message, screen switches (`REC_SCREEN_STATE`), heap object hashes (`REC_HEAP`, fleets and ground objects every 10 ticks) and raw copies (`REC_HEAP_COPY`) |
| 6 | 2026-12-11 | each new planet ground object's bytes when `operator new` returns it, before its constructor, with the `rand()` state (`REC_NEW_OBJECT`) |
| 7 | 2026-12-12 | held ground state every tick (`REC_HELD`): ground objects, member arrays, paths, building tables, the battle part of each planet's ground record (from +0x18c), and objects that went away (`GONE`) |
| 8 | 2026-12-12 | reads past the end of a list (`REC_STRAY_READ`): guard post reads, enemy member reads |
| 9 | 2026-12-13 | the game's save blocks with each snapshot (`REC_STATE`, `IG2REC_STATE`); heap copies of loss lists and proximity grids (`HEAP_LOSSES`, `HEAP_PROXIMITY`) |
| 10 | 2026-12-20 | every space battle by itself (`IG2REC_BATTLE`, on by default): its objects, fighter wings and shots at each new battle step, its record at the first step and every 64th; the fighter wings in the battle copies (`HEAP_BATTLE_WINGS`, kind 10) |
| 11 | 2026-12-20 | pictures of the screen (`REC_SHOT`, `IG2REC_SHOTS`): the back buffer at `Screen_Flip` (0x470a26, after `D3D_EndScene`) when a screen has settled, after a click or key, and every `IG2REC_SHOT_EVERY_MS`; 32-bit pixels split into low and high words, each picture XORed with the one before (up to 63 in a row), then packed by 16-bit runs (`rec_pack_words`); about 1 MB a starmap picture at 1024x768x32. Calls of 14 sound functions (`REC_SOUND`, `IG2REC_SOUND`): PlayMusicTrack, PlaySoundEffect, StopAllMusic, PlayWavFile, PlaySoundEffectFile, PlayClickSound, SoundEffect_Stop, MessageVoice_Stop, MessageVoice_Play, StartSoundBufferPlayback, PlayRaceSpeech, SoundFile_Play, Speech_PlayFile, SpaceBattle_EmitExplosionFlash, with registers, six stack words and the text an argument points to |

### Record types (`REC_*` in record.h)

1 header, 2 seed, 3 game start, 4 commands, 5 random draw, 6 tick, 7 snapshot,
8 note, 9 tick start, 10 screen writes, 11 input, 12 command origin, 13 frame
`rand()`, 14 save, 15 pass, 16 screen state, 17 heap hashes, 18 heap copy, 19 new
object, 20 held, 21 stray read, 22 state, 23 picture of the screen, 24 sound call.

### Held ground state (format 7) in detail

Written at `Net_AdvanceStep` entry, only for what changed since last written:

| Kind | What | Size |
|---|---|---|
| OBJECT (1) | a planet ground object | 0x290 |
| MEMBERS (2) | its member hit-point array (+0x154) | as allocated |
| PATH (3) | its path | as allocated |
| BUILDINGS (4) | the planet's building table | `g_Planet_BuildingSlotsAlloc` × 0x20 |
| STREAMS (5) | the 21 random streams | 84 |
| GONE (6) | a held object no longer exists | 0 |
| PLANET (7) | the planet's ground record from +0x18c to its end (stride 0x8ec) | 0x760 |

Heap addresses inside objects (offsets 0x0, 0x94, 0x154, 0x160, 0x168, 0x170, 0x178,
0x19c, 0x234, 0x270) are left out when deciding whether something changed.

## Settings (environment variables)

| Variable | Default | Meaning |
|---|---|---|
| `IG2REC_OUT` | `recordings\ig2rec-<date>-<time>.bin` | output file |
| `IG2REC_SNAPSHOT_EVERY` | 6000 | ticks between `.data` snapshots |
| `IG2REC_RNG`, `IG2REC_SCREEN`, `IG2REC_INPUT` | 1 | 0 turns off draws, screen writes, input |
| `IG2REC_HEAP_EVERY` | 10 | ticks between heap hashes |
| `IG2REC_STATE` | 0 | the game's save blocks and the loss lists and proximity grids with each snapshot (a checker start) |
| `IG2REC_COPY_FROM`, `IG2REC_COPY_TO` | off | heap object copies every tick in a range (debugging) |
| `IG2REC_SNAPSHOT_OFFSET` | 0 | added to the tick before `IG2REC_SNAPSHOT_EVERY` applies, so a replay from a save takes its snapshots and `IG2REC_STATE`'s state saves (with their side effects) on the recording's ticks: the save's tick − 1 (2026-12-13) |
| `IG2REC_BATTLE_FROM`, `IG2REC_BATTLE_TO` | off | every tick in the range (the recorder's tick count, from the game start or load): the current space battle's record, its objects, its fighter wings (from 2026-12-20) and every shot type's shots (`HEAP_BATTLE`, `HEAP_BATTLE_OBJECTS`, `HEAP_BATTLE_WINGS`, `HEAP_BATTLE_SHOTS` heap copies; debugging, 2026-12-13) |
| `IG2REC_BATTLE` | 1 | while a space battle runs (`G_Net_SpaceBattleActive`), at each tick start whose battle step (+0xc4c) is new: its objects, fighter wings and shots, and its record at its first step and every 64th; a `space battle: copies from step S, tick T` note when one starts. A battle's step can take many screen ticks, so this is one copy per step, not per tick. `tools/battle_diff.py` compares them with setup_check's `IG2_BATTLE_DUMP` (2026-12-20) |
| `IG2REC_SHOTS` | 1 | pictures of the screen (`REC_SHOT`, format 11): `IG2REC_SHOT_DELAY` flips (10) after a screen settled (its view changed and no switch or animation runs) or after a key or click is let go (`IG2REC_SHOT_INPUT`, 1; at most one a second), and every `IG2REC_SHOT_EVERY_MS` (0 = never); `IG2REC_SHOT_MB` (2048) caps them. A picture is the back buffer locked read-only just before `Screen_Flip` flips it (2026-12-20) |
| `IG2REC_SOUND` | 1 | calls of the sound functions (`REC_SOUND`, format 11; 2026-12-20) |
| `IG2REC_BATTLE_MB` | 2048 | what `IG2REC_BATTLE` may write in all; then a note and no more battle copies (about 60 KB a step with 75 ships and 60 wings) |
| `IG2REC_TRACE_FROM`, `IG2REC_TRACE_TO` | off | `fit:`, `fit out:`, `mats:` and `matw:` notes on unit matrix writes in a tick range (debugging; planet 92 is fixed in the code); `glide:` notes on a space battle's leaving glide |
| `IG2REC_TRACE_TICKS` | off | `field:` notes on screen-written ground fields around up to 16 ticks (debugging) |
| `IG2REC_STACK_TICK`, `IG2REC_STACK_CALLER` | off | a call stack for each draw from that caller in that tick |
| `IG2REC_STACK_FILL` | 0 | zero unused stack at each tick and frame (debugging) |
| `IG2REC_MAX_MB` | 8192 | stop writing (and end a replay) at this size |
| `IG2REC_AUTOPLAY`, `IG2REC_AUTOPLAY_INPUT` | 0 | computer plays every empire (with `demomode`) |
| `IG2REC_WAR` | 0 | autoplay: 1 = all major empires at war, 2 = also met and all planets known |
| `IG2REC_DIFFICULTY` | off | 1-4: the new game's difficulty, written to `g_Difficulty` when `InitializeGameSession` draws its seed (before its first read; the `.before` snapshot has it). Changes the game: for checks of each difficulty's start |
| `IG2REC_SPEED`, `IG2REC_FLIP_MS` | 1, 50 | faster clock and flip throttle for unattended runs |
| `IG2REC_PROFILE` | off | sample the main thread to a file |
| `IG2REC_DISABLE` | 0 | 1 = only forward Bink calls |

## Notes the recorder writes (`REC_NOTE`)

Hook problems; crashes (address, access, the whole stack's return addresses);
the game's fatal messages; landings (`colony right-click lands troops: planet ...
cell ... rand ...`); `fpu: control word ...` whenever the x87 control word changes
(added 2026-12-12; so far always 0x27f); `space battle: dropped N move order(s) for a
battle without objects, tick T`; `space battle: SpaceBattle_OrderMove was not as
expected...` if that patch could not be made; every `replay: ...` message.

## Behaviour on errors

- No state (`IG2REC_STATE`) is written before a session is set up (`g_GameInfo_ActiveMax` 0): in the
  main menu's Load it made the game stop with its own assert `GameInfoMut<GameInfoAlloc` (fixed
  2026-12-21).
- An access violation in a replay or an autoplay game: the crash note, then the game
  ends (exit code 5).
- Nothing moved for 180 s in a replay: a watchdog ends the game (exit code 6).
- A replay script the recorder refuses (wrong version, wrong save): the game ends
  (exit code 7) instead of running on as an ordinary game (added 2026-12-12 after an
  old script was refused and the game played on by itself).
- The script's end: two passes after its last tick, the game ends (exit code 3).

## Console commands at a tick (`IG2REC_CONSOLE`)

For making saves. At the start of tick `IG2REC_CONSOLE_TICK` (default 2) of a game the
recorder turns on debug mode and runs the commands in `IG2REC_CONSOLE`, separated by
`;`, through the game's console (`Console_ProcessCommand`, 0x4ba740; the commands are
in ig2source docs/cheats.md). `complete N` is the recorder's own: it finishes item N
for the player through `CompleteResearch` (0x4faf80), which also adds a design for a
new hull. `colonize free` (also the recorder's own) makes every planet with no owner the player's colony, as a colony ship's landing does (`Planet_ChangeOwner` 0x521190, then `Planet_Colonize` 0x5b9760) but with the Colony Hub already built, as `dcol` does. With `IG2REC_CONSOLE_SAVE=N` it then saves to slot N as
`IG2REC_CONSOLE_NAME` (`ProcessGameSaveLoad`, 0x529e3c) and ends the game. Each
command is noted in the recording as `console: …`.

