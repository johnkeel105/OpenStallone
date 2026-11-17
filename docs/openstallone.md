# OpenStallone — design notes

## The model

The user provides a Genesis ROM file of Cliffhanger. The ROM
is the game's data cartridge: patterns, blocks, maps, palettes,
sprite data, music sequences. OpenStallone's code — a
reimplementation of the game's 68000 source in C++ on Daybreak
— reads that data at runtime. Nothing from the ROM is copied
into this repository, the same rule Pearl and OpenLT follow.

Rendering is Blast16 (in daybreak-sdl): a clean-room recreation
of the Genesis VDP model. The conversion replaces the game's
own video code wholesale — MAIN.S's VDP/DMA/scroll/palette
routines are not ported, they are what Blast16 *is*.

## The source

Uniquely for a Genesis game, Cliffhanger's complete original
source survives (Chris Shrigley's project package: commented
68000 assembly, data files, symbol table). The conversion is a
translation, not a black-box decompilation. Counted from that
source (every label, `bsr`/`jsr` target and dispatch-table
entry), the game has **848 function entry points**:

| Bucket | Count | Fate |
| --- | ---: | --- |
| Enemy logic (NMES.S) | 311 | convert |
| Player + game state (GAME.S) | 166 | convert |
| Engine core (MAIN.S) | ~90 | convert |
| Collision (DETECT.S) | 77 | convert |
| Weapons / triggers / avalanche | ~89 | convert |
| Boot + Sega logo | 36 | Daybreak shell replaces |
| GEMS sound glue | 21 | Daybreak audio replaces |
| VDP/DMA/scroll/palette | 20+ | Blast16 replaces |

Plus ~1,700 data labels (maps, animation and AI tables) that
convert as data. The full seed map is
`docs/openstallone_functions.csv`.

## Conversion target #1: decompressswd

All bulk data in the ROM is packed (`pak` tool; the .CPK/.BPK/
.MPK files in the source package sit verbatim in the ROM) and
unpacked by one routine, `decompressswd` (a0 = packed source,
a1 = destination). It is called from 11 sites across MAIN.S,
GAME.S and FLUFF.S — and defined in none of them. It was a
library routine whose source was not part of the released
package.

Recovery plan: identify the routine in the ROM (call-graph and
emulation harness in `tools/find_swd.py` — it brute-forces
candidate entry points under a 68000 emulator, checking which
one turns a packed block into its known unpacked form), then
port it line-faithfully like any other function. Level 1's
packed blocks and their expected outputs are the test vectors:

| Asset | ROM offset | Packed | Unpacked |
| --- | ---: | ---: | ---: |
| L1 background patterns | 0x41D8E | 4906 | 8128 |
| L1 background blocks | 0xC0D34 | 590 | 640 |
| L1 background map | 0xC0F82 | 226 | 1024 |

## Order of work

1. **decompressswd** — unlocks every asset in the ROM.
2. **Level load** (MAIN.S/GAME.S set_scrl/set_charset family) —
   levels drawing and scrolling from the ROM alone, verified by
   frame hash against reference renders.
3. **Object system + player** (GAME.S) — Gabe moving in the
   level under pad input.
4. **Enemies, collision, triggers** (NMES.S, DETECT.S,
   TRIGGER.S) — the game proper.
5. **Audio** — GEMS sequences from the ROM through Daybreak's
   audio layer.
6. **Shell** — the Daybreak app front-end; targets x64 Windows,
   then x86 and Vita.
