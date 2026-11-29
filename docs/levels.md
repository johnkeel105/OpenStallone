# Level organization

The manual presents seven larger story levels. The ROM
data has 15 internal map segments (`levnum` 0-14). The
boundaries are the game's own: inter-level story screens
run before levnum 0, 3, 4, 7, 11, 12, 14, and the ending
at 15, so each story screen starts a new main level.

Levels are named main-sublevel (for example 3-2 is the
second sublevel of main level 3). The game's Level
Select and OSE both use this naming; `.oslevel` packs
still key on the internal levnum (`levelNN.oslevel`,
NN = levnum 00-14).

| Main | Manual heading | Sublevels (levnum) | Sizes in tiles (wide x deep) |
|---|---|---|---|
| 1 | The Escape from Qualen | 1-1 (0), 1-2 (1), 1-3 (2) | 400x32, 98x128, 458x168 |
| 2 | In Search of the Second Case | 2-1 (3) | 818x32 |
| 3 | On to Travers' Cabin - and Jessie | 3-1 (4), 3-2 (5), 3-3 (6) | 372x32, 52x128, 414x32 |
| 4 | Reach for a Chopper - and Grab Jessie! | 4-1 (7), 4-2 (8), 4-3 (9), 4-4 (10) | 250x32, 36x128, 216x32, 636x32 |
| 5 | The Climb to the Top | 5-1 (11) | 56x480 |
| 6 | All That Money, Lost! | 6-1 (12), 6-2 (13) | 108x30, 34x236 |
| 7 | Face to Face with Qualen | 7-1 (14) | 34x32 |

Bosses end main levels 3 (Strong boss, 3-3), 4 (Boxer
boss in 4-3, then 4-4 runs on), 5 (KungFu boss), 6
(Chopper, 6-2), and 7 (Qualen).
