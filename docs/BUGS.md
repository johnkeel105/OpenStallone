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
- P-16: the HUD panel band stopped at 256px, with plane B's sky showing in the top-right 64px. The game's panel map is 32 cells wide (set_panel writes 4*32 words), but the window strip the hardware shows runs the full 40 cells (the strip comes from VDP reg 18 — vertical range only; reg 17 is 0, no horizontal window). Reference captures of the real game show each row's edge pattern continuing cleanly across the last 8 cells (row 0 dark grey, row 3 light grey — matching each row's own edge tile, not the next row's data and not pattern memory). Sarah 2D leaves unwritten window cells transparent, so the shell now extends each row's last written cell (col 31) across cols 32-39 at present time. Found by John's v0.2.1/v0.2.2 play-test photos ("Same"). The small sky slivers that also appeared inside the panel in those photos (cells the rotating dmp_panel writes had not filled yet) have the same root cause family — unwritten window cells are transparent in the renderer where the hardware shows the panel's blank tile.
- P-17: after a game, returning to the front end left the legal/title screens shifted and wrapped ("all messed up after intro" — John's v0.2.2 test). The shell's Present always read the game scrolls (pix_x/y, pix_xb/yb), but while the front end owns the screen the hardware scroll table is written from pix_x_copy/pix_y_copy (packed A high word, B low word): set_fluff_regs sets them to -4/-4 and the story scroller animates them. At a fresh boot the game scrolls are 0, so the screens looked right; after gameplay they held the last camera position and the fluff screens rendered offset by it. Fixed: Present uses the packed copies while fluffFlag is set. Lesson: front-end and game have separate scroll state in the original — the shell must present from the same source the hardware's scroll table would.
- P-18: the music played about 2.3x too fast (John's v0.2.2 test). The GEMS player's heartbeat was invented: it started YM2612 Timer A (value 728) and wired the timer IRQ to the Z80 — but the retail driver never programs the timer periods in any path, the 68k GEMS library never does either, and on the Genesis the YM2612's IRQ pin is not connected to the Z80 at all (Sega's own manual notes the timers "do not cause interrupts"). The Z80's only interrupt source on the machine is the VDP's vertical blank, so the driver is ticked once per frame by design; its poll loop counts interrupts in a RAM byte and the tempo logic subdivides them. As built, the timer model also suffered the YM core's swapped Timer A register halves (reg $24 is bits 9..2, reg $25 bits 1..0 — the core had them backwards), landing the tick at ~139 Hz instead of the intended ~240. Fixed: the player raises one interrupt per video frame (59.94 Hz NTSC) and the timer register mapping is corrected. The extra speed also made noise-based percussion/sfx fire far too often, which read as "static" alongside the fast music. Verified by key-on counting: note density scales with the tick rate (182 key-ons per 20 s of the title sequence at 59.94 Hz vs 519 at ~139 Hz). Lesson: an invented environment behaviour needs a hardware source — "the driver's consumption balances at this rate" proved balance, not the rate.
- P-19: Gabe was invisible — shadows rendered, his sprites were emitted every frame, but his tiles never reached the renderer. The original plr_anim (GAME.S) programs the player DMA and ends with `st.b anim_plr_flag`; v_blank tests the flag and runs dma_plr, which clears it. The port split the routine at the hook boundary: the shell's PlrAnim queued the tile DMA but nothing anywhere set w.animPlrFlag (grep found it declared, cleared in one campfire path, tested in VBlankService — never set), so VBlankService's `if (w.animPlrFlag) DmaPlr(w)` never fired and the player tile slot kept its power-on zeros (every pixel colour 0 = transparent). The attract demo masked it the same way P-09's faults were masked — the demo "ran" and hashed deterministically with an invisible player. Found by John's v0.2.3 test ("shadows but no Gabe"). Fixed: the shell's PlrAnim sets animPlrFlag when it queues a DMA and the shell's DmaPlr clears it after flushing, mirroring MAIN.S exactly. Lesson: when a routine is split across the hook boundary, its flag side-effects live on one side or the other — audit who sets every flag the other side tests.
- P-20: the anim hooks dropped the handle write. Both original anim routines end by copying the frame's (xoff, yoff) pair from the handles tables (plr_handles / nme_handles) into ob_xoff/ob_yoff — plr_anim after its flag store, nme_anim at its .skip tail (it runs even for static objects, whose DMA is skipped). The shell's PlrAnim/NmeAnim set the frame and queued the DMA but never wrote the handles (the generated kPlrHandles/kNmeHandles tables sat unused). With offsets stuck at 0: (1) Frame() anchored every character sprite ~56-64px too low — characters stood sunk into the floor band, their shadows (bob store, unaffected) floating at the true ground line; (2) the body boxes (get_x_ob/get_y_ob subtract xoff/yoff) sat the same distance too low, so strike boxes aimed at the torso passed over/under the body box and melee hits whiffed in both directions at point-blank range — fights could never end, so scroll locks never released ("can't go to next scene"). Found by John's v0.2.3 test, via box arithmetic on live probes (enemy strike y 140..156 vs player body top ~212 with yoff 0, ~148 with the correct 64). Fixed: both hooks write the handle pair for the frame (player: kPlrHandles[frame]; enemies: kNmeHandles[table][frame], the same table index as the frmdat lookup). Lesson: a hook must reproduce ALL of the original routine's writes, including the ones after the "interesting" part — the tail writes are load-bearing.
- P-21: service_scroll was never called. The routine was ported (frame.cpp) and declared, but no caller existed: in the original, nr1 (the player's object routine, NMES.S) is `bsr control; jsr service_scroll` — the scroll DECISION (scrolly/scrolly2, which the port runs as Control + ScrollTail) sets the mv_* request flags, and service_scroll consumes them (MoveRight/MoveLeft/MoveUp/MoveDown advance map_x_p/map_y_p and stream the edges) and clears the flags with one longword write. The port's MainStep ran Control + ScrollTail and stopped: the request flags latched on forever (visible in probes as rteFlg stuck at 255) and the camera never moved, so after the first arena the player walked to the screen-edge stop and could go no further. Same family as P-09/P-19: a ported routine with no caller. Fixed: MainStep calls ServiceScroll right after ScrollTail, where nr1 has it. Lesson: grep for callers of every ported per-frame routine before shipping — decision code without its consumer is indistinguishable from working code in a static scene.
- P-22: enemy colours were wrong (blue jackets instead of green). Frame() picks a character's CRAM bank from ob_pall, and in the original the spawn path sets it: TRIGGER.S's object setup reads the spawn record's t_tmp3a byte ("strip palette") into ob_pall. The port's spawn port packed tmp3a into the high byte of ob.types (which nothing reads) and cleared it from tmp3 — with a comment even noting "low = pall, cleared" — but never wrote ob.pall itself, so the array stayed at its zero-init and every frmdat-path character rendered in bank 0. The player masked it: his Frame() path hardcodes cp3. Found by John's v0.2.4 review ("all the enemies don't look correct") and a spawn probe (the level-1 kung-fu man's record carries tmp3a=3; bank 3 gives the green jacket/camo the reference captures show). Fixed: the trigger spawn writes ob.pall = dat.tmp3a before clearing it, and trig_a_nme's port writes ob.pall = 3 (its original sets ob_pall directly, NMES.S:7922 — the port had only mirrored it into types). Lesson: when a field has exactly one reader, grep for its writers before assuming the spawn path fills it — a split-brain field (written to one array, read from another) fails silently because both sides look complete.
- P-23: a dead body from the last game lay across the title screen's mountain peak after a game over (found in the v0.2.5 audit capture, on the CONTINUE title and under the legal scroll). MAIN.S wipe_sprts zeroes the whole 80-entry sprite attribute table, and set_fluff_regs calls it on every front-end entry. The shell's WipeSprts hook only cleared the renderer's transient sprite list — but Present rebuilds that list from w.sprtAttr/w.sprind every frame, so the final game frame's sprite list (a body and its shadow, recoloured by the fluff palette) was resurrected on every front-end screen. The boot title was clean only because sprind starts at zero. Fixed: the hook now zeroes w.sprind and w.sprtAttr, like the original. Lesson: a hook that clears a downstream cache but not the source state it is rebuilt from has not cleared anything — same family as P-19/P-20/P-21 (the hook must reproduce the original's full effect on the state the rest of the system reads).

- P-24: the boss face-panel tiles were never uploaded — UploadFaceTiles was a stub, so the face inset kept whatever panel tiles sat at pan_off+0x5d. Wired from the symbol table: face_data at ROM $D0F40 is 2,336 bytes of raw patterns (one tile, then six 12-tile faces at 384-byte spacing, matching DnldFace's offsets), and face_base ($FBA0) is pan_cbase + 0x5d tiles, exactly where the nnface inset names point. The hook now copies the 384 bytes to tile pan_off+0x5d. The offset parameter was also misnamed srcWordOffset; the offsets are bytes.
- P-25: the level view and HUD panel were both shifted. The shell passed pix_x/pix_x_b to Sarah 2D as sampling offsets, but the VDP subtracts the horizontal scroll value (pix_x counts down as the camera moves right), so plane A sampled its blank wrap columns at the left edge and the mountain backdrop showed through as a strip that grew as the camera moved right. The shell now negates the horizontal scrolls. SetPanel also read the panel layout one word early (panel+4 is two words in, past the $0020/$000C header), shifting the whole HUD one cell left of the original, and its tile-0 score/meter interior cells let the backdrop sky show through; it now reads from the right offset and writes the opaque blank there. The classic picture is also presented at exactly 4:3 (960x720 window, stretched) instead of square-pixel 320x224.
- P-26: Tyler's 78ae48c2 playtest round. (1) The start-of-game cutscene never played: StartGame went straight to the level setup, skipping MAIN.S's fluff 0 (radio) and fluff 1 (Gabe) story screens on the non-demo path; and the fluff frame charset upload was a no-op stub (f_chr entries are longwords, read as words), so story pictures rendered black. StartGame now runs both fluff screens and the shell uploads the frame charset like FLUFF.S (SWD unpack, DMA to VRAM 0). (2) The game was wider than the title screen: the original runs in the VDP's H32 mode — 256x224, not 320 (32-cell panel and title art, player screen bounds 18..232, chk_offscrn's 248px right edge). The classic display width is now 256, presented at exactly 4:3 (256x192 logical, letterboxed so fullscreen cannot stretch it wide), and the panel window is the full 32 cells. (3) The knife guy's thrown knife never flew: SetKnfknf set ob.types but not ob.type, and dispatch keys off ob.type, so the knife sat frozen at its spawn point. The same split-brain hit the dynamite, explosion, rock and avalanche-head spawns; all six now set ob.type. (4) Audio: the YM2612 envelope rates used a traverse-time fit that made mid/high decays up to 4x too long (hits rang), slow attacks were clamped to ~19 ms, key scaling ignored the RS value, and the mix was attenuated 4x (title peak 1350/32767). Rates now follow the chip's doubling-every-4-steps spacing anchored at 7 ms, attacks progress in fixed-point, RS scaling is applied, and the output gain is restored. The shell also keeps ~100 ms of audio queued so host pacing jitter cannot starve the device, and presents with vsync so 60 Hz motion does not judder against the display refresh.
- P-27: selectable YM2612 cores. The FM chip is now switchable at startup: ymfm (the vendored BSD-licensed ymfm OPN2 core in audio/ymfm/, by Aaron Giles) is the default, and OpenStallone's clean-room core remains available with --ym-core=cleanroom (audiotest: OS_YM_CORE=cleanroom). The ymfm adapter preserves the GEMS-facing behaviour the player was built around (instant writes, timer flags in the status byte, interrupt acceptance clearing the flags) and scales ymfm's output x1.5 to match the clean-room core's loudness, so switching cores does not change the FM/PSG balance. Title sequence check: ymfm peak 5922 / RMS 1685 vs clean-room peak 5400 / RMS 1597.
- P-28: intro cutscene sound and text. StartGame raised segasony_flg after the title routine had already cleared it (FLUFF.S:40), so the vblank GEMS dispatch stayed gated off through both story screens and fluff_m never started; the flag is now left down, matching begin's order. The message font lookup read font_c as interleaved top/bottom pairs; the original keeps the 45 top halves at font_c+4 and the bottom halves 45 words later, so the story text rendered as scrambled glyphs — FluffFontTile now reads the two rows. The windowed audio path also rebuilds its SDL device stream if a queue write fails, so a device reset no longer silences the rest of the session.
- P-29: front-end scroll sign and silent audio stall. Present's fluff branch passed the packed pix_x_copy scrolls to Sarah 2D raw while the game branch negates them (the VDP subtracts the horizontal scroll value), so the story text scrolled right instead of left and the title screen sampled the plane wrap — a duplicated mountain sliver and black bar on its left edge (Tyler: "duplication of images in the menu", "the text doesn't scroll properly"). The fluff scrolls are now negated like the game ones; measured against the longplay, the text band moves left 2px/frame and the title aligns. The windowed audio path also gains a stall watchdog: a device that stops consuming never fails a queue write, so sound stayed out for the rest of the session (Tyler: "sound still kicks out after a bit"); a queue stuck above half a second across two one-second samples is cleared/resumed, then rebuilt.
- P-30: Tyler's 36072f19 playtest round ("intro still messy", "attract demo doesn't match", "sound loops messed up, music still ends", "Gabe disappears/reappears on the ground", "punches thrown invisible", "crunchy punches"). Four root causes. (1) Palette: fade_routs writes the scaled fade_palette into pal1 on every step (32 words while frame_flg is set, else 64) and frame_palette copies pal1's low 32 words into the top half so the old fluff picture keeps its faded colours during the crossfade; the port scaled only in Present and copied 16 words, so banks 2-3 held stale title colours and picture transitions rendered duplicated/unfaded. FadeRouts now writes pal1 directly (snapshotting the source when fadePalette aliases pal1, as StartGame's fade-in does), Present uploads pal1 as-is, and CopyPal1ToPal3 copies the full 32 words. (2) Demo: PlayRecordDemo fed joy1/d_joy1 from record_ram (the create_demo recording buffer, zero-filled) instead of the demo_data ROM stream, so the attract demo played with no inputs; it also tested the Start-exit on the stream byte instead of the live pad, and never ended at record_len. All three now match MAIN.S:310-334. (3) Audio: the PSG noise divider used clock/(16*512<<rate) instead of clock/(16*32<<rate), running the noise shift 16x too slow — punch noise read as gritty crunch instead of hiss; and the P-29 stall watchdog reset its stuck count after clearing the queue, so a device that stayed stalled never reached the rebuild step and the music stayed out. (4) Flicker: the invincibility Null-bit toggle is faithful, but on a sample-and-hold display it reads as Gabe and his punches vanishing on alternate frames; Present now renders both flicker phases and averages them, restoring the CRT blur. Verified headless: fluff crossfade matches the longplay, the demo fights and advances with score rising, enemytest/romtest pass, attract hash unchanged.
- P-31: Tyler's e1ced77f playtest round ("he still does fade weird, dies, reappears weird", "sound still drops out, no better", "intro images don't come in right") plus a level-by-level check. (1) Palette: the port merged game_palette and pal1 into one buffer, but on hardware they are separate — setup_palette reloads game_palette (the fade source) while pal1 (the live CRAM buffer) keeps the faded-out black until fade_routs writes it. With them merged, Resurrect's setup flashed the full-bright scene for a frame before the fade-in's first write, and fluff picture changes could flash the same way. pal1 is now its own buffer: FadeRouts writes it, Present uploads it, and the live palette writers (colour cycling, boss/chopper palettes, fluff title cycling, frame_palette's copy) write it directly, while setup_palette writes only the fade source. Frame dumps of the death sequence now show a smooth fade-out, black hold, and fade-in with no bright frame. (2) Audio: the stream now rebuilds on SDL playback-device added/removed events and the watchdog resumes a paused device or rebuilds when the stream's device is gone — a device switch previously left the stream bound to a dead device with Puts succeeding into silence. (3) Level-by-level check: all 15 levels (0-14) forced open and compared against the longplay — every level renders its arena, panel and spawns correctly, and the boss face inset (P-24) is verified in-game at last (CHOPPER on level 13, QUALEN on level 14, face and name both present).
- P-32: Tyler's v0.3.0-test.22 round ("music still drops, audio drops", "Gabe should die just like the other guys", "he should respawn pretty similar", "sometimes you knock them out but they come back", then clarified: he does the flash on the ground too and immediately shows up back alive if it was just a knockdown). The death/respawn state machine itself is faithful (wham arc, 24-frame downed phase, DeadFin fade, Resurrect fade-in — the same shape and timing as the enemies' KO/dead anims), but the P-30 invincibility presentation ghosted Gabe with a two-phase average. Present now renders the true flicker phase, so Gabe flashes on the ground and after respawn exactly like his knocked-out enemies, and pops straight back up after a knockdown. (v0.3.0-test.23 briefly rendered him solid instead; Tyler's clarification superseded that the same night.) The audio log (--audio-log) is also on by default now, so the next dropout leaves an openstallone-audio.log next to the exe without needing the flag.
- P-33: Tyler's test.24 round ("sound still didn't start at main screen", audio log showing a healthy consuming device, "not sure the options save"). (1) Title music gate: begin raises segasony_flg (MAIN.S:50) so the vblank dispatch stays off through the logos, and the title routine clears it after the fade-in (FLUFF.S:40) — the port never raised it, so the title song dispatched on the first logo frame instead of at the main screen. BootDefaults now mirrors skipper+begin (dispatch gated, music state reset), demo ends set skip_logos like MAIN.S's .ac (attract returns go straight to the title), and the full-restart path re-gates like my_restart. The audio log also records music start/stop events and a per-second rendered RMS/peak line, so a silent run separates "driver rendered silence" from "device consumed non-silent samples". (2) Options persistence: the options page values lived only in memory and reset every launch (BootDefaults forces difficulty 0). They now save to openstallone.ini beside the exe the moment a value changes and reload at startup.
- P-34: Tyler's test.25 log photo ("when it stopped on L1"): at frame 6583 "music stop all", then rendered RMS pinned at 756 (the driver's silent DC level) with music=6 pending=6 until the level song dispatched at 7154. Root cause: the second story screen's stop-all killed fluff_m, but last_music still claimed song 6 was current, so the dispatcher's equal-check swallowed the re-request and the whole second story screen ran silent. GemsStopAll now resets last_music to -1 (nothing is playing after a stop-all), so the pending song restarts; verified headless — the second fluff stop-all is now followed immediately by "music start 6". The longplay's story music runs through both screens the same way.
- P-35: Tyler's test.25 round: "Gabe still doesn't get up properly after being knocked down" and "I would allow enter to skip menus when loading as well". (1) Getup: wham3 handed control back standing the frame the downed counter ran out, so Gabe popped from prone to standing. A knockdown (not a death) now rises through the crouch frame for a few frames with the invincibility flicker running, like the enemies' getup anims; the death path is unchanged. (2) Enter skips loading menus: the SEGA/Sony/legal holds used frame_delay2, which ignores Start; they now use a skippable hold that Start (Enter) cuts short, and the Sega palette cycle breaks on Start too. Story screens already exited on Start.

## P-36 — Gabe vanished before falling after a ladder hit (2026-11-29)

- Tyler, on test.26: "when he gets hit when climbing he
  disappears before falling". The ladder-hit path sets
  invincible = 64, and the invincibility strobe toggled the
  sprite invisible every other frame through the whole
  dangle phase (the flail anim before the fall), so Gabe
  read as gone before he dropped.
- Fix (`game/enemies.cpp`, `Control`): while `ladderFall`
  is -1 (the dangle), the sprite is held solid instead of
  strobing; the invincibility timer still runs, and the
  normal strobe resumes once the fall commits. Verified
  with the Control probe: Null stays clear through the
  dangle frames. enemytest ALL PASS, romtest ok.

## P-37 — boss face showed in the panel corner when it should not (2026-11-29)

- Tyler, on test.26: "the boss shows up in the corner art
  but shouldn't". Root cause is a 68k translation slip:
  `new_nme_pan` is three-state (1 = draw boss, -1 = wipe,
  0 = null; CLIFHANG.S:1133), and both the level setup
  (MAIN.S:529) and `boss_clr` (NMES.S:246) set it with
  `st.b`, which writes 0xFF = -1 = wipe. The port set
  `nmePanState = 1` in both places, so every level start
  (and every boss clear) drew the boss face + name into
  the panel corner.
- Fix: `LevelSetup` (game/main.cpp) and `BossClr`
  (game/enemies.cpp) now set `nmePanState = -1`. Boss
  spawns still set 1 with their `nmeNumber`, so real boss
  fights keep their face. Verified in a demo capture:
  level-1 panel corner is blank. enemytest ALL PASS,
  romtest ok.

## P-38 — source audit round (2026-11-29)

Tyler asked for a hunt for more scripting/translation errors
against the Shrigley source. Three audit slices (68k
semantics, enemy/boss routines, flow/panel/triggers) were
verified line-by-line against the original instructions;
confirmed mismatches fixed:

- Campfire target side inverted (which_side polarity).
- Boss music bypassed the dispatcher (PlayMusic direct);
  boss spawns now set music_number like the music macro,
  so last_music stays truthful across deaths.
- SFX bypassed the original three-slot set_sfx queue;
  all game SFX now queue and drain at vblank.
- Gun "shot" panel readout never printed (PrntAmmoc stub).
- frame_delay ran one frame short and ignored early Start.
- Boss panel meter tail drew stale energy instead of empty.
- Walk-cycle state (walk_del/walk_dex/run_dex) survived
  tidy_vars.
- Pause text missed its trailing glyph cell.
- Chopper generate list used boxer/campfire type ids
  (27/25) instead of judo/strongman (28/26).
- Hit-value family: ndt_N equates are -(N+3); the port had
  passed -N for explosion, rock, avalanche head, strongman
  dive/charge, Qualen jump slash, Travers jump kick, and
  the knifeman-2 jump kick (whose dbox was also scrambled).
- Chopper homing arrival test inverted (homecdir/homefdir).
- Travers uzi bullet speed bit set in the wrong stat2 byte.
- Dumb Travers bypassed the ladder stand gate.
- Knifeman-1/rockman throw setups and the rock setup now
  fall through same-frame like the original.
- Animater an_nend left new_nme_frm set (kung-fu backflip
  exited a frame late).
- Knifeman-2 stand: facing/detection now always run, the
  spurious rockfall check is gone, unmatched AI joy does
  nothing like the original.
- Bat speed adjust applied in the wrong x region.
- Avalanche catch-up loop condition inverted (bpl exit).
- Knife slash damage 8 instead of 10.
- CByte printed leading zeros the original suppresses.

Deferred: dynamite z-speed reads past its 16-byte table in
the original for large separations (garbage code bytes);
the port clamps to the table end instead.

Verified clean in the audit: all anim/delay tables,
frmdat tables, score table, trigger walk, fades, panel
rotation, continue/credits flow, st.b flag targets, and
the signed-branch categories outside the avalanche loop.

## P-39 — second source audit round (2026-11-29)

A second audit pass over player/detection, rendering/panel,
level/trigger/camera, and audio/data confirmed 22 further
mismatches; fixed:

- Full-stop tests used rhlf/lhlf attributes where the
  original tests thlf_stopur/thlf_stopul.
- Obstacle trip wrote slot 9's XHit inverted; set_plr_wham
  leaves d1 = plr, so the player's XHit is written iff
  XFlip.
- Plr2NmeBody's slot-15 stat mask had no original
  counterpart (get_plr_bodyxy re-aims d1 at the player);
  its z-band fallthrough into stopplrup was missing.
- Sprite-sprite collision loops ran ascending; the
  original scans slots 15 -> 0 in all four routines.
  Prj2NmeHit returned after the first projectile hit
  instead of continuing the outer loop.
- MakeJump never applied the same-call jump step
  (make_jump falls into jump); teeter/fall entries also
  skipped the scrolly2 decision, now tail 3.
- StandardInput lacked the latched ava_flg2 forced right
  walk.
- CByte: P-38 overcorrected. .5's blank write and branch
  are commented out, so a zero digit falls into .prn and
  writes once skip is exhausted (ammo 05, last life 0).
- ColCycle dir-0 rotation ran forward; the original's
  .backward saves first and shifts left. TstCycles used
  >= where the original's bgt is strict.
- Present ignored fx4's packed B scroll: ServScrlAbX now
  always stores pix_x_copy, the game branch scrolls from
  the packed copies, and Fx5 packs its quotient.
- Trigger walk ran off the end of the list: both loaders
  dropped the pal/typ == -1 terminator the walk ends on.
  Resurrect's TrigAll is now the original trig_all shape
  (ot_cnt $FF, g_trig_area, lock-bypassing tobs2) with
  the checkpoint cursor reset after it.
- Player control ran after all enemies; nr1 now runs
  Control + ScrollTail + ServiceScroll at the player
  slot inside RunEnemyFrame.
- Beating the final level fell into LevelSetup(15); the
  ending now returns FullRestart after credits.
- Map buffers were exact-size; mapA is padded to the
  original's 39,424 cleared bytes so edge/detect reads
  past the map return 0.
- Paused frames skipped fade/cycle processing; the
  dma_delay path now runs them.
- Spin-kick stop bypassed the deferred stop_sfx1 slot.
- Attract-demo start reset music state and restarted the
  title song; the demo path now leaves it playing.

## P-40 — third source audit sweep (2026-11-29)

A third sweep, including a regression audit of P-38/P-39,
confirmed 15 further mismatches; fixed:

- P-39's paused fades were wrong: the dma_delay path
  branches past fade_routs/cycles, so pause freezes them
  (P-39 block removed).
- Travers bullet speed byte: the original writes slot 0's
  stat2 hi byte (original bug), not the bullet's; the
  port now reproduces the slot-0 write and Travers
  bullets keep their faster x-speed.
- Level Select always started at level 0 (StartGame reset
  cheat_levnum after the menu set it).
- Credits scroll stopped at entry 65 of 131.
- Options page-2 FULL toggle was unreachable (page-1
  difficulty handler had no page gate).
- Demo exits: Start exit now zeroes demo_dex, exhaustion
  increments unmasked and full-restarts after the fourth
  demo with logos restored; both exits wait out the fade.
  FullRestart clears demoMode/demoDex (my_restart clears
  work RAM).
- Continue accept tested the live pad; frame_delay tests
  joy1, unrefreshed in demo mode.
- Level Select name left a stale tail; five-second holds
  ran one frame short (dbra); title/level menus applied
  both directions same-frame.
- StopSong dropped negative ids; stdwrite emits the low
  byte.
- Rockfall dispatch was dead (kActorRout[40] nullptr):
  rockfalls never moved or collided. enemytest now
  asserts movement and hit value.
- Get1stFrm framed the caller instead of the new object
  at three spawn sites.
- nrndnum byte reads used the low byte; 68k byte access
  reads the high byte.

## P-41 — fourth source audit sweep (2026-11-29)

Ten further confirmed mismatches; fixed:

- Demo exits hung: P-40's WaitFade only pumps frames and
  the vblank fluff path never steps the fade in game
  context. Demo exits now loop wait_frm + fade_routs like
  the original .fl/.aac.
- Player death through plr_hurt ran mod_feet; dead_fin
  returns N clear, so control takes scrolly2.
- Sound-off audio top-up advanced GEMS ~7x too fast;
  top-up now applies only when samples will be queued.
- Fluff palette fades/cycles presented one frame early;
  pal1 is snapshotted at the vblank CRAM blit point.
- Pack paths: detect table padded to ROM-loader size;
  stored spawn terminators stripped so later spawns are
  not stranded; oversized pack maps get the cleared
  margin; ROM-sized packs keep the ROM scroll limits.
- Options ini read/write paths could diverge; one
  resolved path now serves both.
- Dynamite spawn wrote the z-speed block on the chopper
  path, where the source skips .s1.

## P-42 — sound audit sweep (2026-11-29)

21 confirmed mismatches; the dispatch slice was clean.
Music-stop hunt found two code-proven permanent-silence
mechanisms in the shell audio path (real-device only):

- Failed stream (re)open silenced the session forever:
  open-first/swap-on-success, once-a-second retry, and
  SDL_GetError logging added.
- The stall watchdog disabled itself after its own
  rebuild against a still-stalled device; watchdog state
  now resets on every rebuild.
- Device-event reopen dropped (SDL migrates default
  streams itself); events are logged instead.
- Audio log: reopen outcomes, initial-open failure,
  per-second rendered/queued/discarded counters, state
  sampled after Put, SFX ids logged; log now lives
  beside the executable.
- Z80 instruction overshoot carried as debt (was 4-8%
  fast); tick and loop pacing at NTSC 59.9227 Hz;
  queue target ~30 ms (was ~100 ms latency).
- DC-blocking high-pass on the mix (idle now reads
  rms=0, was the +756 DAC offset); ymfm gain soft-kneed.
- PSG: 16-bit LFSR, phase floor wrap, 4x oversampling.
- GEMS driver copy is drvLen+1 (dbra).
- Clean-room YM core: fractional EG increments, KSR/
  keycode/release-rate formulas, SL15=992, algorithm 2
  routing, 8x modulation depth, LFO rates + PM via
  increment scaling + triangle AMS, keycode detune
  table. Remaining clean-room limits: SSG-EG cycle
  semantics and CSM keying not fully modeled.

## P-43 — sound dies in game, ~a minute into level 1 (2026-11-30)

John's report: music and all effects stop once into the
game, about a minute into the first level; the game plays
on. Reproduced headlessly with the repo's own audio code
plus an instruction trace, no shell or SDL involved:

- Song 1 (level 1 music) alone plays indefinitely. One
  start of sequence 47 — woodbreak_s, the crate/wood
  break effect — wedges the GEMS driver within a second,
  alone or over music, on both YM cores. In level 1 the
  first broken crate is roughly a minute in.
- Mechanism, from the trace: the driver's DAC chunk
  refill (at 0x0261-0x0283 in driver RAM) computes a
  copy length of 0 and still executes its LDIR. BC=0
  copies 65,536 bytes: the sweep writes through RAM
  (mirrored), the YM ports and the bank register, over
  the driver's own code, data and stack. Execution then
  runs away through the ROM bank window and stops on a
  HALT byte inside sample data — PC in data, interrupts
  disabled, the heartbeat tick latched forever. Nothing
  can revive it; later start/stop commands queue into a
  dead FIFO. Music and effects die together, permanently,
  exactly as reported.
- Why the length computes to 0 in the port but not on
  hardware is NOT isolated: the driver is the retail
  binary, so an emulation-fidelity gap remains somewhere
  in the sample-start path (the refill's branch is gated
  by a channel flag byte that is never written during
  the sequence's run here). Recorded as an open question,
  not guessed at.

Fix (this round): GemsPlayer watches for the dead state
itself — half a second of rendered audio with no sign
of driver life (heartbeat tick unaccepted, Z80 halted
with interrupts disabled, or execution in the ROM bank
window; a live driver shows none of these for more
than a sample or two). On detection it reloads the
driver and restarts the current music
(tracked via the new StartMusic; StopSong/StopAll clear
it). A woodbreak now costs a glitch and a music restart
instead of the session's sound, and any other sequence
that ever reaches the same state is covered too. The
per-second audio log line gains wedge=<count> so a
recovery is visible in openstallone-audio.log. Verified
headlessly: song 1 + sequence 47 recovers and keeps
playing, repeated 47s recover repeatedly, and healthy
playback is bit-identical (audiotest hashes unchanged).
FOLLOW-UP (marked for a fix): the watchdog above is a
mitigation, not the root-cause fix. The zero-length
refill still needs its emulation cause found and fixed;
tracked as issue #2 ("Root-cause fix still needed: GEMS
DAC chunk refill computes copy length 0").

P-44 — OpenAL playback backend option, default on
(2026-12-02). At John's direction the shell's audio output
is now selectable: --audio-backend=openal|sdl (also
"--audio-backend openal"). OpenAL Soft is the default when
the build has it (app/CMakeLists: OPENSTALLONE_OPENAL,
system/package install else vendored openal-soft 1.24.3;
skipped under the Vita toolchain); the SDL stream remains
available and is the automatic fallback — an OpenAL start
failure logs and falls back instead of silencing the
session, and a build without OpenAL warns and uses SDL.
The GEMS player is untouched: both backends consume the
same rendered stream, the per-frame top-up and the
render/state log lines are backend-neutral (the state
line reports backend=openal with queue/playing), and the
P-43 wedge watchdog is unaffected — OpenAL is a playback
layer and cannot fix the driver-internal wedge (issue
#2). Motivation: the P-28..P-42 dropout rounds were
shell/SDL device-layer failures; OpenAL Soft is the
output stack RAT-Engine already runs. Verified here:
the backend class (app/openal_out.h) compiles warning-
free and streams against the system OpenAL Soft library
headlessly; the full app build and an on-device listen
are John's PC gate.
## P-45 — avalanche backdrop (2026-11-29)

Tyler reported the avalanche looked see-through on
test.33. UploadAvalancheBg was a no-op: set_avalanche
blits char12ba to the scroll-B charset and prints the
avalanche blocks/map (map12ba, 510 of 512 blocks
nonzero) over plane B, but the port left the level
background in place. Implemented for real.

## P-46 — fifth source audit sweep (2026-11-29)

Six confirmed mismatches; fixed:

- P-45's avalanche charset span was half the blit
  (blit_vr length is words): tiles 128-159 now upload.
- xtra_cnt survived full restarts, so earned extra
  lives stayed consumed across games in one process.
- Enemy sprite DMA now models the original's per-id
  slots: last writer wins per slot, only slots 0-4
  execute (id-5 explosions render stale tiles, as on
  hardware).
- Kynette's spawn palette copy goes to game_palette,
  not live CRAM; the live write stays on the chopper
  landing path.
- H32 sprite limits enabled (256 sprite px/line).
- GEMS driver copy guard rejects drvLen >= 0x2000 and
  checks the ROM bound.
- Sound hardening from the sweep's unproven list:
  persistent audio-log handle, ~50 ms queue cushion,
  watchdog rebuilds against partially-stalled devices,
  Put-failure reopen throttled to once a second.

## P-47 — sixth source audit sweep (2026-11-29)

Seven confirmed mismatches; fixed:

- kAvalanchAi was truncated to 72 of the avalanche
  speed script's 162 bytes (the generator stopped at a
  commented label line), so the avalanche's second half
  read past the table. Generator parser fixed; table
  regenerated in full.
- chop_landed/chop_nme/plr_has_died/kynette_flg leaked
  across full restarts into the next game (ladder
  mounting stayed gated after a chopper-level game
  over). Reset at the my_restart sites only.
- jud_over_del was one byte short of its frame count;
  the original reads the ROM alignment pad (0). Delay
  tables now pad to frame count with 0.
- last_rcol is cleared by tidy_vars and defaults to 0.
- Sarah 2D sprite pixel budget now clips the crossing
  sprite at the budget instead of dropping it whole
  (Daybreak sarah2d_renderer).
- YM timer flags are no longer cleared on Z80 vblank
  IRQ accept; the GEMS driver resets them itself via
  reg $27, as on hardware (DAC pacing jitter).
- Game-mode H-scroll is per-line with lines 0-31 of
  plane B frozen, matching the vblank DMA that writes
  only lines 32-223 of the scroll table.

## P-48 — seventh source audit sweep (2026-11-30)

Ten confirmed mismatches; fixed:

- Editor campfires used type 24 (avalanche head) with a
  zeroed dat; now type 25 with the t_campfire dat, and
  the spawn type names 24-28/48-51 corrected.
- A truncated .oslevel pack polluted the ROM fallback
  (ROM art + pack spawns + zeroed collision); the pack
  now parses into a temporary and commits only on full
  success, the spawn-count check is 64-bit, and OSE
  SavePack checks its writes.
- Editor collision mode is gated to plane A.
- kAvalanchAi extended to 256 ROM bytes so the
  unbounded speed-script index reads defined bytes.
- Options DIFF Right no longer resets the attract
  timer (original .right does not).
- Clean-room YM core: Timer A/B periods corrected
  (DAC samples were ~33% sharp), ch3 special-mode
  operator frequencies unrotated, EG rate 0 no longer
  progresses under key scaling, AMS triangle fixed.
  (Correction to P-18's rationale: the retail driver
  does program Timer A, for DAC pacing.)
- NmeAnimater no longer reads a delay byte at the
  terminator index; spawncheck boss numbering fixed.

## P-49 — GEMS wedge root cause: Z80 SBC/ADC Z flag (2026-12-04)

Tyler's v1.01 report: music no longer stops, but slows
when a rifleman shoots in level 1. Probe: song 1 plus
sequence 63 (gun_d_s) wedged the driver on every shot
(9 watchdog recoveries in 20 s; song alone 0) — each
recovery restarts the music, heard as slowing. Traced
to the DAC refill: at the final chunk the handler's
SBC HL,BC (remaining 0x0100 - 0x80 = 0x0080) took the
JR Z final-chunk path with L=0x80, producing copy
length 0. Cause: our Z80 Adc16/Sbc16 built flags from
Sz53(high byte), which sets Z when the high byte is 0
regardless of the low byte; the 16-bit Z must come
from the full result. Fixed by masking Z out of the
Sz53 result in both. This was issue #2's emulation
gap (sequence 47 wedged the same way). Verified:
song 1 + sequence 63 and song 1 + sequence 47 both
run 20 s with zero wedge recoveries; enemytest ALL
PASS, romtest ok, audiotest NON-SILENT, 20,000-frame
headless demo exit 0. The P-43 watchdog stays as a
safety net.

## P-50 — v1.03 tuning and hit-lockout fixes (2026-12-04)

Tyler's v1.01/v1.02 reports and tuning calls:

- Defaults: Story difficulty and skipped boot logos are
  now the fresh-install defaults (a saved
  openstallone.ini still wins). Story deaths no longer
  spend a life, so Story never reaches game over by
  deaths. Bullets do 16 damage (32 on Story); the
  thrown knife keeps the shipped 8.
- Gabe's shadow flicker now offsets relative to the
  object instead of forcing the x low bit. The shipped
  absolute-parity flicker blurs the dithered shadow
  standing still but cancels at the 1px/frame walk
  speed, leaving a moving checkerboard; the relative
  offset keeps the flicker-blur while characters move
  (Tyler, 2026-12-04). Probe: at 1px/frame the shadow
  offset alternates 0/1 every frame.
- The title screen sits at scroll 0 instead of the
  front-end -4/-4 shift, so the 32-cell title art fills
  the width and the right-edge black strip is gone.
- Level Select now offers the seven main levels only
  (Tyler, 2026-12-04), starting at each main level's
  first segment with its intro (the first main level
  keeps its two story screens), matching the campfire
  arrival route. Mid-segment starts such as 1-2/1-3 are
  no longer offered. The pick path also hardens pack
  dims and ROM pointer bounds; sanitizer runs on the
  retail ROM with no packs pick cleanly.
- Cutscene pictures no longer repeat: the fluff picture
  loader alternates its two word stores, so loading a
  new picture cannot overwrite the saved old picture
  that frame_print_old re-stamps during the crossfade.
- The machine-gun man must step fully on-screen before
  firing: the Uzi AI range band can sit past the
  playfield edge, so he walks in first instead of
  shooting from off-screen. This is a deliberate
  deviation from the shipped AI, at Tyler's request.
- Enemy sprite DMA now follows the sprite family the
  *_anim routine selected (nme_handles), not only the
  declared type, so hybrid families such as the
  strongman upload the table their current frames use.
- Hit lockout bug: nme_hitdn is a byte field, but both
  hit paths wrote it as a word, leaving the byte at 0
  and clearing the Hit bit next frame. A second hit
  could interrupt a KO arc while ypos was above feet,
  leaving the body floating above its shadow (Tyler's
  knife-guy report), and hit reactions restarted
  mid-animation. Both writes are byte writes now.
  Verified by probe: a landed projectile and a landed
  boss jab both leave HitDn at 0x40 with Hit set, a
  second projectile during the lockout does no damage,
  and the Knifeman2 KO arc finishes with ypos == feet.
  The Strongman damage path itself probes clean: jabs
  land in his stand window; charge invulnerability,
  block, halved boss damage, and the 7-cell meter are
  shipped behaviour.

- Escape backs out one menu level instead of closing
  the game (Tyler, 2026-12-04): in the front-end it
  presses B (Options page 2 -> page 1 -> title, Level
  Select -> title); during play it returns to the title
  menu. The window close button still quits.
- Options labels use the full words DIFFICULTY, SOUND,
  FULLSCREEN and LOGOS (Tyler, 2026-12-04). The title
  font carries only glyphs 0-39 (letters, digits, . * + ,)
  — verified against the title chr — so labels carry no
  colon or dash punctuation; the garbled dash tile in
  the old segment Level Select is gone with the segment
  display itself.

Verified locally: enemytest ALL PASS, romtest ok,
spawncheck OK (every boss and lock triggers),
audiotest NON-SILENT. Tyler's box checks still owed:
fresh defaults, Story deaths, bullet damage, moving
shadow blur, title width, Level Select starts and
intros, cutscene picture crossfades, Uzi stepping out,
Strongman stand-window hits, the knife guy and first
punching guy landing on their shadows after a KO,
Escape backing out of menus and out of play, and the
options labels.

## P-51 — Story panel hides the lives readout (2026-12-04)

Story mode has unlimited lives, so the panel no longer
shows the X<digit> lives readout beside GABE (Tyler,
2026-12-04): d_lives blanks the layout's X cell and the
digit cell on Story when no gun is held. The ammo count
still replaces the readout while a gun is held, and
Normal/Easy keep the shipped lives display. Verified in
a headless demo capture: the panel reads GABE with no
X6. Tyler's box check still owed.

## P-52 — Avalanche head stays lethal on Easy/Story (2026-12-04)

Tyler reported a white screen in the avalanche level:
the avalanche kept going because Gabe was not dead.
The avalanche head's damage is 57 in the original —
max health (56) + 1, so contact kills outright and
the death fade ends the run. The port's Easy/Story
health tiers (112/168) let Gabe survive the hit, get
up under the wall, and pace it with the camera, so
the wall covered the screen and kept moving. The
head hit (ndt_15) is lethal again at every
difficulty; ordinary level-2 damage is unchanged.
Probe: a Story-health (168) head hit kills, a normal
6-damage hit does not. The avalanche's own stop
(avaPos >= 0xc0, edge past the screen's right side)
was already in place. Tyler's box check: let the
avalanche catch Gabe on Story — he should die and
the level restart instead of the white screen
persisting. The left-side pixel gap Tyler reported
the same day is not reproduced locally yet; camera,
streaming and avalanche scroll all match the
original, and captures show the wall filling the
left edge.

## P-53 — Avalanche runs slower on Easy/Story (2026-12-04)

Tyler's tuning call: the avalanche should move
slower on Easy and Story. Measured original pace:
each AvaMove advances the wall 1–2 px (alternating,
1.5 px average), and the speed script runs 0.5
(spd 1), 0.75 (spd 2), 1.5 (spd 3), 3 (spd 4) or
4.5 (spd 5) px/frame against Gabe's 1 px/frame
forced run. The script pace is now scaled to 3/4
on Easy and 1/2 on Story through a fractional
accumulator; Normal keeps the original dispatch,
and the catch-up loop still keeps the wall from
falling behind the camera anchor. Probe (camera at
1 px/frame): Normal reaches its stop (avaPos 192)
at frame 223, Easy at frame 334, Story is still
chasing at frame 600 with avaPos 78. Tyler's box
check: the Story avalanche should feel clearly
slower and give more room.

## P-54 — Character shadows back to the native flicker (2026-12-04)

Tyler judged the v1.03 relative-offset shadow
flicker "isn't right for characters" and called for
the native way. ShadControl again matches the
shipped shad_control: b_tmp1's low byte toggles
(eor.b #1) and b_xpos's low bit is forced to it
(and.w #$fffe / or.w #1). Probe: standing shadow x
alternates 193/192; moving at 1px/frame it advances
steadily, so the dithered shadow blurs at rest and
holds its checkerboard in motion, as shipped.

## P-55 — v1.07 tuning and bug-pass fixes (2026-12-04)

Tyler's post-v1.06 stack, all his calls:

- Enhanced Shadows option (default on): Sframe
  draws both native flicker phases in one frame, so
  shadows sit steady on a flat panel instead of
  twitching at 30 Hz; off restores the single native
  phase. Persisted as shadow_blend in
  openstallone.ini. Bug pass fix: the second phase
  redraws with the sprite tile counter restored
  (Dobbs advances it), so both phases use the same
  tiles.
- Spacebar is a second jump (C) button, appended
  after control loading so an older ini still gets
  it; the next settings save writes it in.
- Uzi magazine: 8 bursts (32 rounds at 4 per burst)
  instead of the shipped 12.
- Boss health bars start full red at face load
  (all six bosses seed nmeEnergy from the boss's
  energy); the original zeroes the bar until the
  first hit. Regular-enemy meter behavior is
  unchanged.
- Regular enemy bar outline matches the boss bar:
  the panel layout and wipe border cells use the
  boss border tiles (400e/401a/4015/4016), giving
  the black 1px outline Travers' bar has instead
  of the layout's grey right edge.
- Story knife throw does double damage to regular
  enemies (8 -> 16); slash stays 10 and bosses
  keep the shipped values. Story is Tyler's
  improvement sandbox; Normal stays the original
  game.
- Settings load is section-aware: the [controls]
  "fullscreen = F" line no longer resets the
  fullscreen option to off on load.

Verified locally: enemytest ALL PASS, romtest ok,
spawncheck OK, audiotest NON-SILENT, 20,000-frame
demo exit 0, boss-panel captures (full bar, black
outline). Tyler's box checks: Enhanced Shadows on
(steady) and off (native flicker), Spacebar jumps,
gun pickup shows 8 bursts, boss bars start full
red, regular enemy outline black, Story knife
throw kills faster, fullscreen option persists.

## P-56 — Enemy bar left black vertical; app icon (2026-12-04)

Tyler's v1.07 HUD follow-up, narrowed to the one
change he called for: the regular enemy meter's
left border uses 4012 (layout and wipe block), so
the enemy bar carries the black vertical on its
left side that Gabe's bar and the boss bar have.
No other panel cells changed from v1.07. Capture
confirms black at x191 (enemy) matching x95
(Gabe). Tyler's box check: regular enemy bars
show the black left vertical.

The Windows build also carries an app icon (Gabe's
panel portrait, Tyler's call): app/openstallone.ico
wired through app/openstallone.rc under WIN32.

Shadows: Tyler judged the v1.07 Enhanced Shadows
solid black blobs (both flicker phases drawn
opaque filled the dither checkerboard). The
original pixelated native flicker is the default
again (shadow_blend=0); Enhanced Shadows stays as
an option, now holding one phase steady instead
of drawing both.

## P-57 — Enemy bar left two-shade lines; icon fill (2026-12-04)

Tyler's v1.08 box follow-up: left of the enemy
bar a vertical grey in two shades — 4012's
lighter column, plus the 401a corner's light
column below it. The enemy meter's left border
now uses 400d (uniform grey into the black
vertical) and its bottom-left corner 4014, in
both the layout and the wipe block. Capture
shows uniform grey at x184 with the black
vertical at x191; Tyler approved the
before/after image. Box check: no two-shade
vertical left of regular enemy bars.

The Gabe app icon's left/right border is filled
with a dark background (Tyler approved the
fill; a brighter mountain fill was rejected).

## P-58 — Widescreen tile junk, climb edge, avalanche seam (2026-12-05)

The 400px view shows 144px more of a nametable that
was filled for a 256px window. Four symptoms, one
family:

- Level 7 (levnum 14, the Qualen arena, 272px map).
  Side bands were painted by rewriting nametable
  cells, including the cell that straddles the view
  edge, so the arena's own tiles were replaced and
  the next map row (streamed just off the classic
  window) read as a tiled strip. The scroll shift
  that centers the classic 256px picture is kept.
  The bands are now cleared in the framebuffer,
  below the HUD, after the planes have been drawn.
  Nametable cells are not touched.
- The Climb (levnum 11) and the other short maps.
  The wide right limit was `mapWidth - 400`. The
  sampler starts at mapXP+16, so the view actually
  ends at mapXP+416 and the last 16px was the next
  map row. The climb also *starts* on the classic
  right limit (mapXP 112), past that wide limit, and
  nothing pinned the camera until the player walked
  right. Limit is `mapWidth - 416`, and level setup
  pins before the first stream. Columns past the
  row, and cells the stream never writes, use tile
  2047 (kept empty). Name word 0 is the charset's
  first pattern, which is what the junk strip was.
- Level 1 avalanche (levnum 2, once the wall is up,
  bFxNum 3). Plane B is the 512px snow map from
  map12ba, authored for a 256px window. The extra
  144px is a different slice of that map, so snow
  chunks sit past the wall and the heads no longer
  meet it. That strip is composited from a plane-B-
  transparent render; the classic 256px keeps the
  snow. Sprites stay.
- Any wide level. Sprite x was masked to 9 bits
  except on WideStream levels, so a sprite past
  x=511 (screen 383) wrapped to the left edge.
  The mask is off whenever widescreen is on.
  Narrow maps other than Qualen center with the
  same +16 bias the sampler uses, or the centered
  window hangs 16px off the map. Their side bands
  mirror a sprite-free render of the planes, so a
  character on the edge is not duplicated.

Tyler should check, widescreen on: Qualen arena
centered with black sides and the tiles inside the
256px picture unchanged; the climb with no column
of junk on the right, Gabe still on screen; the
level-1 avalanche with the snow wall and its heads
together and no extra snow chunks in the new right
strip; a long level's right edge still framing the
same map pixel as classic.

## Known widescreen issue: chopper climb flipped edge art

On the chopper climb (levnum 13) the wide side margins
mirror the backdrop, and the flipped art reads poorly
(Tyler, 2026-12-05, vita test 14). Fixing it properly
means rebuilding that edge art or blacking the margins
out; noted as a known widescreen bug for now. The
climb edge, avalanche, and Qualen fixes in test 14 are
box-verified good.
