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
| Ground state differs from the reference in a few ticks | from tick 2,718 of the slot 6 run (planet 92): about 560 of 7,284 ticks | almost all are the last bits of floats in a few units' orientation; a few are real (landing state at 2,718, a group's flags at 3,634, two fields at 4,757). Replays agree with each other, so the reference's own run differs. Not the x87 control word (0x27f throughout). Not yet explained. |
| Every run ends in a crash at its last tick | 0x463259, reading +0x188 of a null pointer | the reference does it too, so it may come from how the scripts end the game; not traced |
| Runs of the slot 2 script | tick 93,974 | about every other run diverged there; not re-checked since the 2026-12-12 changes |
| User recordings made before format 8 | the user's slot 1 session, past tick 125,066 | cannot be replayed past its first ground battle: they lack the held state, the reads past lists, and ran without zeroed memory |
| Not covered at all | — | network games, new games (replays start from a save), mouse input on screens other than the colony and space battle set-up |

## So what can be relied on

A replay reproduces commands, every simulation draw and the random streams of a
recording made with the current recorder, and repeats itself exactly. It does not
yet reproduce every ground unit's float state bit for bit, which a port check would
see as differences in ground battles. The next step is finding why the reference's
floats differ from its replays' from tick 2,718.
