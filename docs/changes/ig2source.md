# Changes in ig2source

The decompilation project (`../ig2source`) was changed where the recorder work found
something about the game. Only documentation and names; no code.

| Commit | Date | Change |
|---|---|---|
| c463a8c | 2026-12-10 | renamed `g_Network_IsEnabled` (0x9961f4) to `g_Window_IsActive`: it is the window-active flag (found while making replays ignore focus) |
| a31a926 | 2026-12-12 | `docs/bugs.md` (Ground battles): the target pick (`GrWar_FindEnemyInRange`, 0x439fe0) reads one member value, often past the enemy's list; unset guard posts used as a unit index (`GrWarAI_ReturnGroupToPost`, 0x43a940). `docs/ground-battles.md`: how the target score is made, and the post |
| 3a8e399 | 2026-12-12 | `docs/bugs.md`: move order for a space battle without objects crashes (Space battles); saves contain leftover memory (Code-level bugs) |
| bb56f99 | 2026-12-13 | `docs/battles.md`: what `EndColonyGroundBattle` does after an automatic battle; `docs/bugs.md` (Ground battles): returning tanks measured from fleet 0, the regroup for the wrong empire |
| 5a19939 | 2026-12-13 | `docs/diplomacy.md`: how a computer empire answers a treaty; `docs/bugs.md` (Diplomacy): a computer empire never accepts an alliance; renamed `g_Diplomacy_TemporaryValue` (0x993ed0) to `g_RandomTable_Stream9`: `GetDiplomaticRelationship` saves and restores random stream 9 around its coin flips (found by the war2 recording) |
| f8e72b8 | 2026-12-13 | `docs/battles.md`: the automatic ground battle step by step (10 damage a step to every group, three pod strikes, the damage scaling, how damage lands on groups, turrets and buildings); `docs/bugs.md` (Ground battles): every attacker is group 0, a Detonator's second blast removes the first target, a dying tank takes the next tank's stack, a destroyed fortress forgotten under its slot number; the Rocket, Rocket 2, Detonator and Devastator entries of the weapon table named `g_GrWarSim_*` |
| 972c53a | 2026-12-13 | `docs/diplomacy.md`: what an accepted exchange, request or gift hands over (and in what order); the war and peace items corrected; `docs/bugs.md` (Diplomacy): a promise of peace is kept by the empire that answered |
| 11f5caf | 2026-12-13 | `docs/ground-battles.md`: `GrWar_TrimObjectLists` goes by the used flags, so a planet's unit count drops when its last groups are removed |
| 9598e66 | 2026-12-13 | `docs/ground-battles.md`: the trim's `CRT_realloc` to 0 bytes flips an empty list's pointer between null and a fresh block |
| 6855e9f | 2026-12-13 | `docs/network-and-saves.md`: what a load does not bring back (the buffer's tail, a load starts as a new session, the autosave's place in the tick, the ground war state: battle objects kept, loss lists dropped, stale unit slot pointers, turret values); `docs/bugs.md`: the save buffer's tail (Code-level bugs), stale unit slot pointers after a load; renamed `g_DefaultMarketData` (0x6d41f8) to `g_DefaultUnitDesigns`: 0x84-byte design records copied into every empire's designs (found by the save converter) |
| 2793d91 | 2026-12-23 | `docs/bugs.md` (Ground battles): a move order (command 0x22) for a destroyed group crashes the game; the handler reads the group before the used check (the slot 6 replays' crash at 0x463259) |
| b06000b | 2026-12-23 | names.csv: `g_Planet_BuildingSlotsAlloc` (0x99e5f4) settled as the highest building slot index n (n + 2 entries allocated, 0..n saved) |
| 527a88e | 2026-12-23 | `docs/bugs.md` (Saves contain leftover memory): the particles' unset life (+0x2c) is read and frees them early when not 0; the building table's unset entries are entry 0 and the slots past the used count, never read |
