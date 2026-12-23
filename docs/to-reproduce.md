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
- **A choice in a message cannot be put off once the message is open,** and some messages open by
  themselves. Most only wait in the list: save the game before clicking one, or never click it to
  let it run out. For the ones that open by themselves, load an earlier save to choose again.
- It is fine to stop at any time. Two hours take about 4 GB.
- Afterwards, tell Claude the recording's name, what you did, and anything that looked wrong.

- The game skips a video it cannot find without a word; everything else is the same. The
  videos are in `run/game/Anim` (a copy since 2026-12-22, before that a link to the Windows drive).

## Play sessions, most useful first

- [ ] **Silveda again (story 807).** One recording per ending:
  - [x] "Nem akarok harcolni" (I don't want to fight): ends the story at once:
        `silveda-nofight2.bin`, from slot 8 (2347-01-01, her message already there).
  - [x] "Rendben", the allowed fleet (at most 2 corvettes, 6 destroyers, 20 fighters) at the
        meeting place, the battle won, "Légy a feleségem!": `silveda1.bin`.
  - [x] The same win, but "Hagyd el a birodalmam." (promise to leave my empire):
        `silveda-leave.bin`.
  - [x] The same win, but "Légy a flottaparancsnokom." (my fleet leader), her fleet joined
        and fought: `silveda2.bin`.
  - [x] The same, but the battle lost: `silveda2-2.bin`.
  - [x] No fleet sent there at all: `krahen1.bin`.
  - Short cut: slot 7 (`load7`, 2349-01-01) is two months before the meeting, after
    "Rendben". Every ending from there is recorded.
  - [x] The pirate captain's first offer (6840), "50,000 kreditért megteszem": the captain is
        insulted and the story ends: `captain-money.bin`.
  - [ ] The same offer, "Nem érdekel." Low value: the game's code does the same for both
        answers. **From slot 9** (`load9`, the autosave of 2346-07-01); the offer comes about
        73 days on, in the middle of September. Click "Békét akar?" first.
- [ ] **1. The Kra'hen campaign:**
  - [x] Storyline 710, from slot 10 ("krahen-start rich": 10 billion credits, all research,
        planets revealed) to the victory: `krahen3.bin`.
  - [ ] Storyline 720 (four pirate groups): a **new** Kra'hen campaign from the main menu; the
        game takes the storyline not played last. Refuse the people who offer themselves this
        time, and kill or torture the pirate captain.
- [x] **2. The Shinari campaign**, from slot 11: `shinari2.bin`, won, storyline 550. Not in it:
      the other storyline (530), and the treasure map (story 22), which needs a planet you have
      not seen, so a game without the planets revealed.
- [x] **3. The Solarian campaign:**
  - [x] Storyline 560 (Prof. Zaschkin), from slot 12 to the victory: `solarian4.bin`.
  - [x] The same storyline with the volcano ignored, from slot 15, to the end of the pirates'
        mission: `solarian5-2.bin`.
- [ ] **4. The four scenarios with scripts:** Protect the Toluen ("Védd meg a toluent"), Light
      Heart ("Könnyű szívvel"), Swarm! ("Sokasodjatok!"), Neighbors ("Szomszédok").
      A few minutes of each checks the start; a win or a loss checks the end.
- [ ] **5. One other scenario** from the scenario list.
- [ ] **6. The tutorial**, all parts.

## Things to do in any game

### Messages and spies
- [x] Leave an offer unanswered until it runs out: `solarian4.bin` (1722, never opened).
- [ ] Open a story message that has a star map in it (at 1024x768 if you can).
- [ ] In the original at 1024x768, take a screenshot of a space battle a few seconds in,
  with a ship selected. It settles whether the port's dark red box, the minimap frame,
  the 3D view's left shift and the black weapon icons are the original's too
  (to-trace: "The space battle at 1024x768").
- [x] Do a spy mission that a story gives: `shinari2.bin` (127, 802, 852, 861).

### Planets and colonies
- [ ] Start a colony's self-destruct and stop it before it runs out.
- [ ] Have the colony screen open on the planet when its earthquake comes (story 152).
- [ ] Remove a unit from a planet's orbit for its sell value.
- [ ] Copy a production queue to other planets, and redirect a planet's production.

### Ground battles
- [ ] Give a group several waypoints.
- [ ] Use the Paralyser and the Tank manipulator.
- [ ] Set off mines, and fight a finished fortress's turrets.
- [ ] Let the computer fight a battle with those weapons (automatic battle).
- [ ] Save in the middle of a ground battle, and with troops waiting to land; load each and
      play on.

### Space battles
- [ ] A small ship alone against many fighter wings, played to the end. In the slot 12 play the
      port differs in such a battle, and that recording lacks the details to say why. (Any
      recording from 2026-12-22 14:00 on has them; the 19 battles in `krahen1.bin` match.)

### Screens and the end of a game
- [ ] Open the research, design, help and options screens during a game, and play on.
- [x] Lose a game: `krahen1.bin`.
- [ ] Win a scenario and enter a name in the high scores. (A campaign has no high score.)
- [x] Win a campaign the other way: with one rival left, not allied, accept its surrender
      (story 405): `krahen3.bin`.
- [x] The same, but refuse the surrender: `krahen-refuse.bin`.
- [x] Win by force: refuse, take the last planet, and let the days run until the victory:
      `krahen-force.bin`.
- [x] Win with only an ally left: `shinari2.bin`.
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
| `solarian5.bin`, `solarian5-2.bin`, 2026-12-23 | from slot 15: the volcano's message never opened, its follow-up, the eruption (802), then the organised pirates (804) to their last planet; the port matches all of it |
| `solarian4.bin`, 2026-12-23 | the Solarian campaign from slot 12 to the victory: storyline 560 with the volcano (802), Prof. Zaschkin freed (816), the giga-bomb used (402), the Cha'Karg (809), a research cooperation (810) and the crystals (855 to 858), a transport's mayday answered (108), an offer that ran out unread, 17 space battles; the port matches all of it |
| `shinari2.bin`, 2026-12-22 | the Shinari campaign from slot 11 to the victory, 32 game years: storyline 550 with 502, 802, 816, 852, 860, 861 and 862, story spy missions, the hired captains (176, 177, 184), a hired ship bought and dismissed (242), the Hypergun and the Black Hole generator, 45 space battles, and the win with only the allied Solarians left; it showed one fault in the port (story 861), now fixed, and the port matches all of it |
| `krahen-force.bin`, 2026-12-22 | from krahen3's last autosave: the surrender refused, the last rival left without a planet for 100 days, defeated, and the campaign won by force; the port matches all of it |
| `krahen-refuse.bin`, 2026-12-22 | from krahen3's last autosave: the last rival's surrender refused (story 405), its last planet taken, 5 space battles; ends 4 days later, before the victory; the port matches all of it |
| `krahen3.bin`, 2026-12-22 | the Kra'hen campaign from slot 10 to the victory, 32 game years: storyline 710 with its chapters 842, 841, 830, 831, 832, 817, 834, 835 and 837, half of 815, two warriors hired (222, 227), the slave-master (233), the Seer's supernova (231) and radar (238), the pirate captain enslaved (236), eight random events with their Kra'hen messages, 64 space battles on the screen, the last rival's surrender accepted (405); it showed two faults in the port, now fixed, and the port matches all of it |
| `captain-money.bin`, 2026-12-22 | from slot 9: a ground battle, the pirate captain asked for 50,000 credits, which ends the story (story 807); the port matches all of it |
| `silveda-nofight2.bin`, 2026-12-22 | from slot 8: Silveda's challenge refused, the story ends at once (story 807); the port matches all of it |
| `silveda-leave.bin`, 2026-12-22 | from slot 7: Silveda beaten and told to leave the empire (story 807); the port matches all of it |
| `silveda2-2.bin`, 2026-12-22 | from slot 7: the battle with Silveda lost (story 807), the mercenary refused (242), the crystal's place asked for free (856); the port matches all of it |
| `krahen1.bin`, 2026-12-22 | the Solarian game of slot 7 (not Kra'hen) to a defeat: no fleet for Silveda (story 807), the lost trader ships (118), a trade agreement refused (117), the first crystal with 30,000 paid, waiting and all fighters (856), 19 space battles with their details, every planet lost, the game over 100 days after the last one; it showed three faults in the port, now fixed, and the port matches all of it |
| `freegame-state.bin`, 2026-12-13 | a long free game; the port matches all of it |
| `slot12-state.bin`, 2026-12-13 | a Solarian story play; the port matches up to its last battle |
| `campaign2.bin`, 2026-12-21 | a Solarian story play to the last crystal; the port matches all of it |
| `silveda2.bin`, 2026-12-22 | from silveda1's autosave, eight years on: Silveda as fleet leader, her fleet in battle, the smuggler destroyed (story 304), the first crystal with "Send in all ships!" (story 856); the port matches all of it |
| `silveda1.bin`, 2026-12-22 | from slot 3: Silveda beaten in a played space battle and married (story 807), the smuggler located (story 304); the port matches all of it |
| `campaign2-end.bin`, 2026-12-22 | goes on from there to the victory (story 858): 31 air and laser strikes, 13 Detonators and Devastators set off by hand, a colony demolished to its last building, a self-destruct run out, repairs, the software pirates (story 314); the port matches all of it |
