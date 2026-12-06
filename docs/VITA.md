# Vita port plan (Tyler, 2026-12-04)

Target: PS Vita, 960x544. Widescreen testing happens
here. The PC widescreen toggle crashed on first box
test (2026-12-04): Sarah 2D's SetDisplayWidth changed
the width without resizing the frame buffer, so Render
wrote past the old allocation. Fixed in Sarah 2D
(frame buffer resized on width change) plus a
create-first texture swap in Present; verified locally
(dummy-driver run with widescreen=1 survives, wide demo
capture renders 400x224 gameplay). Box retest owed.
Wide mode now pushes the panel window out to the full
50 cells, widens the spawn/despawn window by 144px so
enemies become visible at the new edge (scroll-lock
entries keep the original bound, so the camera still
pauses at ambush points), drops the 9-bit sprite-x
mask that wrapped wide-edge sprites, and pulls the
camera right limit back by 144px so level ends frame
the same. The streamed 64-cell plane already covers
the 400px view, so whole-level rendering is not
needed for tiles; the spawn window was the gap.

## Shape

- Sarah 2D renders to a CPU framebuffer; the port is
  plumbing: present the framebuffer at 960x544 on
  Sony's sceGxm (through vitaGL, Tyler 2026-12-05),
  map Vita buttons with sceCtrl, load the ROM from
  ux0:data/openstallone/, SDL audio.
- Display: wide mode (400x224) scaled to fill height
  is the default look; integer 2x (800x448) as the
  crisp option.
- Toolchain: VitaSDK 2026.08 at ~/workspace/vitasdk.
- Fremont precedent: Daybreak canvas/texture targets
  run on real Vita hardware; SDL3-on-Vita maturity is
  the open question for the app shell.

## Steps

1. Build spike DONE 2026-12-05: game+audio+Sarah 2D
   compile for Vita, sceGxm/vitaGL present path and
   sceCtrl input wired, VPK packages (title OSST00001).
   Hardware boot test owed.
2. Input mapping (Fremont joyIndex precedent).
3. ROM/ini paths on ux0; VPK packaging (indexed PNG
   artwork rule).
4. Widescreen fill vs integer toggle, box test.

## vita-perf (2026-12-05, from VPK test 6)

Test 6 booted to the menus on hardware but the frame rate
was junk and the sound played slow. Causes and fixes:

1. **No optimisation at all.** The VitaSDK toolchain sets no
   CMAKE_BUILD_TYPE, so the Vita build compiled with no -O
   flag (-O0). The released test 6 eboot.bin is 1,630,519
   bytes; a no-build-type rebuild of the same commit is
   1,630,440 bytes and a Release (-O3) rebuild is 1,647,380.
   The root CMakeLists now defaults Vita builds to Release
   and adds -mcpu=cortex-a9 tuning (NEON and hard float are
   the toolchain defaults).
2. **Per-pixel Sarah 2D renderer.** Render() sampled plane B,
   plane A/window and every line sprite for each pixel, with
   modulo wraps and colour expansion per sample. Daybreak
   branch vita-perf (5ea61ec) replaces it with a scanline
   compositor; fuzzed byte-identical against the old one,
   about 3x faster. Build against that daybreak-sdl branch.
3. **CPU scaling into the display.** Tests 5-6 cleared a
   2 MB buffer and nearest-scaled every pixel to 960x544 on
   the CPU each frame. Presentation is now SDL3's native
   "VITA gxm" renderer (Vita Tower policy: hint forced
   before the window, no SDL_WINDOW_OPENGL, no vitaGL, no
   runtime shaders, fail visibly if the driver is missing).
   One 400x224 texture upload per frame; the GPU scales.
4. **Default clocks.** The app now sets ARM 444, bus 222,
   GPU 222, crossbar 166 MHz at startup.
5. **Vsync plus deadline sleep.** With a vsynced present,
   the 59.92 Hz deadline sleep would release just after a
   vblank and cost a whole extra one. The Vita paces on
   vsync alone (the sleep remains the fallback when vsync
   is unavailable).
6. **Sound.** The YM2612/Z80 emulation is sample-driven and
   runs on the main thread, so a slow frame loop starved
   it; the fixes above are the sound fix. The audio queue
   target is ~75 ms on Vita (was 50 ms), the per-sample
   audio-log RMS pass is off by default on Vita, and wide
   mode no longer mallocs full-frame buffers every frame.

`ux0:data/openstallone/perf.log` gets one line a second:
fps, ms per frame for game logic, vblank service, Sarah 2D,
upload+present, audio render, the whole pump, the worst
frame, and the minimum audio queue / underrun count.

