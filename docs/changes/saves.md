# Save files

## What the recorder does with saves

- **Copies** (format 5): every save the game writes, the player's and the
  autosaves (slots 23 and 24, every half game year), is copied to
  `recordings/NAME-saves/t<tick>-slot<slot>.sav`, and its size and hash recorded.
- **Replays write elsewhere:** a replay's saves go to slot + 100 (`save124.sav` for
  an autosave into 24), never over the player's.
- **Compared by their own bytes:** the game writes a save over the old file without
  truncating it, so only the save's own length is hashed and compared.
- **Loads are checked:** a replay that starts from a save refuses to run when the
  save in that slot is not the recorded one (size and hash).
- `tools/save_watch.sh` copies every save version from outside the game to
  `~/ig2-recordings/saves/<date>/`.

## Save files changed by hand in `run/game/Saves`

| When | File | Change | Why |
|---|---|---|---|
| 2026-12-11 | `save6.sav` | copied from `~/ig2-recordings/2026-12-11-slot1-f5/ig2rec-20261211-154515-saves/t122233-slot6.sav` | slot 6 (a menu save written between ticks) is the start of the replays of the planet 92 ground battle |
| 2026-12-12 | `save8.sav` (new) | made from `save1.sav` by the game itself: loaded, the `r` research cheat run, then the 21 items `r` skips (AI priority 99 for the race: torpedoes, cloaking, space bases, mines and others) finished with `CompleteResearch`, saved (`IG2REC_CONSOLE`, recorder.md). Then empire 8's money edited to 10,000,000,000 (budget pools 1-3 at 40/40/20%). All 124 items of its tree done, 16 designs added for the new hulls. A first version that only set the status bytes left the new items unusable in the F5 design screen and in production. Later every planet (all 99) marked discovered for empire 8: planet record +0xd8 + empire*2 set to 1 where it was 0, the same write the story scripts make. A first pass skipped the 14 planets with x below -200 as removed; they are real planets in the west (Aurora, Exterior, Orion) | asked for by the user |
| 2026-12-12 | `save12.sav` (new) | from the user's new Solarian story start `save11.sav` (empire 1): the game ran `r` and finished the 19 items `r` skips with `complete N` (IG2REC_CONSOLE), saved; then money edited to 10,000,000,000. All 125 items of its tree done; the 67 status-0 items (story or other races) left. Loaded and ran 800 ticks; save24 checked unchanged. Later 10 spies added (slots 2-11; slot count and hired count 1 -> 11): copies of the Solarian template (0x6d34f8 + race*0x4c) named Raven, Ryan, Quinn, Kilroy, Troian, Dane, Shanarri, Zarek, The Boar, Stash; Ready, hired, rank 20, XP 90,000, all four skills 99, no skill points | asked for by the user |
| 2026-12-12 | `save9.sav` (new) | slot 8 with every planet that had no owner (90) made empire 8's colony by the game (`IG2REC_CONSOLE='colonize free'`: Planet_ChangeOwner, then Planet_Colonize with the Colony Hub built), then the 2 planets still unknown marked discovered. Loaded and ran 1,726 ticks | asked for by the user |
| 2026-12-12 | `save24.sav` (again) | overwritten at 19:07 by the game's own "Autosave 2328 1 1" during the slot 8 and 9 load tests; restored from `t167997-slot24.sav`; the overwritten file kept as `kept-save24-20261212-c.sav` | |
| 2026-12-12 | `save1.sav`, `save2.sav` | copied to `kept-save1-20261212.sav` / `kept-save2-20261212.sav`, replaced by the slot 1 and 2 recordings' saves for regression replays, then put back (checked byte for byte) | the run folder's own saves differ from the recordings' |
| 2026-12-12 | `save24.sav` (again) | overwritten at 12:34 by a mistaken replay (a new-game script for a load, so the game played on its own and autosaved); restored from `t167997-slot24.sav` by the slot 6 chain; the overwritten file kept as `kept-save24-20261212-b.sav` | |
| 2026-12-12 | `save24.sav` | restored from `.../t167997-slot24.sav` in the same folder | an old-version script was refused and the game ran as an ordinary game, which overwrote the autosave |
| 2026-12-21 | all saves | the whole folder (26 files) and `run/game/recordings` copied to `~/ig2-recordings/2026-12-21-all/` (catalogue `CATALOG.md`, `SHA256SUMS` checked), then every save removed from `run/game/Saves` | the user starts a new set of manual saves; replays need their start save copied back from there |
| 2026-12-21 | `save12.sav` | put back from that archive, unchanged | the user keeps the rich, all-research Solarian story start |
| 2026-12-21 | `save13.sav` (new) | `save12.sav` through `tools/save_reveal.py` (empire 1 meets empires 2–8, 88 more planets discovered; 1 owned and 29 hidden left), save name changed in the header to "story rich research revealed"; `convert_save` reads it | asked for by the user: the campaign start with the planets discovered |
| 2026-12-21 | `save1.sav` | the user's new Solarian story start "Solarian2-start" (original kept as `~/ig2-recordings/2026-12-21-all/after-archive-save1-original.sav`): IG2REC_CONSOLE `r` plus `complete` 39 40 41 42 55 56 78 79 80 149 151 153 154 155 156 160 168 171 172 (the items `r` leaves; 125 done, the same items as save12); the 10 spy records of save12 (slots 2-11) appended to empire 1's spy block, slot count and hired count 1 -> 11; `tools/save_reveal.py` (met 2-8, 85 planets); then loaded and `m 2000000000` five times at tick 300 and saved as "Solarian2-start rich" (clock 41889884). Money written into the save (`g_Empire_Money`) does not last: the campaign's opening sets it to 80,000 within the first 300 ticks, so save12's edited 10,000,000,000 is probably lost on loading too. Checked: loaded and ran 1,500 ticks, money 10,000,081,320, 11 spies, 125 items | asked for by the user |
| 2026-12-21 | `save2`–`save6`, `save24` (new, the user's) | the user's play from slot 1 "Solarian2-start rich", recorded as `campaign2.bin` (154,161 ticks, format 11, state snapshots): s1 (tick 51,733), Silveda (70,007), crystals (124,279), crystalscracked (145,067), end (154,089, where they quit) and the autosave. Copied with the recording and its 74 save copies to `~/ig2-recordings/2026-12-21-campaign2/` (`SHA256SUMS`, `CATALOG.md`); left in the game | the user's campaign; all 79 load in the port (`convert_save`, nothing skipped) |
| 2026-12-22 | `save7.sav` (new), `save24.sav` | slot 7: a copy of `silveda1-saves/t5241-slot24.sav` (2349-01-01), made by the user; slot 24: the game's autosaves of campaign2-end, silveda1, silveda2, krahen1, silveda2-2 and silveda-leave (now 2350-01-01). Copies in the archives of those recordings | to try Silveda's other endings |
| 2026-12-22 | `save8.sav`, `save9.sav` (new) | copies of campaign2's autosaves `t66392-slot24.sav` (2347-01-01) and `t57723-slot24.sav` (2346-07-01) from `~/ig2-recordings/2026-12-21-campaign2/` | to answer Silveda's and her father's first messages differently; slot 3 is after the answer |
| 2026-12-22 | `save10.sav` | the user's new Kra'hen story start "krahen-start-1" (empire 5, 2327-03-12; the original kept as `~/ig2-recordings/saves/2026-12-22/save10-krahen-start-1-original.sav`), now "krahen-start rich", at the same clock (41889561): at tick 2 IG2REC_CONSOLE `r`, `complete` 37 39 40 41 42 78 79 80 150 151 152 154 155 156 157 160 (the items `r` leaves; all 111 done) and `m 2000000000` five times, then `tools/save_reveal.py --planets-only` (94 planets; 17 hidden story planets left; nobody newly met, so first contacts still happen by fleets). The Kra'hen opening does not reset the money, unlike the Solarian. Checked: 1,500 ticks in the original, money 10,000,051,650, and the same run in the port, 1,497 steps with 0 differences. Cost of the reveal: random event 137 needs a free planet the player has not seen near an own one, else its check fails and it ends at once | asked for by the user |
| 2026-12-22 | `save11.sav` | the user's new Shinari story start "shinari-start" (empire 3, 2327-03-12; the original kept as `~/ig2-recordings/saves/2026-12-22/save11-shinari-start-original.sav`), now "shinari-start rich", at the same clock (41889561): at tick 2 IG2REC_CONSOLE `r`, `complete` 37 39 40 41 56 78 79 80 149 150 151 154 155 156 157 160 171 172 173 (the items `r` leaves; all 116 done) and `m 2000000000` five times; then `tools/save_spies.py --race 3` (ten rank-20 spies, all skills 99, as in save12; slots and hired 1 -> 11, with the user's own Preygod) and `tools/save_reveal.py --planets-only` (94 planets; 14 hidden story planets left; nobody newly met). The Shinari opening does not reset the money. Checked: 1,500 ticks in the original (`shinari-check.bin`), money 10,000,076,329, 11 spies, and the same run in the port, 1,484 steps with 0 differences. Same cost of the reveal as in save10 (random event 137) | asked for by the user |
| 2026-12-22 | `save24.sav` | the game's autosave of shinari2 (2359-07-01, tick 130,562); the one before it is in the krahen-force archive. Copied to `~/ig2-recordings/2026-12-22-shinari2/` with the 64 others | the user's play |
| 2026-12-22 | `save12.sav` (new) | the user's new Solarian story start "solarian2" (empire 1, 2327-03-13; the original kept as `~/ig2-recordings/saves/2026-12-22/save12-solarian2-original.sav`), now "solarian2 rich", at the same clock (41889621): at tick 2 IG2REC_CONSOLE `r`, `complete` 39 40 41 42 55 56 78 79 80 149 151 153 154 155 156 160 168 171 172 (as for save1; all 125 done) and `m 2000000000` five times; then `tools/save_spies.py --race 1` (slots and hired 1 -> 11, with the user's own Zeroman). The planets are **not** revealed: not asked for, and the treasure map (story 22) and random event 137 need unseen ones. This save is past the opening's money reset: after 1,500 ticks in the original (`solarian-check.bin`) money 10,000,081,575, 11 spies, 125 items; the same run in the port, 1,497 steps with 0 differences | asked for by the user |
| 2026-12-23 | `save13.sav`, `save14.sav` (new), `save24.sav` | the user's own saves "w22" and "w23" in solarian4, and its last autosave (2364-01-01). Copied to `~/ig2-recordings/2026-12-23-solarian4/` with the others | the user's play |
| 2026-12-23 | `save15.sav` (new) | a copy of solarian4's autosave `t30109-slot24.sav` (2336-07-01) | to leave the volcano's message (8020) unopened and get storyline 560's other half |
| 2026-12-23 | `save24.sav` | solarian5-2's last autosave; solarian4's is in its archive | the user's play |

