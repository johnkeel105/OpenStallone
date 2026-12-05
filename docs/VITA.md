# Vita port plan (Tyler, 2026-12-04)

Target: PS Vita, 960x544. Widescreen testing happens
here. The PC widescreen toggle crashed on first box
test (2026-12-04): Blast16's SetDisplayWidth changed
the width without resizing the frame buffer, so Render
wrote past the old allocation. Fixed in Blast16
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

- Blast16 renders to a CPU framebuffer; the port is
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

1. Build spike DONE 2026-12-05: game+audio+Blast16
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
2. **Per-pixel Blast16 renderer.** Render() sampled plane B,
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
fps, ms per frame for game logic, vblank service, Blast16,
upload+present, audio render, the whole pump, the worst
frame, and the minimum audio queue / underrun count.

Vita3K note: SDL3's audio thread faults in Vita3K (heap
errors on the audio thread) even in an audio-only test with
no resampling, so emulator runs of any SDL3-audio build stop
there; hardware is the real test.
