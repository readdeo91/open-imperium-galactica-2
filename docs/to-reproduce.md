# What to play and record

The list of things in the original game that no recording shows yet, for whoever plays.
The port has code for them, but nothing has checked it. Tick a box when a recording has it
and the port matches it; new items go here as soon as they are found. Started 2026-12-22.

- **This file:** what to play, most useful first.
- **[stories-to-record.md](stories-to-record.md):** every story event, message and answer still missing.
- **[changes/to-trace.md](changes/to-trace.md):** the technical notes behind the items.

## How to record

From the ig2port folder. Change `NAME` each time, so that no recording is overwritten:

```bash
IG2REC_STATE=1 IG2REC_OUT='recordings\NAME.bin' IG2_DESKTOP=off tools/run.sh game
```

Add `load6` at the end to start from save 6. Then:

- Save in the game before and after anything that matters. The recorder keeps a copy of
  each save.
- It is fine to stop at any time. Two hours take about 4 GB.
- Afterwards, tell Claude the recording's name, what you did, and anything that looked wrong.

## Play sessions, most useful first

- [ ] **1. Finish campaign2** (`load6`, the end of your last play). Get the last crystal and win.
      It gives the victory (858), the win screen, the high score, and perhaps the last
      rival's surrender (405).
- [ ] **2. A Kra'hen campaign from the main menu.** Nothing of it was ever recorded: its
      seven warriors for hire, its Seer events and its storylines (710, 720).
- [ ] **3. A Shinari campaign from the main menu.** Its opening missions, people for hire and
      storylines (530, 550).
- [ ] **4. A new Solarian campaign from the main menu.** It should give the other storyline
      (560, Prof. Zaschkin). Answer differently from last time: refuse people, let the
      terrorists go, ask Silveda for money.
- [ ] **5. The four scenarios with scripts:** Protect the Toluen, Light Heart, Swarm!,
      Neighbors. A few minutes of each checks the start; a win or a loss checks the end.
- [ ] **6. One other scenario** from the scenario list.
- [ ] **7. The tutorial**, all parts.

## Things to do in any game

### Messages and spies
- [ ] Leave an offer unanswered until it runs out.
- [ ] Open a story message that has a star map in it (at 1024x768 if you can).
- [ ] Do a spy mission that a story gives (stories 127, 802, 824, 850, 852, 861).

### Planets and colonies
- [ ] Lose a colony's last building: on a small colony of your own, select each building and
      press Demolish until none is left, then let the game run until it says the colony is
      destroyed. (Shooting every building in a ground battle also empties a planet.)
- [ ] Start a colony's self-destruct: once let it run out, once stop it.
- [ ] Have the colony screen open on the planet when its earthquake comes (story 152).
- [ ] Pay to repair a damaged building.
- [ ] Remove a unit from a planet's orbit for its sell value.
- [ ] Copy a production queue to other planets, and redirect a planet's production.

### Ground battles
- [ ] Give a group several waypoints.
- [ ] Use each special weapon: Paralyser, Manipulator, Detonator, Devastator, pod strikes.
- [ ] Set off mines, and fight a finished fortress's turrets.
- [ ] Let the computer fight a battle with those weapons (automatic battle).
- [ ] Save in the middle of a ground battle, and with troops waiting to land; load each and
      play on.

### Space battles
- [ ] A small ship alone against many fighter wings, played to the end. In the slot 12 play the
      port differs in such a battle, and that recording lacks the details to say why.

### Screens and the end of a game
- [ ] Open the research, design, help and options screens during a game, and play on.
- [ ] Win a game, and lose one. Enter a name in the high scores.
- [ ] Load a save from late in a long game, and play on for half an hour or more.

## Only with the console

Nothing starts these in a normal game. [stories-to-record.md](stories-to-record.md#how-to-get-them)
tells how to turn the console on.

- [ ] **A wormhole:** `story 239` as the Kra'hen, accept, use the deployer, then send a fleet through.
      Only this event makes wormholes in single player.
- [ ] **The other unused events,** listed at the end of [stories-to-record.md](stories-to-record.md).
      Of little use: a normal game never shows them.
- [ ] **The console commands** themselves. The recorder does not note them, so it has to be
      taught that first.

## Done

| Recording | What it gave |
|---|---|
| `freegame-state.bin`, 2026-12-13 | a long free game; the port matches all of it |
| `slot12-state.bin`, 2026-12-13 | a Solarian story play; the port matches up to its last battle |
| `campaign2.bin`, 2026-12-21 | a Solarian story play to the last crystal; the port matches all of it |
