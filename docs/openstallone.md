# OpenStallone — design notes

## The model

The user provides a Genesis ROM file of Cliffhanger. The ROM
is the game's data cartridge: patterns, blocks, maps, palettes,
sprite data, music sequences. OpenStallone's code — a
reimplementation of the game's 68000 source in C++ on Daybreak
— reads that data at runtime. Nothing from the ROM is copied
into this repository, the same rule Pearl and OpenLT follow.

Rendering is Sarah 2D (in this repo, `sarah2d/renderer`): a clean-room recreation
of the Genesis VDP model. The conversion replaces the game's
own video code wholesale — MAIN.S's VDP/DMA/scroll/palette
routines are not ported, they are what Sarah 2D *is*.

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
| VDP/DMA/scroll/palette | 20+ | Sarah 2D replaces |

Plus ~1,700 data labels (maps, animation and AI tables) that
convert as data. The full seed map is
`docs/openstallone_functions.csv`.

## Conversion target #1: decompressswd — DONE

All bulk data in the ROM is packed (`pak` tool; the .CPK/.BPK/
.MPK files in the source package sit verbatim in the ROM) and
unpacked by one routine, `decompressswd` (a0 = packed source,
a1 = destination). It is called from 11 sites across MAIN.S,
GAME.S and FLUFF.S — and defined in none of them. It was a
library routine whose source was not part of the released
package.

Recovery, as it happened: the SNASM symbol file's records are
`[value32 LE][02][name-length][name]` with the value belonging
to the FOLLOWING record; read that way, `decompressswd` sits
at ROM **$20D2** (and the whole table — 4,114 symbols — is in
`docs/openstallone_symbols.csv`). The routine was disassembled,
simulated instruction-for-instruction until its output matched
the known pairs byte for byte, then ported to `game/swd.cpp`.
romtest now decompresses Level 1 straight from the ROM and
renders it hash-exact — no reference data involved.

The format: a bit stream, MSB-first, refilled from big-endian
words. Bit 0 = literal (next 8 bits). Bit 1 = copy: length via
an escape chain (second bit 0 -> 2; 2 bits -> 3-5; escape to
4 bits -> 6-20; escape to 8 bits -> 21-275; the all-zero chain
ends the stream), then offset via a 2-bit class (5 bits +1;
7 bits +33; 9 bits +161; 10 bits +673), copying from the
already-written output. Test vectors:

| Asset | ROM offset | Packed | Unpacked | CRC32 out |
| --- | ---: | ---: | ---: | ---: |
| L1 background patterns | 0x41D8E | 4906 | 8128 | A3D5CC98 |
| L1 background blocks | 0xC0D34 | 590 | 640 | BF68A6E0 |
| L1 background map | 0xC0F82 | 226 | 1024 | 49091D1C |

## Order of work

1. ~~**decompressswd** — unlocks every asset in the ROM.~~ Done.
2. **Level load** (MAIN.S/GAME.S set_scrl/set_charset family) —
   levels drawing and scrolling from the ROM alone, verified by
   frame hash against reference renders. Status: the data path
   is DONE for all 13 levels — romtest walks the game's own
   pointer vectors (char_a_v/char_b_v/blk_v/b_blk_v/map_v/
   b_map_v), decompresses every level's six assets, and renders
   Level 1's start window as a two-plane composite from the ROM
   alone, pixel-exact against an independent decode (hash
   85ef3ba564ac6261). The four set_charset/set_scrl functions
   are marked reimpl in the function map on the strength of
   this loader. What remains here is the *streaming* half:
   unzip_scrl_a/unzip_scrl_b (the camera window updates) land
   with the object system, when something can scroll.
3. **Object system + enemies** — the object store (game/
   objects.h, structure-of-arrays exactly as CLIFHANG.S lays
   it out) and the NMES.S enemy core are started: ob_control's
   frame loop with the dead/hit/invulnerable pre-checks, the
   get_frm family (its data tables generated from the source
   by tools/gen_anim_data.py), scroll lock, the pickups, score.
   tools/enemytest smoke-tests the logic headlessly. The
   remaining actor routines (52 of 55) port against this core
   in batches; then the player (GAME.S) — Gabe moving in the
   level under pad input.
4. **Enemies, collision, triggers** (NMES.S, DETECT.S,
   TRIGGER.S) — the game proper.
5. **Audio** — GEMS sequences from the ROM through Daybreak's
   audio layer.
6. **Shell** — the Daybreak app front-end; targets x64 Windows,
   then x86 and Vita.

## Audio — DONE

The sound system is GEMS 2.5: a Z80 driver program plus
patch/envelope/sequence/sample banks. None of it was in the
released source package as data — it exists only inside the
ROM (header at $F0000, parsed exactly as the 68k library's
BRIANS_INIT parses it). So the port takes the faithful
route: `audio/` contains an original Z80 core, an original
YM2612 core and an original SN76489 core, and at startup
the shell loads the retail driver binary and its banks out
of the user's ROM and runs them. The game's PlaySfx /
PlayMusic / Stop / Pause hooks send the same command bytes
through the same 64-byte mailbox FIFO the 68k library used
(command 16 + id starts a song — music and effects share
one sequence space; 18 stops; 12/13 pause/resume; 22 stops
all). Nothing about the driver or banks is in this repo.

Two environment behaviours the retail driver expects, both
established by tracing it against this ROM:

- **The heartbeat is the vertical blank.** The driver
  never writes the YM timer period registers in any code
  path (init, start, stop, per-tick), and on the Genesis
  the YM2612's IRQ pin is not wired to the Z80 anyway —
  the Z80's only interrupt source is the VDP's
  vertical-blank interrupt. Its main loop counts
  interrupts in a RAM byte and subdivides them with a
  tempo phase accumulator. The player therefore raises
  one interrupt per video frame (59.94 Hz NTSC). (An
  earlier build invented a ~139 Hz Timer A heartbeat and
  the music ran about 2.3x too fast — BUGS.md P-18.)
- **Interrupt acceptance is the acknowledgement.** The
  driver's interrupt stub (at $38) only saves the stack
  pointer (the poll loop reads its high byte as the "tick
  happened" flag); nothing in the driver clears the
  interrupt source. The Z80 core therefore reports
  acceptance back to the player, which drops its tick
  latch (and the YM core's timer flags, for symmetry).

`tools/audiotest` renders any sequence headlessly to a WAV
and reports peak/RMS plus a hash of the native-rate
samples; the title sequence renders non-silent and
bit-identical across runs.
