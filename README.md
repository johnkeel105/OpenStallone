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

**[Latest release — v1.25](https://github.com/johnkeel105/OpenStallone/releases/tag/v1.25)** · Windows x64 · PS Vita · [OSE level editor](#level-editor)

## What's new in 1.25

v1.25 is the first combined release: **native PS Vita** and the
usual **Windows x64** build, from the same `main` tree.

- **PS Vita.** A native VPK that draws through SDL3's Sony GXM
  renderer (no vitaGL, and no `libshacccg.suprx` shader module).
  On hardware it holds a locked 60 fps.
- **Sound on its own core.** The YM2612, PSG and Z80 emulation
  is unchanged from the PC build and runs on a dedicated Vita
  CPU core, so it sounds the same.
- **Faster Sarah 2D.** The tile renderer is about 3× faster, with
  byte-identical output.
- **Vita controls** follow the Genesis row, with menu shortcuts
  and Select back to the title. In the attract demo, X exits
  like Start.
- **LiveArea art.** Tyler's key art on the boot picture and the
  Start gate, with Gabe's panel portrait as the home bubble.
- **Windows x64**, packaged the same way as before: the game,
  **OSE** (the level editor — see [Level editor](#level-editor)),
  and the runtime DLLs.

## Windows x64

Download `OpenStallone-1.25-win-x64.zip` from the
[v1.25 release](https://github.com/johnkeel105/OpenStallone/releases/tag/v1.25).

Unzip and keep these files together: `OpenStallone.exe`,
`OSE.exe`, `OpenAL32.dll`, `libc++.dll`, `libunwind.dll`,
`openstallone.ini`, `README.md` and `editor.md`. Put your
`Cliffhanger (USA).md` next to `OpenStallone.exe` and run.
To edit a level, run `OSE.exe` with that same ROM; the zip
includes `editor.md`, and the repo guide is
[`docs/editor.md`](docs/editor.md). See [Level editor](#level-editor).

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
Sarah 2D (the tile renderer) is about 3× faster than the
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

Widescreen mode:

![Widescreen climb](docs/screenshots/wide-climb.png)
![Widescreen cave fight](docs/screenshots/wide-cave.png)
![Widescreen snowfield fight](docs/screenshots/wide-fight.png)

## What's in it

- **Complete port.** The full function map is closed:
  **853 tracked functions — 723 reimplemented, 130 absorbed**
  by the engine shell or Sarah 2D, 0 outstanding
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
- **OSE — Open Stallone Editor** (`OSE.exe`): a select-and-paint
  level editor. See [Level editor](#level-editor) and
  [`docs/editor.md`](docs/editor.md).
- **Diagnostics:** `tools/enemytest`, `tools/romtest` and
  `tools/spawncheck` verify logic, ROM data and trigger
  reachability; `--capture` dumps frames headlessly.

## Level editor

**OSE** (Open Stallone Editor) ships as `OSE.exe` in the
Windows zip. It is a select-and-paint editor for the
game's own level format: a grid of 16×16 blocks, each
made of four 8×8 tiles in the Genesis native 4bpp format.
You can edit both planes (A foreground, B background),
tiles and palettes, enemy spawns, collision, the player
start, and per-level music. Edits never write the ROM.
The full guide is [`docs/editor.md`](docs/editor.md)
(`editor.md` in the zip).

**Launch.** Put `Cliffhanger (USA).md` next to `OSE.exe`
— the same ROM the game uses — and run:

    OSE "Cliffhanger (USA).md" [--level=N]

`N` is the internal `levnum` 0–14. Packs are named
`level00.oslevel` … `level14.oslevel`, not 1-1 / 7-1;
the mapping is in [`docs/levels.md`](docs/levels.md). A
source build produces the same `OSE` binary.

**Workflow.** Click a block in the palette, then click or
drag on the map to paint it; right-click picks the block
under the cursor. Tile mode (T) lets you redefine a
block's four tiles, palette bank and flips — and paint
tile pixels. 1/2 or Tab switch planes; E is enemy mode
(place, drag, or Del/right-click to delete a spawn; Q/W
health, A/D variation); C is collision; P is player
start (`,`/`.` cycle the level music). G toggles the
grid, +/- zoom, [ ] change level, F flood fill, Shift+
arrows resize the map, Ctrl+Z/Y undo/redo, Ctrl+R reset
the level from the ROM.

**Testing.** Ctrl+S writes `levelNN.oslevel` in the
working directory. The game loads that pack as an
override for art, spawns, collision, start and music
when it sits in the same folder — run
`OpenStallone.exe` from there, or press F5 in OSE to
save and launch a playtest. Delete the pack to return
to the stock level. The Vita build opens the same
relative filename from its working directory; it does
not search `ux0:data/openstallone/` for packs, so
playtesting is on Windows (or a host build).

**Limits.** Collision attributes belong to the block
type, not the map cell, and collision mode paints plane
A only; redefining a block changes every use of it.
Spawns have to stay in progression order: type 3 is a
scroll lock, and an entry listed after a lock belongs
to the next arena. A spawn whose position never enters
the camera trigger window cannot fire (OSE marks it
`!`). Cloned spawns must not share a unique-id nibble.
Map size is rejected above 1024×1024 blocks.
`OSE --selftest <rom>` checks that a pack round-trips.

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

## Facts and Education

OpenStallone is also a study of how *Cliffhanger* and the
Sega Genesis actually work. Chris Shrigley's released 68000
source (used here as educational reference) plus the retail
ROM let us read the machine and the game as they shipped,
not as later memory or the manual alone would have them.
The notes below are the lessons. The long tracker, including
original quirks the port keeps, is `docs/BUGS.md`.

### The picture

The original runs the VDP in H32 mode: a **256×224** picture,
not the 320-pixel width some Genesis games use. Sarah 2D is a
clean-room recreation of that model — two background planes
(A in front, B behind), a window plane for the HUD panel
(32 cells wide, four rows), and sprites with the H32 budget
of **256 sprite pixels per line**.

Game-mode horizontal scroll is **per scanline**. The top 32
lines of plane B stay frozen, matching a vblank DMA that only
rewrites lines 32–223 of the scroll table. Different levels
pick different parallax: quarter-speed on both axes, half in
X with Y divided by 24, 1:1 tracking, fixed offsets, or (on
the avalanche) boss-driven offsets added on top.

Widescreen is 400 pixels — 144 more than the nametables were
painted for. The extra strip can show the next map row, a
different slice of the 512-pixel avalanche snow, or wrap a
sprite past x=511 onto the left edge. Those are why
widescreen needed its own rendering path, not just a wider
window.

### The sound

Sound is **GEMS 2.5**. The Z80 driver and its
patch / envelope / sequence / sample banks live only in the
ROM (header at `$F0000`); this repo ships none of them. At
startup the game loads that driver from your ROM and runs it
on an emulated Z80, talking to a YM2612 (FM) and an SN76489
(PSG). Music and effects share one sequence space and go
through the same 64-byte mailbox the original 68000 library
used (command 16 starts a song, 18 stops, 12/13 pause and
resume, 22 stops all).

The YM2612 is rendered at its native rate, **53,267 Hz**
(7,670,454 / 144). The driver's clock, though, is not a YM
timer. On the Genesis the YM2612's IRQ pin is not wired to
the Z80 at all — the Z80's only interrupt is the VDP's
vertical blank — and the retail driver never programs the
timer period registers. It is ticked once per video frame
(**59.94 Hz** NTSC). An early port build invented a ~139 Hz
Timer A heartbeat and the music ran about 2.3× too fast
(P-18): a reminder that a balanced-looking model is not
the same as the hardware's.

A later gunshot stall (P-49) was a Z80 flag bug in the GEMS
sample-refill path, not the game code. On the Vita the same
emulation cost 12–24 ms of every frame on the game thread
(about 11.5 µs per output sample, roughly 60% of a 444 MHz
core), which is why sound now runs on core 1 and the game
stays on core 0, locked at 60 fps.

### Levels, screens and demos

The manual presents **seven** story chapters. The ROM holds
**15** map segments (`levnum` 0–14), grouped under those
chapters — the tall climb is a 56×480-tile shaft; Qualen's
arena is only 34×32. Story screens run before levnums 0, 3,
4, 7, 11, 12 and 14, and the ending at 15. Names and sizes
are in `docs/levels.md`.

Every bulk asset is packed. The unpacker, `decompressswd`,
was a library routine missing from the released source. It
was recovered at ROM `$20D2` from the symbol table and
ported byte-exact (`game/swd.cpp`).

A level is a grid of 16×16 blocks, each four 8×8 tiles
in the Genesis 4bpp format (32 bytes, four 16-colour
palette banks). Collision hangs off the block type, not
the painted cell. Spawns are an ordered trigger list:
type 3 is a scroll lock that holds the camera until the
arena is clear, and a spawn listed after a lock belongs
to the next arena. A spawn whose x/y never enter the
camera trigger window cannot fire — OSE marks those with
`!`, and the retail ROM has one (level 12 entry 0).
OSE edits this structure without writing the cartridge;
see [Level editor](#level-editor).

Front-end screens (logos, title, Options, Level Select,
story, continue, credits) are flagged by `fluffFlag`; play,
pause and the attract demo have it clear. The attract demo
is not live AI: `PlayRecordDemo` feeds a recorded pad stream
from the ROM (`demo_data`). After four demos the game does a
full restart with the logos. A debug `create_demo` switch
could record a new stream; it is off in the retail build.

### The three-button fighter

The original pad is a three-button layout: **A punch**, **B
kick**, **C jump**, Start to pause. The less obvious
combos:

- Hold **B** and the kick charges; after nine frames it
  becomes the spinning back kick (roundhouse).
- **A+B**, only at the very start of a kick and only if
  Gabe has more than 8 energy, is the super kick — it costs
  8 energy.
- **B+C** is block. The Vita's Triangle is a shortcut for
  that pair.
- Connected punches chain into alternating crosses; hold
  toward Gabe's back for a backhand (which plays no sound
  effect, as shipped).

The original difficulty switch only changed lives and
continues (3/5, 5/3, or 7/1). Health and damage scaling,
and the slower avalanche on Easy/Story, are OpenStallone
layers. An avalanche head hit is still instantly lethal at
every difficulty, as in the original. Where the manual and
the shipped game disagree, the shipped behaviour wins.

### Tidbits

Oddities and leftovers verified in the source, the ROM, or
`docs/UNUSED-FEATURES.md`. Faithful quirks stay in the
port and are catalogued in `docs/BUGS.md`.

- A title-screen **sound test**, a **super punch**, a
  "knifeman drops two knives" variant, unlimited lives, a
  start-level cheat, and an alternate "climb on C" mapping
  were all assembled out of the retail build (`sound_test`,
  `super_punch`, `two_knives`, `max_lives`, `start_lev`,
  `spd_climb`). Story mode's unlimited lives revives that
  debug switch as a design choice.
- A whole secondary-weapon file, **WEAPS.S**, never
  shipped: player axe, dagger, shuriken, grenade, mine and
  related projectiles are 37 empty `rts` stubs. The include
  is missing, and no labels for it appear in the symbol
  file.
- Across all 15 levels, one spawn can never fire: a
  Strongman trigger (ROM entry L12 #0). OSE flags
  unreachable spawns.
- On a full boot the title art is drawn twice. The original
  legal screens ignore Start and cannot be skipped. The
  continue countdown gives the '0' a full extra second
  before it declines.
- MAIN.S still has leftover `JOY_A` / `JOY_B` / `JOY_C`
  equates that do not match the actual pad decode (B, C, A,
  Start). The equates are unused; the decode is what the
  game uses.
- Test routines end in `tas yes` / `tas no` and callers
  branch on those flags — a trick that only works because
  of the Genesis 68000's TAS write-back bug (the write does
  not land on real hardware).
- Travers' "kick" actually runs the punch handler; a light
  body hit is what finally reaches the kick routine. The
  Strongman init declares the **rockman** sprite type. Rifle
  bullets only flicker — their frame-advance code is
  commented out in the shipped source.
- On internal level 2, Gabe drifts right even with no
  input (a left/right branch that falls into the right-move
  path). Hard difficulty gives 3 lives but 5 continues —
  the continue scale is inverted from the lives scale.
- The attack table has three entries that are a jump to
  address 0 (`bra.l 0`). Control never selects them.
  `facing_plr` never looks at the player, and its only
  caller is itself uncalled.
- A listed "animated character" tile upload actually reads
  the HUD panel's tilemap: the real animation file was
  commented out, so both labels sit at the same ROM
  address.

### Fix history

The v1.0x highlights that used to live in this section, and
the full O- / P- / D- tracker, are in `docs/BUGS.md` and
`docs/CHANGELOG.md`.

<details>
<summary>Recent-fixes highlights (v1.0x)</summary>

- **P-49:** music no longer slows or wedges on gunshots — a
  Z80 flag bug in the GEMS sample refill, fixed and probed.
- **P-50:** knife-guy/KungFu float after knockouts, cutscene
  picture-store aliasing, Level Select hardening, title
  black bar, Escape/menu behaviour.
- **P-52/P-53:** the avalanche kill is lethal at every
  difficulty again, and its pace scales down on Easy/Story.
- **P-54/P-55:** native shadow flicker restored with an
  Enhanced Shadows option, Spacebar jump, Uzi bursts set to
  the real 32-round magazine (8 bursts; the shipped game
  used 12), boss bars start full, fullscreen setting
  persists.
- **P-56/P-57:** enemy health-bar outline matched to Gabe's
  and the boss bar's, two-shade grey lines removed, and
  Gabe's panel portrait used as the app icon.

</details>

## Building from source

No engine checkout is needed: the Sarah 2D renderer lives
in this repo as the Sarah 2D Engine piece
(`sarah2d/renderer`). SDL3 is found with
`find_package`, or fetched automatically. OpenAL Soft is
optional on PC (`-DOPENSTALLONE_OPENAL=OFF` turns it off)
and is not used on Vita.

**Host (Linux, or a native Windows toolkit)**

```
cmake -B build -S .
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
  -DCMAKE_BUILD_TYPE=Release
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
  -DOPENSTALLONE_OPENAL=OFF
cmake --build build-vita --target openstallone_vpk-vpk
```

The VPK is written as `build-vita/app/openstallone_vpk`.

## Credits

OpenStallone's game logic is a reimplementation of
Cliffhanger, using Chris Shrigley's released Genesis project
package as reference under its educational-use terms. The
default FM core is [ymfm](https://github.com/aaronsgiles/ymfm)
(Aaron Giles, BSD-3). Sarah 2D lives in this repo as the Sarah 2D
Engine piece (`sarah2d/renderer`);  All of that still requires **your own ROM** — no
game data is shipped in this repository or in the releases.

## Licence

OpenStallone and the Sarah 2D Engine code in this repository
are available under the [MIT License](LICENSE). See
[NOTICE.md](NOTICE.md) for credits, third-party licences, and
the limits of that grant.
