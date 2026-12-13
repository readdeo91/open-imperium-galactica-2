# The replayer

`recorder/replay.c`, in the same DLL. It runs when `IG2REPLAY` names a script
(`tools/run.sh` sets it from `IG2_REPLAY`). Scripts come from
`tools/ig2rec.py script REC -o FILE.rpl`; the format is in `recorder/replay.h`. A
replay is recorded like any run, so it can be compared with its recording.

## Script versions

| Version | Carries |
|---|---|
| 1 | per tick: the commands and the values the tick ran with (pause, speed, view, colony planet, start-up and animation flags) |
| 2 | screen frames the recording ran before each tick |
| 3 | stream states screen code left before each tick |
| 4 | screen writes into the simulation (`SCREEN_SIM_RANGES` in `tools/ig2rec.py`) |
| 5 | the frame a pause or speed key was read in (`ui_frame`) |
| 6 | recorded mouse messages on screens where clicks act without commands (`RplInput`) |
| 7 | frames in the pass after a handed-over message (`pass_frames`) |
| 8 | the colony map cell under the mouse with each message |
| 9 | messages read in one pass handed over together (`same_pass`) |
| 10 | a landing's `rand()` state and scene point; `rand()` at every frame (`n_frame_rands`) |
| 11 | after the ticks: new ground objects' bytes (`RplNewObject`) |
| 12 | held ground state per tick (`RplHeld`) with stream states |
| 13 | after the new objects: reads past lists (`RplStrayRead`) |
| 14 | per tick, after the frame `rand()` states: the recording's main-loop passes (`RplPass`: frames, ticks, inputs) from the one after the last tick's to the one that ran this tick, when that group is whole; messages handed over in one pass only when one recorded pass took them |
| 15 | the recording's clock at each tick start (`RplTick.ms`) and at each recorded pass (`RplPass.ms`, from the tick's start) |

The recorder refuses a script of another version, or one whose save differs from
the recorded one (size and hash), and ends the game (exit code 7).

## What a replay forces on the game

- **Commands:** every step's commands are replaced by the recorded ones through the
  game's `Multiplayer_AddDataToBuffer`.
- **Tick values:** pause, speed (and `g_BattleSpeedMultiplier`), view mode, colony
  planet, start-up and animation flags, given before each tick; the screen's own
  values put back at `Net_AdvanceStep`.
- **Screens:** the screens the recording had open are opened one tick ahead through
  the game's own switch; no tick runs while a switch is set up, except ticks the
  recording ran during a screen animation.
- **Screen effects on the simulation:** stream states (carried 50 ticks after a screen
  last drew), screen writes in `SCREEN_SIM_RANGES`, held screen state
  (`HELD_SCREEN_STATE`), menu options set before the load (`START_OPTION_RANGES`).
- **`rand()`:** the recorded state at every frame and tick start; drawing leaves it
  as it found it.
- **Input:** the player's own mouse and keys become `WM_NULL`; recorded mouse
  messages are handed over on the colony screen and the space battle set-up
  (`INJECT_MOUSE_VIEWS`), with the recorded map cell and landing point.
- **Clock values (version 15):** until the first tick the clock runs an hour of
  game time behind the recording's first tick; from then on it is set to the
  recording's clock at every tick start, and held at the recording's value through
  each recorded pass (frames, tick and drawing), never going back. Without pass
  clocks (recordings before format 5) frames add 10 ms each from the tick's value.
  Screens keep times as floats, so absolute values matter: the space battle's
  leaving glide ends when the float clock is 4,000 ms past its float start (16 or
  64 ms steps), and a clock started from real time ended it up to two ticks apart
  in two runs.
- **Timing:** a game clock of 10 ms per screen frame, the clock N times faster
  (`IG2REPLAY_SPEED`, default 32), the main loop's timers set so each pass runs the
  next recorded pass (version 14: its frames, then the tick in the pass that ran it;
  a pass that only took messages is left to the input code; frames already past the
  recording's are not owed again; without recorded passes, the tick's frames and the
  tick in as few passes as possible), flips throttled (`IG2REPLAY_FLIP_MS`).
- **Focus:** the window is held active; `WM_ACTIVATE` is hidden.
- **New ground objects (format 6):** each gets the recorded bytes before its
  constructor runs, and the recorded `rand()` state.
- **Held ground state (format 7):** at every step with an entry, the recorded objects,
  member arrays, paths, building tables and planet records are put back. Pointer
  fields and heap addresses are skipped; arrays whose length changed are reallocated
  through the game's own `operator new` (0x662212) and `free` (0x6617cc). The
  replayer keeps its copies and puts all of them back every step. After putting
  state back the recorder hashes it again quietly, so the next tick is compared with
  what was put back.
- **Reads past lists (format 8):** the recorded guard post cell (through a fake cell)
  and the recorded enemy member value, matched by tick, site and index; a read the
  recording did not make, or one it made that the replay does not, is noted.
- **End:** two passes after the script's last tick the game ends (exit code 3).
- **A replay from a save** (`tools/run.sh game loadN` with `IG2_REPLAY`; the script
  made from the recording's tick after the save, `diff --from-tick-a`): the load makes
  the saved ground objects (new-object site 4), which the recording never made; the
  replayer leaves them alone and copies only the recording's own new objects (it
  stopped at object 0 before, and the replay of the tick-97,903 save crashed at
  4,399 in `ApplyDamageToUnit`). The held planet record's words that hold a heap
  address in the recording are never put back: the loss list head (+0x8c4) is 0
  after a load (a save does not keep the list), and putting the recording's address
  there crashed the next `GrBattle_CountLoss` (0x413400). Autosaves are written in
  the middle of a step and cannot be replayed exactly; use a player's save (slot 14
  at 97,903: `freegame-state-saves/t97903-slot14.sav`, copied to `Saves/save14.sav`).

## Comparing

- `ig2rec.py diff --sim REC REPLAY`: commands, tick values, streams, simulation draws.
- `ig2rec.py held REC REPLAY`: ground state tick by tick (format 7); `--buildings`
  includes building tables; unit matrices within `--ulps` (default 4); `--fields`
  lists the fields that differ.
- `tools/compare_runs.py A B ...`: two replays of one script, frames, clock and
  `rand()` at every tick.
