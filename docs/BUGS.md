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
- P-04: the enemytest probes scenario (w20) placed its stop cells in map row 0, but gua2 addressing samples row 7 for feet=0x100 — the scenario could never pass as written. It went unnoticed because that era's green runs were a stale binary (the batch's own warning). Fixed by placing the cells in the sampled row; the port's addressing was verified byte-for-byte against DETECT.S gua2 / NMES.S oulft.
- P-05: the enemytest control scenario (w23) expected the scrolly2 tail for a hurt player, an expectation written against the PlrHurt stub. The real plr_hurt normal exit (.nd) ends tas yes, and control's .o_hit branches bmi to scrolly — so the correct tail is 0. Test fixed; the port was right.
- O-40: WEAPS.S never shipped. CLIFHANG.S's include list omits it, no WEAPS label appears in CLIFHANG.SYM, and every one of its 37 tracked routines is a bare `rts` — the secondary-weapon/enemy-bullet system (player axe/dagger/shuriken/grenade/mine/homing/charge/bomb, the rot_arc/traject projectile zoo) was cut before the retail build. The port carries the bl_routs table and the empty routines faithfully. Side notes: plr_magn has no table entry at all; there is no rot_arc3 (the family jumps rot_arc2 -> rot_arc4); hitwall_sfx (sfx 21) is the file's only non-`rts` body and is itself unreachable.
- O-41: `anims` aliases `panel`. The a2f.seg incbin is commented out in the shipped source, so in the shipped ROM both labels sit at $D1860 (SYM- and ROM-verified) — MAIN.S's anim_chars uploads its "animated character" tiles from the panel tilemap's name words.
- O-42: tidy_objects DIVERGES between the released source and the shipped ROM. Source: its `;rts` is commented out, so it falls through into tidy_vars2/tidy_vars and wipes the object store set_plr just populated (the plr index survives). ROM ($1664, hand-decoded): jsr dnld_dyna + clr_obs (which only resets the spawn-id list), then it saves ot_cnt, forces $FF, runs g_trig_area + tobs2 once, restores ot_cnt, returns — no vars clear at all. **UPDATE 2026-11-17: the port now follows the ROM (P-11)** — play-testing proved the source version cannot start a game (it erases the player object in start_game), so the ROM is the spec here, the same rule as OpenLT's 1.0a-wins precedent. Flagged to John; reversing it is the same five-line swap if he rules otherwise.
- O-43: set_anims' countdown ramp: the loop counter is the stored value, so canim_del[i] = 31-i rather than 32 copies of 0x1F.
- O-44: set_continues uses the same difficulty tests as set_lives but the inverted scale — hardest gets 3 lives yet 5 continues.
- O-45: pix_xyvec references pxxy43 twice; the pxxy44 data ({0x180,0x1C0}) exists but is never referenced, so level 13 starts at pxxy43's position.
- O-46: set_dims reads word tables with move.l, so each stored map_wide/map_deep long's low half is the NEXT level's value. Only word reads are ever made — invisible in play.
- O-47: set_maplines writes 256 entries into a 255-word table; the extra word lands on p_hit_x1, which tidy_vars clears later in the same setup.
- O-48: dma_delay's sense is inverted: nonzero means paused (it is the pause flag, not a DMA delay).
- O-49: kill_sfx is level-gated and deferred: only levnum 13/10/2 stop anything (hele/batsleft/avalanche loops), the `kill` macro only records stop_sfx1 for the vblank dispatch, and other levels' loops keep playing across death.
- O-50: set_sfx drops a new sfx silently when the queue is full, and sfx_poll is never cleared after filing.
- O-51: MAIN.S's JOY_A/B/C equates (A=4/B=5/C=6) contradict the joy_read decode (B=4, C=5, A=6, Start=7) — the equates are unused leftovers; the decode matches the button defaults.
- O-52: numbers has a dead second half after its first rts; wipe_obs has a dead tail after its final bra; playrecord_demo carries a dead duplicate debounce block. All unreachable, noted in the port.
- O-53: tst_cycles below pix_x 0x2800 matches no band, so cyc_num keeps its previous value and no recolour happens.
- O-54: col_cycle's forward path is unreachable (cyc_dir is 0 for all shipped cycles), and col_anim/anim_chars are dead features — can_num/char_an_num are zeroed by every slev routine and never set nonzero anywhere in the package.
- O-55: at boot the vblank music dispatch calls stop_music(-1) (music_number=0 != last_music=-1) before starting song 0. The port calls StopMusic(-1) faithfully; the audio layer must tolerate -1.
- P-06: the MAIN.S slice's SetWhitein/SetBlackin set faded_flg and started pfader at 0x1E0/0; the source (MAIN.S:2090/2099) CLEARS faded_flg in both and starts pfader at def_whiteout (-16) / def_blackout (+16). Found by the FLUFF slice's cross-check (its fade-wait polls faded_flg, which the wrong values would have wedged). Fixed at FLUFF integration; the out-setters were already correct.
- O-56: FLUFF front-end quirks, all preserved: title art is drawn twice on the full boot path; frame_pal is always fluff0_pal for all nine fluff screens; message_scroll's wrap target (col 0) differs from its initial position (col 32); printer's space writes literal name word 0, skipping the base add; dolegals cannot be skipped (frame_delay2 ignores Start); the continue countdown gives '0' a full extra second before declining; f_xy is nine identical {0,1} pairs. One bounded divergence: bytes >= $60 in a message stream would overread conv_tab in the original; the port clamps them (real streams never contain them).
- O-57: facing_plr never looks at the player: it calls get_xs with d1=0, adds $18 to the zeroed d2 and compares against the enemy's own right edge — the player-side value in d3 is unused, so for most enemies the answer is just its XFlip bit. Its only caller (set_ob_face) is itself uncalled anywhere in the package. Ported literally as FacingPlr.
- O-58: home_z reports "not home" when z-aligned with oside set (the aligned exit splits tas yes / tas no on oside), so walk_to keeps homing in x even when z is aligned. Preserved in HomeZ.
- O-59: det_plr is dead code — its only caller is nr5's else-branch, compiled out by tect_yn=0. The set_ob* spawn family, get_free_bob and ob_homer are likewise callerless in the shipped package. Ported anyway.
- P-07: set_kfu_bckflip plays sfx 37 TWICE in the source (`sfx backflip_s` then `sfx kfu_backf_sfx` — two equates, both 37); the port played it once. Found by the NMES tail audit; fixed at integration.
- P-08: v0.1.0's Windows exe linked the llvm-mingw C++ runtime dynamically, so it imported libc++.dll and libunwind.dll — neither shipped in the zip, and the exe refused to start on John's PC ("code execution cannot proceed"). Found by John's test of the release. Fixed by linking the app with -static (app/CMakeLists.txt); the exe now imports only SDL3.dll, KERNEL32 and the Windows CRT. Lesson: check the import table of any cross-built exe before packaging it.
- P-09: the shell never called VBlankService. The game code was written expecting the shell to run the v_blank tick once per frame (its header in game/main.cpp says exactly that), but PumpFrame only polled input, presented and rendered audio. Everything the tick carries was dead in v0.1.0/v0.2.0: pad reads with debounce (so the title menu never saw Start — the game could not be started, and live gameplay got no input either), the GEMS sfx/music dispatch (no music or sfx in real play despite the audio core working), the sprite tile DMA flushes, the panel dump and the per-second timer. The attract demo masked all of it: it needs no pads (PlayRecordDemo feeds recorded inputs) and the headless checks only ever proved the demo ran deterministically, never that the front-end screens worked. Found by John's test of v0.2.0 (garbled title text, "can't even get into the menu"). Fixed by calling VBlankService from PumpFrame before Present, and removing the manual FadeRouts step from the shell's WaitFade (the tick steps fades now; stepping in both places ran fluff fades twice as fast). Lesson: a service routine with no caller is a silent killer — grep for callers of every "the shell runs this" routine at integration time, and visually verify front-end screens, not just gameplay hashes.
- P-10: when a fade completed, Present() stopped using the fade target palette and fell back to the world's standing game palette — which the front-end never loads, so after every front-end fade-in the title/legals text banks (never written) rendered black and the logo kept stale colours from an earlier screen. On hardware the fader writes into CRAM, so the completed palette simply stays live. Fixed in the shell's FadeRouts: on completion the target palette is adopted into the world's standing palette (32 words while the fluff frame machine owns the palette, else 64). Found alongside P-09 via frame dumps of the title sequence; the garbled "double image" legal text was this plus the unserviced scroll/palette state, not the font data (font_s and the title font both verified byte-clean against the ROM).
- P-11: tidy_objects — the O-42 divergence, resolved for the ROM (see the O-42 update below). The port originally followed the released source, whose tidy_objects falls through into tidy_vars and resets the object store. But set_level calls it AFTER set_plr in start_game, so the player object was erased at every game start: no object of type Player existed, RunEnemyFrame's player scan failed on every frame, and the world froze on the level's first frame — in the demo as well as real play (v0.1.0/v0.2.0 both shipped this; the demo's frozen end-frame was misread as "the demo ran fine"). Fixed by implementing the retail ROM's tidy_objects (hand-decoded at $1664 during the MAIN.S slice): dnld_dyna + clr_obs, then ot_cnt saved, forced to $FF, g_trig_area + tobs2 run once to prime the trigger state, ot_cnt restored. Lesson: a source-vs-ROM divergence in a level-setup routine is not academic — if the source version cannot produce a running game, the ROM is the spec.
- P-12: the shell's UploadPanelTiles SWD-decompressed pan_chr, but panel2.seg is stored RAW (dnld_bits is a plain word copy of 128 tiles). The decompressor failed, nothing uploaded, and the HUD panel's cells pointed at empty tiles — the panel was invisible even once DmpPanel ran. Fixed: raw 4096-byte copy from the ROM. Lesson: check each asset's actual storage format (.seg raw vs .spk packed) instead of assuming one compressor for everything.
- P-13: the shell's game loop called MainStep (the phase-0 handler) directly instead of MainPhase (the nmi_phase dispatch). Gameplay ran, but the first death set nmi_phase=3 and nothing ever ran Resurrect — the game wedged on a static frame forever. Fixed: the loop calls MainPhase. Lesson: when a port exposes a dispatch entry point, the shell must call the dispatch, not one of its cases.
- P-14: the player-start tables (kPlrXY/kMapXY/kPixXY in game/main.cpp) were mistranscribed — the values matched neither the source's pxy/mxy/pxxy entries nor the ROM's pointer vectors (plr_xyvec $D48, map_xyvec $D84, pix_xyvec $DC0). Level 1's spawn put the player at y=736 with map_y_p=24, so off_bom_dead (ypos - map_y_p > $1A0) killed him on the first frame of every game — during the start fade-in, which left blackin+blackout flags coexisting and wedged the resurrect fade. Fixed with the ROM-verified values (source and ROM agree exactly, including the pxxy43-repeated quirk at index 10). The neighbouring direct tables (llim/tlim/rlim/blim) were checked against the ROM at the same time and are correct. The shell's FadeRouts direction logic was also aligned to fade_routs' priority chain (blackin, blackout, whitein, whiteout) instead of a flag OR. Lesson: pointer-vector tables need the dereference step verified against the ROM, not just the vector addresses.
- P-15: plane A was never streamed. Three wiring faults compounded: (1) the shell's SetScrlA built the plane from the map at the origin (BuildPlane), but the original set_scrl_a has no origin build — it decompresses the buffers and tail-jumps into unzip_scrl_a, the full streamed redraw that fills the plane at the torus addresses the scroll registers expect; the port never ran UnzipScrlA at level load (dma_scrn_a, its vblank trigger, is never set by anything). (2) w.blockBuffA was never assigned, so every edge expansion (unzip_lr_edge/unzip_tb_edge) hit its null guard and produced all-zero strips. (3) The shell's BlitEdge read the edge buffers interleaved (buf[2r], buf[2r+1]), but the original DMA (dml/dma_top) runs two sequential transfers — LR: words 0..31 down addr1, 32..63 down addr2; TB: words 0..43 along addr1, 44..87 along addr2 — matching the column/row-major buffer layouts. Net effect in v0.2.0/v0.2.1: the playfield rendered one camera offset out of step with the sprites (wall band wrapped to the bottom of the screen, characters standing in front of it instead of on the snow). Fixed: LoadLevelTables sets blockBuffA, SetScrlA calls UnzipScrlA, BlitEdge uses the sequential layouts. Lesson: when a hook stands in for a routine, check what the routine's tail does — set_scrl_a's whole point was its final jump.
