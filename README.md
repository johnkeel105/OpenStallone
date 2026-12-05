# OpenStallone

![OpenStallone key art](docs/art/banner.jpg)

A clean-room reimplementation of **Cliffhanger** (Sega Genesis,
1993) on the **Sarah 2D Engine**.

**Bring your own ROM.** OpenStallone ships no game data. You
provide your own Cliffhanger Genesis ROM file; the game reads
its patterns, maps, palettes and level data out of that file at
runtime, while all of the code — engine and game logic alike —
is an original reimplementation built from the game's released
source code (Chris Shrigley's Cliffhanger Genesis project
package, used as reference under its educational-use terms).

**[Latest release — v1.25](https://github.com/johnkeel105/OpenStallone/releases/tag/v1.25)** · Windows x64 · PS Vita

## What's new in 1.25

v1.25 is the first combined release: **native PS Vita** and the
usual **Windows x64** build, from the same `main` tree.

- **PS Vita.** A native VPK that draws through SDL3's Sony GXM
  renderer (no vitaGL, and no `libshacccg.suprx` shader module).
  On hardware it holds a locked 60 fps.
- **Sound on its own core.** The YM2612, PSG and Z80 emulation
  is unchanged from the PC build and runs on a dedicated Vita
  CPU core, so it sounds the same.
- **Faster Blast16.** The tile renderer is about 3× faster, with
  byte-identical output.
- **Vita controls** follow the Genesis row, with menu shortcuts
  and Select back to the title. In the attract demo, X exits
  like Start.
- **LiveArea art.** Tyler's key art on the boot picture and the
  Start gate, with Gabe's panel portrait as the home bubble.
- **Windows x64**, packaged the same way as before: the game,
  the OSE editor, and the runtime DLLs.

## Windows x64

Download `OpenStallone-1.25-win-x64.zip` from the
[v1.25 release](https://github.com/johnkeel105/OpenStallone/releases/tag/v1.25).

Unzip and keep these files together: `OpenStallone.exe`,
`OSE.exe`, `OpenAL32.dll`, `libc++.dll`, `libunwind.dll`,
`openstallone.ini`, `README.md` and `editor.md`. Put your
`Cliffhanger (USA).md` next to `OpenStallone.exe` and run.

Controls: Arrows/WASD move · X = A (punch) · Z = B (kick) ·
C/Space = C (jump) · Enter = Start · F = fullscreen · Esc =
back one menu, or from play back to the title screen.
Options and key remapping share `openstallone.ini` beside
the exe. Set `widescreen=1` in that file (or the WIDESCREEN
toggle in Options) for the 400px widescreen mode.

## PS Vita

![LiveArea and boot picture](docs/art/livearea.jpg)

v1.25 adds a native Vita build: `OpenStallone-1.25-vita.vpk`.

**Requirements.** A Vita with HENkaku / Ensō (or equivalent
homebrew). The native GXM path does **not** need
`libshacccg.suprx`, vitaGL, or a runtime shader compiler.

**Install**

1. Copy the VPK onto the Vita and install it with VitaShell.
2. Put your own `Cliffhanger (USA).md` at
   `ux0:data/openstallone/Cliffhanger (USA).md`. No ROM is
   included; that exact file name is what the game loads.
3. Launch OpenStallone. Settings are saved to
   `openstallone.ini` (working directory, or next to the
   app). `ux0:data/openstallone/` is also where
   `perf.log` and `boot.log` are written — attach those
   when reporting a bug.

**Controls**

| Button | In play | In menus / title |
|---|---|---|
| Square | A: punch, pick up, fast climb | — |
| X | B: kick (hold for a spinning back kick) | Select / confirm (starts the game) |
| Circle | C: jump, rope grab | Back one menu |
| Triangle | Block (B+C) | — |
| Square + X | Super kick | — |
| X + Circle | Block | — |
| D-pad | Move | Move |
| Start | Pause, skip clips | Confirm |
| Select | Back to the title menu | Back (on the title, does nothing) |

In the attract demo, X ends the demo like Start. The X that
exits the demo is ignored on the title until you release it,
so it cannot also confirm START GAME.

**Performance.** On hardware the game is locked at 60 fps.
Blast16 (the tile renderer) is about 3× faster than the
previous path, with byte-identical output. Sound runs on
core 1; the game thread stays on core 0. The emulation
itself is the same YM2612 / PSG / Z80 used on PC.

**Known limits.** Vita3K is not a substitute for hardware
here: SDL3's audio thread faults in the emulator (heap
errors on the audio thread, even in an audio-only test),
so emulator runs stop there. Test on a real Vita.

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
  queue the original 68k library used. The FM core is
  selectable: ymfm (BSD, vendored in `audio/ymfm/`) by
  default, or `--ym-core=cleanroom` for OpenStallone's own
  core. On Windows the default playback backend is OpenAL;
  the Vita build uses SDL3 audio.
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
  and the boss bar's, two-shade grey lines removed, and
  Gabe's panel portrait used as the app icon.

Faithful quirks of the original are kept and catalogued in
`docs/BUGS.md`; where the manual disagrees with the original
game, the original behaviour wins.

## Building from source

You need a checkout of
[daybreak-sdl](https://github.com/johnkeel105/daybreak-sdl)
(the Blast16 tree), either as `../daybreak-sdl` beside this
repo or via `-DDAYBREAK_DIR=`. SDL3 is found with
`find_package`, or fetched automatically. OpenAL Soft is
optional on PC (`-DOPENSTALLONE_OPENAL=OFF` turns it off)
and is not used on Vita.

**Host (Linux, or a native Windows toolkit)**

```
cmake -B build -S . -DDAYBREAK_DIR=<path-to-daybreak-sdl>
cmake --build build
./build/app/OpenStallone
```

The game looks for `Cliffhanger (USA).md` in the working
directory unless you pass a ROM path. Headless smoke test:

```
./build/app/OpenStallone <rom> --headless 9000 --dump frame.bmp
./build/tools/romtest/romtest <rom>
./build/tools/enemytest/enemytest
```

**Windows x64, cross-compiled with llvm-mingw**

```
cmake -S . -B build-win -G Ninja \
  -DCMAKE_SYSTEM_NAME=Windows \
  -DCMAKE_C_COMPILER=x86_64-w64-mingw32-clang \
  -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-clang++ \
  -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres \
  -DCMAKE_BUILD_TYPE=Release \
  -DDAYBREAK_DIR=<path-to-daybreak-sdl>
cmake --build build-win
```

The exe is `build-win/app/OpenStallone.exe`. Ship it with
`OSE.exe`, `OpenAL32.dll`, `libc++.dll` and `libunwind.dll`
(OpenAL Soft needs the last two).

**PS Vita (VitaSDK, Release)**

```
export VITASDK=<path-to-vitasdk>
cmake -S . -B build-vita \
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DDAYBREAK_DIR=<path-to-daybreak-sdl> \
  -DOPENSTALLONE_OPENAL=OFF
cmake --build build-vita --target openstallone_vpk-vpk
```

The VPK is written as `build-vita/app/openstallone_vpk`.

## Credits

OpenStallone's game logic is a reimplementation of
Cliffhanger, using Chris Shrigley's released Genesis project
package as reference under its educational-use terms. The
default FM core is [ymfm](https://github.com/aaronsgiles/ymfm)
(Aaron Giles, BSD-3). Blast16 and the engine shell come from
Daybreak. All of that still requires **your own ROM** — no
game data is shipped in this repository or in the releases.
