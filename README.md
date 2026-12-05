# OpenStallone

A clean-room reimplementation of **Cliffhanger** (Sega Genesis,
1993) on the **Sarah 2D Engine**.

**Bring your own ROM.** OpenStallone ships no game data. You
provide your own Cliffhanger Genesis ROM file; the game reads
its patterns, maps, palettes and level data out of that file at
runtime, while all of the code — engine and game logic alike —
is an original reimplementation built from the game's released
source code (Chris Shrigley's Cliffhanger Genesis project
package, used as reference under its educational-use terms).

## Download

**[Latest release — v1.25](https://github.com/johnkeel105/OpenStallone/releases/tag/v1.25)** (Windows x64 and PS Vita)

Unzip, put your `Cliffhanger (USA).md` next to
`OpenStallone.exe`, and run. Keep the DLLs from the zip
(`OpenAL32.dll`, `libc++.dll`, `libunwind.dll`) beside the exe.

Controls: Arrows/WASD move · Z = B · C/Space = C (jump) ·
X = A · Enter = Start · F = fullscreen · Esc = back one menu
level, or from play back to the title screen.
Options and key remapping share `openstallone.ini` beside
the exe. Set `widescreen=1` in `openstallone.ini` (or the WIDESCREEN
Options toggle) for the 400px widescreen mode.

### PS Vita

v1.25 adds native PS Vita support: `OpenStallone-1.25-vita.vpk`.

1. Install the VPK with VitaShell.
2. Put your own `Cliffhanger (USA).md` at
   `ux0:data/openstallone/` (no ROM is included).
3. Launch OpenStallone. `openstallone.ini` goes in the same folder.

It draws through SDL3's native Sony GXM renderer (no vitaGL, no
shader module needed) at a locked 60 fps, and runs the sound
emulation on its own CPU core; the sound itself is unchanged.
`ux0:data/openstallone/perf.log` and `boot.log` help with bug reports.

| Button | In play | In menus / title |
|---|---|---|
| Square | A: punch, pick up, fast climb | - |
| X | B: kick (hold for spin kick) | Select / confirm (starts the game) |
| Circle | C: jump, rope grab | Back one menu |
| Triangle | Block (B+C) | - |
| Square + X | Super kick | - |
| X + Circle | Block | - |
| D-pad | Move | Move |
| Start | Pause, skip clips | Confirm |
| Select | Back to the title menu | Back (title: nothing) |

In the attract demo, X ends the demo like Start.

## Screenshots

![Title screen](docs/screenshots/title.png)
![Hand-to-hand on the snowfield](docs/screenshots/fight.png)
![The cave](docs/screenshots/cave.png)
![Down the slope](docs/screenshots/slope.png)

## What's in it

- **Complete port.** The full function map is closed:
  **853 tracked functions — 723 reimplemented, 130 absorbed**
  by the engine shell or Blast16, 0 outstanding
  (`docs/openstallone_functions.csv`). Player, enemies,
  bosses, collision, triggers, and the front-end (logos,
  title, continue, credits) are all ported from the released
  source. All 15 levels (7 main levels) load their patterns,
  maps, palettes and spawn tables from your ROM.
- **Recovered decompressor.** The one routine missing from
  the released source package, the `decompressswd` data
  decompressor, was recovered from the ROM and ported
  (`game/swd.cpp`), verified byte-exact.
- **Sound, fully live.** The GEMS driver exists only inside
  the ROM, so the game runs it on an emulated Z80 with a
  YM2612 (FM) core and a clean-room SN76489 (PSG) core
  (`audio/`). Music and effects play through the same command
  queue the original 68k library used, out through an
  **OpenAL** backend. The FM core is selectable: ymfm (BSD,
  vendored in `audio/ymfm/`) by default, or
  `--ym-core=cleanroom` for OpenStallone's own core. A wedge
  watchdog guards the driver, and an audio log
  (`openstallone-audio.log`, on by default) records music and
  effect events for diagnosis.
- **Level Select** offers the seven main levels, each starting
  with its correct level intro.
- **Cinema Dialog** (Options page 2, on by default): turn
  on the film's spoken lines — uncensored — in the story
  screens, in place of the game's text. The line-by-line
  mapping is in `docs/CINEMA-DIALOG.md`.
- **Options** for difficulty, sound, fullscreen and logos,
  saved to `openstallone.ini`, plus an **Enhanced Shadows**
  option; the original pixelated shadow flicker is the
  default.
- **OSE — Open Stallone Editor** (`OSE.exe`): edit blocks,
  tiles and palettes, enemy spawns, collision, player start
  and per-level music. `.oslevel` packs override art, spawns,
  start, music and collision in game.
- **Diagnostics:** `tools/enemytest`, `tools/romtest` and
  `tools/spawncheck` verify logic, ROM data and trigger
  reachability; `--capture` dumps frames headlessly.

## Difficulty settings

Set in Options (saved to `openstallone.ini`). **Story is the
default**, and the logo screens are skipped by default.

The difficulty byte also drives lives and continues, as in
the original (where the title screen's LIVES line selected
3, 5 or 7 lives and set continues to 5, 3 or 1). Our three
settings are the original's three steps, relabelled; the
original only changed lives and continues, so the health
and damage scaling below is OpenStallone's, layered on top:

- **Normal** (original hard) — the original game, faithful:
  Gabe has 56 health, **3 lives and 5 continues**, original
  damage and avalanche pace.
- **Easy** (original medium) — Gabe has 112 health, **5
  lives and 3 continues**, and the avalanche runs at 3/4
  pace.
- **Story** (original easy) — the improvement sandbox, built
  to make the game beatable: Gabe has 168 health and
  **unlimited lives** (the panel just reads GABE, no lives
  counter), bullets do double
  damage, thrown knives do double damage to regular enemies
  (the slash is unchanged), and the avalanche runs at 1/2
  pace. An avalanche head hit is still lethal at every
  difficulty, as in the original.

## Recent fixes

Per-fix history lives in `docs/BUGS.md` (O-* original bugs,
P-* port bugs, D-* deliberate divergences). Highlights from
the v1.0x line:

- **P-49:** music no longer slows or wedges on gunshots — a
  Z80 flag bug in the GEMS sample refill, fixed and probed.
- **P-50:** knife-guy/KungFu float after knockouts, cutscene
  picture-store aliasing, Level Select hardening, title
  black bar, Escape/menu behaviour.
- **P-52/P-53:** the avalanche kill is lethal at every
  difficulty again, and its pace scales down on Easy/Story.
- **P-54/P-55:** native shadow flicker restored with an
  Enhanced Shadows option, Spacebar jump, Uzi bursts set to
  the real 32-round magazine (8 bursts), boss bars start
  full, fullscreen setting persists.
- **P-56/P-57:** enemy health-bar outline matched to Gabe's
  and the boss bar's, two-shade grey lines removed, Gabe app
  icon added (filled-side refresh lands next build).

Faithful quirks of the original are kept and catalogued in
`docs/BUGS.md`; where the manual disagrees with the original
game, the original behaviour wins.

## Targets

x64 Windows now; 32-bit Windows and PS Vita next — the same
Daybreak target set as Project Pearl.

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
