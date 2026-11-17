#include "game/swd.h"

namespace openstallone {
namespace {

// Faithful port of the 68000 decompressswd (ROM $20D2), keeping
// its bit-buffer model so the behaviour matches bit for bit:
//
//   d1 is a 32-bit shift register. The unconsumed bit queue
//   lives in its HIGH word, MSB first; the low word is scratch
//   where the value being read accumulates. d7 counts the
//   queue. Refills load the next big-endian word from the
//   source into the high word via a swap.
//
// The original reads and writes without bounds checks, like
// everything on the Genesis; the port adds them and fails
// cleanly instead of overrunning.
struct BitStream {
  const uint8_t* src;
  size_t srcSize;
  size_t pos = 0;      // a0, as a byte offset
  uint32_t d1 = 0;     // bit buffer
  int d7 = 0;          // bits-in-queue counter (dbra-style)
  bool overrun = false;

  uint16_t NextWord() {
    if (pos + 2 > srcSize) {
      overrun = true;
      return 0;
    }
    const uint16_t w = static_cast<uint16_t>((src[pos] << 8) | src[pos + 1]);
    pos += 2;
    return w;
  }
  static uint32_t Rol32(uint32_t v, int k) {
    k &= 31;
    return k ? static_cast<uint32_t>((v << k) | (v >> (32 - k))) : v;
  }
  static uint32_t Swap(uint32_t v) { return (v << 16) | (v >> 16); }

  // The refill inside the main loop (20E2): load a word, swap
  // it into the high half, 15 on the counter (the 16th bit is
  // consumed by the read that follows).
  void RefillMain() {
    d1 = (d1 & 0xffff0000u) | NextWord();
    d1 = Swap(d1);
    d7 = 15;
  }
  // One bit, with the loop head's dbra: decrement the counter,
  // refill when it underflows to -1, then clear the low word,
  // roll once, and the bit is bit 0 of the low word.
  int HeadBit() {
    d7 = (d7 - 1) & 0xffff;
    if (d7 == 0xffff) RefillMain();
    d1 &= 0xffff0000u;
    d1 = Rol32(d1, 1);
    return static_cast<int>(d1 & 0xffff);
  }
  // getbits (2168): read n bits into the low word.
  uint16_t GetBits(int n) {
    d1 &= 0xffff0000u;
    if (d7 < n) {
      if (d7 != 0) {
        d1 = Rol32(d1, d7);
        n -= d7;
      }
      d1 = Swap(d1);
      d1 = (d1 & 0xffff0000u) | NextWord();
      d1 = Swap(d1);
      d7 = 16;
    }
    d1 = Rol32(d1, n);
    d7 -= n;
    return static_cast<uint16_t>(d1 & 0xffff);
  }
};

}  // namespace

int DecompressSwd(const uint8_t* src, size_t srcSize, uint8_t* dst,
                  size_t dstCapacity) {
  BitStream bs{src, srcSize};
  size_t out = 0;
  while (true) {
    if (bs.HeadBit() == 0) {
      // Literal: 8 bits straight to the output.
      const uint16_t v = bs.GetBits(8);
      if (bs.overrun || out >= dstCapacity) return -1;
      dst[out++] = static_cast<uint8_t>(v);
      continue;
    }
    // Match. Length tiers: a second 0 bit means length 2;
    // otherwise escape chains of 2, 4 and 8 bits extend it.
    int length;
    if (bs.HeadBit() == 0) {
      length = 2;
    } else {
      uint16_t v = bs.GetBits(2);
      if (v != 0) {
        length = 2 + v;
      } else {
        v = bs.GetBits(4);
        if (v != 0) {
          length = 5 + v;
        } else {
          v = bs.GetBits(8);
          if (v == 0) return static_cast<int>(out);  // end of stream
          length = 20 + v;
        }
      }
    }
    // Offset: a 2-bit class, then class-width bits plus a base.
    size_t offset;
    switch (bs.GetBits(2)) {
      case 0: offset = bs.GetBits(5) + 1; break;
      case 1: offset = bs.GetBits(7) + 0x21; break;
      case 2: offset = bs.GetBits(9) + 0xa1; break;
      default: offset = bs.GetBits(10) + 0x2a1; break;
    }
    if (bs.overrun || offset == 0 || offset > out ||
        out + static_cast<size_t>(length) > dstCapacity)
      return -1;
    const size_t start = out - offset;
    for (int i = 0; i < length; ++i) {
      dst[out] = dst[start + static_cast<size_t>(i)];
      ++out;
    }
  }
}

}  // namespace openstallone
