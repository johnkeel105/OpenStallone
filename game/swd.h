// OpenStallone — the game's data decompressor ("SWD").
//
// Every bulk asset in the ROM (patterns, blocks, maps, sprite
// data) is stored packed with the game's "pak" tool (see
// DATA/*/PAKLEV.BAT in the source package) and unpacked at load
// time by the 68000 routine `decompressswd`:
//
//   a0 = packed source, a1 = destination buffer  (MAIN.S
//   set_charseta/set_charsetb/set_scrl_a, GAME.S level load,
//   FLUFF.S frame load - 11 call sites in the shipped source)
//
// The routine's own source was NOT in the Shrigley package - it
// was a library routine, called but never defined there. It has
// been recovered from the ROM: the symbol table gave its
// address ($20D2), and the port below was verified byte-exact
// against the Level 1 packed/unpacked pairs before it was
// trusted. See docs/openstallone.md for the format in full.
//
// Format in brief: a bit stream read MSB-first from big-endian
// words. A 0 bit is a literal (8 bits follow). A 1 bit is a
// copy: length from an escape chain (2; 3-5; 6-20; 21-275; the
// all-zero chain ends the stream), offset from a 2-bit class
// (5 bits +1, 7 bits +33, 9 bits +161, 10 bits +673).
#pragma once

#include <cstddef>
#include <cstdint>

namespace openstallone {

// Decompresses one packed block. Returns the number of bytes
// written, or -1 when the stream is malformed or the output
// would exceed dstCapacity.
int DecompressSwd(const uint8_t* src, size_t srcSize, uint8_t* dst,
                  size_t dstCapacity);

}  // namespace openstallone
