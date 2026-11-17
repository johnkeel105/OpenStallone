# Bug tracker

Bugs and quirks found while porting Cliffhanger to OpenStallone,
tracked as they're found (John's call, 2026-11-17).

Three kinds:

- **original** — a bug in the shipped game. The port preserves it
  faithfully (it's part of how the game plays) and notes it here.
- **port** — a bug in our conversion. Fixed; kept here as a record
  so the same mistake isn't repeated.
- **divergence** — a place where the port deliberately differs
  from the original (usually because the original reads
  out-of-bounds memory whose contents we can't reproduce).

## Original-game bugs (preserved)

| ID | Where | What |
|----|-------|------|
| O-01 | NMES.S `set_tra_kick` | Writes the punch state (`tra_punchc`), so the travers boss's kick actually runs its punch handler. |
| O-02 | NMES.S `set_tra_hitlo` | Branches into judo's hit handler (`s_jud_hit`), which lands travers in its kick state — so the "unreachable" travers kick handler *is* reached, via light body hits. |
| O-03 | NMES.S `set_box_kolo` | Branches into the strongman's KO routine instead of a boxer one. |
| O-04 | NMES.S nr3 (kungfu) | The hurt setters are reached by `bsr`, not `bra`, so after setting the hit/KO state they fall through into the state dispatch and act again the same frame. Other fighters branch; kungfu doesn't. |
| O-05 | NMES.S nr25 (strongman) | Init declares the **rockman** sprite type, not strongman. |
| O-06 | NMES.S nr9 (rifleman) | The vertical-up aim path never calls `make_face`, unlike every other aim direction. |
| O-07 | NMES.S nr10 (rifle bullet) | The frame-advance code is commented out in the shipped source — the bullet only flickers, never animates. |
| O-08 | NMES.S `in_xlimits` | The v1 range test has its left-side comparison reversed. The game mostly uses v3, which fixed it; v1 is ported literally anyway. |
| O-09 | NMES.S nr40 `chop_generate` | Saves `chop_hx/hy` into `chop_hx_o/hy_o` and immediately overwrites both with constants — dead saves. |
| O-10 | CAIDATA.S `ai_tablegunman` | Only varia 0 and 1 lists exist; varia 2–7 are null. The port pads with nulls and `rfl_fire` guards them. |
| O-11 | CAIDATA.S `AI_CONTTRAVERS` | The travers AI table has exactly **one** entry. Spawning a travers at varia ≥ 1 would read past the table in the original. |
| O-12 | CLIFHANG.S `yes`/`no` flags | Test routines end in `tas yes` / `tas no` and callers branch on the flags — relying on the Genesis 68000 TAS write-back bug (the write doesn't land on real hardware). Ported as bool returns. |
| O-13 | NMES.S `obignore` | The Ignore flag is only ever *tested* by code, never set — it comes from spawn data. The scroll lock's scan silently depends on locks spawning with it set. |
| O-14 | GAME.S/NMES.S sfx id 52 | No equate exists for id 52 (equates jump 51 → 53), though sequence 52 exists in the ROM's seqbank. Ids 30/35 are also marked unused; id 50 has two names. |
| O-15 | NMES.S nr37 (stalactite) | Plays raw sfx id **64**, a sequence header that exists in the ROM but is never referenced by any equate or table. |

## Port bugs (fixed)

| ID | Where | What |
|----|-------|------|
| P-01 | `game/objects.h` | The tmp arrays were declared `uint16_t tmp1[N], tmp2[N], tmp3[N]{};` — in C++ the `{}` binds only to the *last* declarator, so tmp1/2/4/5/7/8 were uninitialised memory since the skeleton. Surfaced as build-layout-dependent flaky hurt routing. Fixed: every array carries its own `{}`. Found in the lift batch (commit `d8ae3168`). |
| P-02 | `game/enemies.cpp` | Seven `NmeDetBase` calls from the rock/avalanche/explosion batches passed the dbox values shifted by one argument (d3 slot took dx), corrupting strike-box geometry. The ndt (damage id) landed correctly, and the tests only checked ndt, so it slipped through. Fixed in the props batch (commit `eb4f3b87`). Lesson: assert box geometry, not just the damage id. |

## Divergences (deliberate)

| ID | Where | What |
|----|-------|------|
| D-01 | `ai_control1` end-of-list | When the AI entry scan runs off the end of a table, the original re-checks limits using the terminator entry's `xfrom/xto` — memory past the table. The port uses the last stored entry's values. |
| D-02 | `set_dynstk` z-speed | The original indexes a 16-entry z-speed table with an unclamped distance value and reads past the end for far throws. The port clamps to the last entry. |
| D-03 | `arca` entry flags | Several original routines enter `arca` relying on the tas yes/no flag state; the port doesn't model the flag-entry skip. No caller-visible difference found so far. |
