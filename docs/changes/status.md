# Do replays work now?

**Not completely.** State on 2026-12-12.

## What works

- **Long sessions without ground-battle trouble:** a 32x replay of the 3-hour slot 1
  session matched the original in all 216,506 ticks (2026-12-11 twice, and again on
  2026-12-12 with recorded passes, script version 14). The 86-minute slot 2 session
  matches in all 103,513 ticks in some runs: on 2026-12-12 one of two did, the other
  split at tick 93,974 as before.
- **Replays agree with each other,** with one exception. Two replays of one reference
  (slot 6, through the planet 92 ground battle, 7,284 ticks) are identical in every
  tick: every draw, every held ground value, and their saves except heap pointers.
  On another reference a drag selection picked other units in each replay
  (tick 4,757); see to-trace.md.
- **Every random draw matches the reference** in those replays (`diff --sim`: "no
  difference in 7284 ticks").

## What does not, yet

| Problem | Where | Known |
|---|---|---|
| Ground state differs from the reference in a few ticks | slot 6 run: 4 of 7,284 ticks (566 before recorded passes and the matrix tolerance) | the colony background index and the landing click's unit flags. A drag selection can pick other units in another run (tick 4,757 of a second reference), and one reference had another draw at tick 4,265 ([to-trace.md](to-trace.md) entry 1) |
| Every run ends in a crash at its last tick | 0x463259, reading +0x188 of a null pointer | the reference does it too, so it may come from how the scripts end the game; not traced |
| Runs of the slot 2 script | tick 93,974 | about every other run diverged there; not re-checked since the 2026-12-12 changes |
| User recordings made before format 8 | the user's slot 1 session, past tick 125,066 | cannot be replayed past its first ground battle: they lack the held state, the reads past lists, and ran without zeroed memory |
| Not covered at all | — | network games, new games (replays start from a save), mouse input on screens other than the colony and space battle set-up |

## So what can be relied on

A replay reproduces commands, every simulation draw and the random streams of a
recording made with the current recorder, and repeats itself exactly. Ground units'
orientation matrices differ in their last bits (they are rebuilt once per drawn
frame), so comparisons allow a few ulps there; 8 ticks of real ground state
differences in the slot 6 run are the next thing to trace.
