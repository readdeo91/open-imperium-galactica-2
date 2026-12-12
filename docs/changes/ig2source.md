# Changes in ig2source

The decompilation project (`../ig2source`) was changed where the recorder work found
something about the game. Only documentation and names; no code.

| Commit | Date | Change |
|---|---|---|
| c463a8c | 2026-12-10 | renamed `g_Network_IsEnabled` (0x9961f4) to `g_Window_IsActive`: it is the window-active flag (found while making replays ignore focus) |
| a31a926 | 2026-12-12 | `docs/bugs.md` (Ground battles): the target pick (`GrWar_FindEnemyInRange`, 0x439fe0) reads one member value, often past the enemy's list; unset guard posts used as a unit index (`GrWarAI_ReturnGroupToPost`, 0x43a940). `docs/ground-battles.md`: how the target score is made, and the post |
| 3a8e399 | 2026-12-12 | `docs/bugs.md`: move order for a space battle without objects crashes (Space battles); saves contain leftover memory (Code-level bugs) |

Found but not changed there yet:

- `g_Planet_BuildingSlotsAlloc` (0x99e5f4): ig2port's `recorder/ig2.h` describes it as
  "table entries − 1", but `realloc_or_array_resize` allocates count + 2 entries and
  the save writes count + 1; its exact meaning should be settled in names.csv.
