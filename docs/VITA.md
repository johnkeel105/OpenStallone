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
Open wide-mode question: the HUD panel window is 32
cells (256px), so at 400px the top-right shows world
behind where a wider panel would sit.

## Shape

- Blast16 renders to a CPU framebuffer; the port is
  plumbing: present the framebuffer at 960x544, map
  Vita buttons, load the ROM from ux0, OpenAL Soft
  audio.
- Display: wide mode (400x224) scaled to fill height
  is the default look; integer 2x (800x448) as the
  crisp option.
- Toolchain: VitaSDK 2026.08 at ~/workspace/vitasdk.
- Fremont precedent: Daybreak canvas/texture targets
  run on real Vita hardware; SDL3-on-Vita maturity is
  the open question for the app shell.

## Steps

1. Build spike: compile game+audio+Blast16 for Vita,
   present one frame.
2. Input mapping (Fremont joyIndex precedent).
3. ROM/ini paths on ux0; VPK packaging (indexed PNG
   artwork rule).
4. Widescreen fill vs integer toggle, box test.
