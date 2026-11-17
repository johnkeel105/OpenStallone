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

## Status

Skeleton. What works today:

- `RomImage` loads and verifies a user-supplied ROM (Genesis
  header + CRC32 fingerprint of the known US retail dump).
- Level 1's packed assets are located in the ROM and the
  level -> Blast16 wiring is built and verified pixel-exact
  against reference data (classic 320x224 and widescreen
  400x224).
- `tools/romtest` is the headless check, Pearl-simtest style.

The first conversion target is the game's data decompressor,
`decompressswd` — the one routine whose source was not in the
released package. See `docs/openstallone.md` for the full
picture, the function map (`docs/openstallone_functions.csv`,
848 entry points) and the conversion order.

## Targets

x64 Windows first, then 32-bit Windows and PS Vita — the same
Daybreak target set as Project Pearl.

## Building the skeleton checks

Clone daybreak-sdl beside this repo (branch `blast16-renderer`
until the Blast16 PR merges), then:

```
cmake -B build -S .
cmake --build build
./build/tools/romtest/romtest <path-to-your-cliffhanger-rom>
```
