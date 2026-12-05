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
