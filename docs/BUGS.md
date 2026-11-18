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
- O-16: attack_rout entries 0/6/7 are `bra.l 0` — a dispatch to address 0. Unreachable via control (attack_flg values that select them are never set); ported as a no-op and flagged.
- O-17: set_punch's combo mapping is swapped: jab_cnt 1 selects attack 3 (the right-cross sequence), jab_cnt 2 selects attack 2 (the left-cross sequence). The backhand branch plays no sfx.
- O-18: knife_s1_anim has no terminator of its own — the sequence runs on into knife_s2_anim's bytes.
- O-19: clr_knifegun SETS init_gun (rather than clearing it), so the next knife draw fires immediately.
- O-20: tst_d_button_* test d_joy1, the newly-pressed edge byte from Joy1_Read — despite the name they are not double-tap detectors.
- O-21: jf_lr on level 2 branches back into the right-move path even with no right input — the player drifts right on level 2 unpressed.
- O-22: walk_rte's run step is 3x on a slope; walk_lft's run step is always 2x, and walk_lft clears run_flg on release where walk_rte does not.
- O-23: mv_p_l1 has an absolute xpos <= $84 stop; mv_p_r1 has no position check at all.
- O-24: plr_lft_ok / plr_rte_ok contain unreachable blocks — the lock test that branched to them is commented out in the source; only the map-window test is live.
- O-25: tst_slope leaves slope_flg stale on non-level-2 levels; slope_up/dn consume their every-other-call toggle even when the feet test then blocks the step.
- O-26: tst_obsticle uses the attribute value $12 (log_rock) as an object offset, so its XHit write lands on slot 9, not the player.
- O-27: plr_2_nme_body's clear loop ANDs object 15's stat low byte (a stray d1 = -2), and fully-inside enemies fall through into stopplrright.
- O-28: nme_2_plr_hit's final head/body write targets slot 0's tmp4, and its bullet2 ladder case applies the Hit state but skips the damage.
- O-29: get_x zero-extends the offset byte (an xoff of -8 subtracts 248) while get_x_ob does a low-byte-only sub.b — the two getters genuinely differ.
- O-30: tst_hoh_left/right return "yes" when there is NO rail — callers read the inverted sense.
- P-03: PlrFacing was inverted vs NMES.S p_facing (returned flip when the player was left of the enemy; the source returns NOT flip there). AiControl1's gabeF check consumed the inverted sense. Found by the DETECT agent, verified against NMES.S:10430-10442, fixed at integration; the DETECT section's local PFacing copy (source sense) is now redundant.
- O-31: wham2's .up branch is dead: a zero-extended byte load makes its sign test un-fireable, so the bounce always steps down.
- O-32: blocking drains ob_tmp4a twice per frame in plr_hurt; the ladder hurt path also clears the Ouch bit twice (duplicated bclr).
- O-33: swing_anim tests its counter with == 8 while climb_anim uses >= 8 — the two near-identical routines genuinely differ.
- O-34: climb_diag's .cdd/.cud exits have inverted flip sense vs their names.
- O-35: csavesafe overflow — save_restart copies 15 words into the 14-word csavesafe buffer, spilling one word into savexypos[0]; rest_restart consequently restores feet_y_p2 from the saved player x position. Modelled explicitly in the port's RestartSave struct.
- O-36: sort_obs is unstable: its <= swap exchanges equal-feet pairs, reversing their draw order frame to frame.
- O-37: sframe applies the y-flip to only half the sprite pieces of a flipped object.
- O-38: d_pmeter (the HUD panel pass) marks the player Ouch+Dead as a side effect.
- O-39: scrolly2 skips the up-scroll clamp on level 10 only.
