# Do replays work now?

**Not completely.** State on 2026-12-12.

## What works

- **Long sessions without ground-battle trouble:** a 32x replay of the 3-hour slot 1
  session matched the original in all 216,506 ticks (2026-12-11 twice, and again on
  2026-12-12 with recorded passes, script version 14). The 86-minute slot 2 session
  matches in all 103,513 ticks in some runs: on 2026-12-12 one of two did, the other
  split at tick 93,974 as before.
- **Replays agree with each other.** Since the clock follows the recording (script
  version 15), two replays of one script are identical in every tick: slot 6 (4,797
  ticks, every held ground value) and slot 2 (96,242 ticks, ground state and draws).
- **Every random draw matches the reference** in those replays (`diff --sim`: "no
  difference in 7284 ticks").

## What does not, yet

| Problem | Where | Known |
|---|---|---|
| Ground state differs from the reference in a few ticks | slot 6: 4 of 4,797 ticks | the colony background index, the landing click's unit flags and a drag selection ([to-trace.md](to-trace.md) entry 1) |
| Slot 6 runs end in a crash at tick 4,797 | 0x463259: a recorded move order (0x22) for a ground group the replay does not have | the original's handler does not check the slot first (ig2source bugs.md); a result of the ground state differences above, not of the script's end |
| Runs of the slot 2 script | tick 93,974 | every run now splits there the same way: a space battle exit two ticks late, which the format 4 recording cannot place exactly ([to-trace.md](to-trace.md) entry 3) |
| User recordings made before format 8 | the user's slot 1 session, past tick 125,066 | cannot be replayed past its first ground battle: they lack the held state, the reads past lists, and ran without zeroed memory |
| Not covered at all | — | network games, new games (replays start from a save), mouse input on screens other than the colony and space battle set-up |

## So what can be relied on

A replay reproduces commands, every simulation draw and the random streams of a
recording made with the current recorder, and repeats itself exactly. Ground units'
orientation matrices differ in their last bits (they are rebuilt once per drawn
frame), so comparisons allow a few ulps there; 8 ticks of real ground state
differences in the slot 6 run are the next thing to trace.