The originals stay in `~/ig2-recordings/`; nothing in the Windows-partition install
was touched.

## What a save holds that differs between runs

A save is a chain of blocks, each a 4-byte length and its data (`ReadWriteSaveData`).
Two saves of identical play were compared block by block (2026-12-12):

| Difference | Cause | Status |
|---|---|---|
| ~3,000 bytes of heap addresses | the save code writes pointer fields along with the data | stays: not used as pointers after a load |
| 20 particle records (0x44 bytes) with random bytes at 0x20–0x34 | `DrawParticle` (0x4287e0) never sets them (the life +0x2c among them, which is read); `SaveGroundWarState` writes the whole record | gone since fresh heap blocks are zeroed |
| one planet's unused building entries | the table is saved as entries 0 to n (n the highest slot index); entry 0 and the slots past the used count are never set, and nothing reads them | gone since fresh heap blocks are zeroed |
| two floats and one int near the start (blocks 197, 198, 2001) | not identified | between a reference and its replays only; two replays agree |

With zeroed heap blocks, two replays' saves differ only in stored heap pointers.
The bugs are in ig2source `docs/bugs.md` (Code-level bugs).

## save8 with everything revealed (2026-12-12)

`save8.sav` ("rich, all research", empire 8, 2327-3-12) was edited with
`tools/save_reveal.py` at the player's request: empire 8 has met empires 1–7 and
knows 97 more planets (the other empires' tables are unchanged). The original is
kept as `kept-save8-20261212-before-reveal.sav` (also `save8.sav.bak`). Recordings
that load slot 8 after this start from the edited save.
