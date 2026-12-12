# Do replays work now?

**Not completely.** State on 2026-12-12.

## What works

- **Long sessions without ground-battle trouble:** a 32x replay of the 3-hour slot 1
  session matched the original in all 216,506 ticks in two runs in a row
  (2026-12-11). The 86-minute slot 2 session has matched in all 103,513 ticks, but
  not in every run.
- **Replays agree with each other.** Two replays of one reference (slot 6, through
  the planet 92 ground battle, 7,284 ticks) are identical in every tick: every draw,
  every held ground value, and their saves except heap pointers.
- **Every random draw matches the reference** in those replays (`diff --sim`: "no
  difference in 7284 ticks").

## What does not, yet

| Problem | Where | Known |
|---|---|---|
| Ground state differs from the reference in 8 ticks | slot 6 run: ticks 1,379, 2,718, 3,357, 3,634, 3,792, 4,785, 4,789, 4,792 of 7,284 | landing state, group flags (+0x188), +0x150, +0x264..+0x26c, two planet records. All written by screen code that runs on the other side of a step in the replay; replays stay on track through the held state ([to-trace.md](to-trace.md) entry 1). The other ~558 differing ticks were unit matrix last bits, rebuilt once per drawn frame; `held` now allows 4 ulps there |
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
