# Unused features in the original game

Development switches and dead content found in the
original source (CLIFHANG.S) and ROM data, noted
2026-12-04. None of these ship in the retail build
unless noted.

## Assembled out / switched off

- **Sound test** (`sound_test=0`): a title-screen
  sound-test mode with a hex readout, assembled out of
  the shipped configuration.
- **Super punch** (`super_punch=0`): disabled.
- **Two knives** (`two_knives=0`): variant where the
  knifeman drops 2 knives.
- **Unlimited lives** (`max_lives=0`): debug switch;
  OpenStallone's Story mode revives the idea.
- **Debug disables**: `disab_nme`, `disab_locks`,
  `disab_trigs`, `disab_plrhit`, plus `debug` and
  `lose_energy` (don't lose energy) — all off.
- **Demo recording** (`create_demo=0`): records attract
  demo data; off in retail.
- **Number print** (`num_print=0`): debug number overlay.
- **Start level cheat** (`start_lev`): boot level
  override feeding `cheat_levnum`; retail boots at 0.
- **Assembler trap polling** (`KeepTraps=0`).
- **Alternate climb button** (`spd_climb` variant):
  climb on button C instead of A; retail uses A.

## Dead content

- **Level 13 Strongman spawn**: ROM trigger entry L12 #0
  (type 25 at 568,1152) can never trigger in play. It is
  the only never-spawned entry across all 15 levels
  (spawncheck); OSE marks unreachable spawns.
