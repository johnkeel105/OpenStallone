// OpenStallone — the game's data decompressor ("SWD").
//
// CONVERSION TARGET #1. Every bulk asset in the ROM (patterns,
// blocks, maps, sprite data) is stored packed with the game's
// "pak" tool (see DATA/*/PAKLEV.BAT in the source package) and
// unpacked at load time by the 68000 routine `decompressswd`:
//
//   a0 = packed source, a1 = destination buffer  (MAIN.S
//   set_charseta/set_charsetb/set_scrl_a, GAME.S level load,
//   FLUFF.S frame load - 11 call sites in the shipped source)
//
// The routine's own source is NOT in the Shrigley package - it
// was a library routine, called but never defined there - so it
// has to be recovered from the ROM itself. Evidence and the
// identification harness live in docs/openstallone.md and
// tools/find_swd.py. Until it lands, DecompressSwd reports
// failure and the ROM-native load path stays closed; everything
// downstream of it (level wiring, Blast16) is already built and
// verified against the unpacked data.
#pragma once

#include <cstddef>
#include <cstdint>

namespace openstallone {

// Decompresses one packed block. Returns the number of bytes
// written, or -1 when the format is not yet implemented or the
// output would exceed dstCapacity.
int DecompressSwd(const uint8_t* src, size_t srcSize, uint8_t* dst,
                  size_t dstCapacity);

}  // namespace openstallone