Vita3K note: SDL3's audio thread faults in Vita3K (heap
errors on the audio thread) even in an audio-only test with
no resampling, so emulator runs of any SDL3-audio build stop
there; hardware is the real test.

## vita-perf 8 (2026-12-05): sound on its own core

Test 7's perf.log: the main thread spent 12-24 ms of every
frame rendering sound (about 11.5 us per output sample,
~60% of a 444 MHz core), so fps sat at 50 in menus and 28-44
in game. The emulation is unchanged: ymfm YM2612 (BSD-3,
not a cycle-accurate core), the project's clean-room Z80
running the ROM's GEMS driver, and the clean-room PSG.

- The whole GemsPlayer runs on a dedicated thread pinned to
  core 1 (`os_audio`); the game thread is pinned to core 0.
  Game-side driver commands (start/stop song, pause/resume,
  stop all) go through a lock-free single-producer ring and
  are written into the driver FIFO by the worker before
  each 256-sample chunk. The worker keeps ~45 ms queued on
  the SDL stream. Tempo is sample-driven, so the sound is
  identical; a command lands at most one chunk (~5 ms)
  away from where the old per-frame slice put it.
- Z80 fast RAM window: opcode/data/stack traffic below
  0x4000 skips the std::function hooks. Bit-identical
  output (same hash on a synthetic driver), ~10% less
  audio CPU on the host.
- perf.log adds `audthread core=, ms/60th=, load=` (time
  the worker spends per 1/60 s of audio, and % of its core),
  `rendered=`, `putfail=`, `ringfull=`; the queue min and
  underruns come from the worker.
- The segment-padding array is now `used` with external
  linkage; at -O3 it was being discarded and vita-elf-create
  crashed once new imports were added.

No faster/less accurate YM core was added. If the worker
still cannot keep up (load near 100%, underruns climbing),
an optional off-by-default fallback is the next step.

## vita-perf 9 (2026-12-05): Vita button layout

Menu vs play is `fluffFlag`: the logos, title, Options,
Level Select, story screens, continue and credits set it;
gameplay, pause and the attract demo clear it. Menu
bindings apply only while it is set.

Gameplay (Genesis row, Tyler 2026-12-05). Combos are the
real A/B/C bits. Triangle was unused; it is a block
shortcut that presses B+C together.

- Square = A (punch, pick up, gun, knife, fast climb,
  running charge)
- Cross (X) = B (kick; hold for the spinning back kick)
- Circle = C (jump, rope grab)
- Square+Cross = A+B super kick
- Cross+Circle (or Triangle) = B+C block
- Start = Start (pause, skip clips)
- Select = return to the title (the existing Escape path:
  fade, GemsStopAll through the audio ring, FullRestart).
  Rising edge only, so holding Select through the fade
  cannot immediately quit the next game. No confirm: the
  pause screen has no quit option.
- L and R unused.

Front-end (title, menus, and clips):

- Cross (X) = confirm / select, the same as Start: choose
  a title line (including START GAME), confirm Options or
  Level Select, and skip the logos and story clips that
  Start can skip.
- Circle = back one menu (Genesis B). On the title B does
  nothing, so Circle is harmless there. In Options or
  Level Select it returns to the title.
- Start still confirms and skips clips, as before.
- Select backs out of Options / Level Select; on the title
  it does nothing.

Hand-off: any face button or Start held in the front-end
is ignored in play until it is released, so an X press
that starts the game cannot also kick on the first play
frame, and a held Start cannot immediately pause.

Attract demo: X ends the demo like Start (the game's own
Start-edge exit back to the title). That X stays ignored in
the front-end until released, so it cannot also confirm
START GAME.

## LiveArea

The VPK ships a full LiveArea set, all 8-bit indexed PNGs:

- `sce_sys/icon0.png` (128x128) — Gabe's panel portrait,
  from the 128x128 frame of `app/openstallone.ico`.
- `sce_sys/pic0.png` (960x544) — Tyler's key art (snowy
  mountains, red OPENSTALLONE title, climber on the ice),
  with a minimal crop to 16:9.
- `sce_sys/livearea/contents/bg.png` (840x500) — the same
  scene, with the baked-in title removed so the Start gate
  sits on the mountains; the climber stays to the right.
- `sce_sys/livearea/contents/startup.png` (280x158) — the
  red OPENSTALLONE word on snow. The bottom ~40px is left
  clear for the firmware Start control.
- `sce_sys/livearea/contents/template.xml` — style a3
  (centred gate at x 280-560, y 105-263). Style a5 would
  cover the climber.

The source jpeg is `app/sce_sys/art/keyart.jpg` (in git,
not packaged in the VPK).
