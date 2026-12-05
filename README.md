# OpenStallone

A clean-room reimplementation of **Cliffhanger** (Sega Genesis,
1993) on the [Daybreak SDL](https://github.com/johnkeel105/daybreak-sdl)
engine, rendered by **Blast16**, Daybreak's classic 16-bit tile
renderer.

**Bring your own ROM.** OpenStallone ships no game data. You
provide your own Cliffhanger Genesis ROM file; the game reads
its patterns, maps, palettes and level data out of that file at
runtime, while all of the code — engine and game logic alike —
is an original reimplementation built from the game's released
source code (Chris Shrigley's Cliffhanger Genesis project
package, used as reference under its educational-use terms).

## Download

**[Latest release — v0.1.0, first playable x64 build](https://github.com/johnkeel105/OpenStallone/releases/tag/v0.1.0)**

Unzip, put your `Cliffhanger (USA).md` next to
`OpenStallone.exe` (keep `SDL3.dll` beside it too), and run.

Controls: Arrows/WASD move · Z = B · C/Space = C (jump) ·
X = A · Enter = Start · F = fullscreen · Esc = back /
title menu.
Options and key remapping share `openstallone.ini` beside
the exe. Add `--wide` for the 400px widescreen mode.

## Status

**Playable.** The conversion is complete and the game boots
and plays:

- The full function map is closed: **853 tracked functions —
  723 reimplemented, 130 absorbed** by the engine shell or
  Blast16, 0 outstanding (`docs/openstallone_functions.csv`).
  Player, enemies, bosses, collision, triggers, the front-end
  (logos, title, continue, credits) — all ported from the
  released source.
- The SDL3 app shell (`app/`) wires the port to Blast16 and
  serves every asset from your ROM at runtime: all 15 levels'
  patterns, maps, palettes and spawn tables, the dynamic
  sprite sets, and the HUD panel.
- The one routine whose source was not in the released
  package, the `decompressswd` data decompressor, was
  recovered from the ROM and ported (`game/swd.cpp`),
  verified byte-exact.
- Verified headless for 9,000 frames (logos → title →
  attract demo → Level 1 gameplay) with a deterministic
  frame hash; the logic test suite (`tools/enemytest`,
  `tools/romtest`) passes.
- Faithful quirks of the original are kept and catalogued
  in `docs/BUGS.md` (O-* original bugs, P-* port bugs,
  D-* deliberate divergences).

**Sound:** live. The GEMS driver is Z80 code that exists
only inside the ROM, so the game runs it on an emulated
Z80 with a YM2612 (FM) core and a clean-room SN76489
(PSG) core (`audio/`) — the driver and its
patch/envelope/sequence/sample banks load from your ROM
at startup, like every other asset. Music and effects
play through the same command queue the original 68k
library used. The FM core is selectable: ymfm (BSD,
vendored in `audio/ymfm/`) by default, or
`--ym-core=cleanroom` for OpenStallone's own core.

**Not yet:** the boss face-panel tiles are wired but
not yet verified in a boss fight (cosmetic).

## Targets

x64 Windows first (v0.1.0), then 32-bit Windows and
PS Vita — the same Daybreak target set as Project Pearl.

## Building

You need Daybreak SDL with Blast16 (`daybreak_blast16`)
available as `DAYBREAK_DIR`, plus SDL3 (found via
`find_package`, or fetched automatically). Then:

```
cmake -B build -S . -DDAYBREAK_DIR=<path-to-daybreak-sdl>
cmake --build build
./build/app/OpenStallone <path-to-your-cliffhanger-rom>
```

Headless smoke test:

```
./build/app/OpenStallone <rom> --headless 9000 --dump frame.bmp
./build/tools/romtest/romtest <rom>
./build/tools/enemytest/enemytest
```
