// z80.cpp — Z80 CPU core. See z80.h for the design notes.
//
// Written from the Z80's documented behaviour: opcode map, flag
// rules (including the awkward ones — CP takes bits 5/3 from the
// operand, LDI/CPI derive them from A+data style sums, BIT takes
// them from the operand or the high byte of the address) and the
// standard published T-state table.

#include "z80.h"

#include <array>

namespace openstallone::audio {
namespace {

// Flag bit positions in F.
constexpr uint8_t kS = 0x80;   // sign
constexpr uint8_t kZ = 0x40;   // zero
constexpr uint8_t kY = 0x20;   // bit 5 of the result (or operand)
constexpr uint8_t kH = 0x10;   // half carry
constexpr uint8_t kX = 0x08;   // bit 3 of the result (or operand)
constexpr uint8_t kPV = 0x04;  // parity / overflow
constexpr uint8_t kN = 0x02;   // subtract
constexpr uint8_t kC = 0x01;   // carry

// Even-parity lookup: entry is kPV when the byte has even parity.
constexpr std::array<uint8_t, 256> kParity = [] {
  std::array<uint8_t, 256> t{};
  for (int i = 0; i < 256; ++i) {
    int bits = 0;
    for (int b = 0; b < 8; ++b) bits += (i >> b) & 1;
    t[static_cast<size_t>(i)] = (bits % 2 == 0) ? kPV : uint8_t{0};
  }
  return t;
}();

// S, Z and bits 5/3 of a value — the common core of most flag writes.
constexpr uint8_t Sz53(uint8_t v) {
  return static_cast<uint8_t>((v & kS) | (v == 0 ? kZ : 0) | (v & (kY | kX)));
}
// Sz53 plus parity in the PV position (logic ops, CB shifts, ...).
uint8_t Sz53Parity(uint8_t v) { return static_cast<uint8_t>(Sz53(v) | kParity[v]); }

}  // namespace

// ---------------------------------------------------------------------
// Register-pair and operand helpers
// ---------------------------------------------------------------------

uint16_t Z80::GetRR(int rr) const {
  switch (rr & 3) {
    case 0: return GetBC();
    case 1: return GetDE();
    case 2: return GetHL();
    default: return sp_;
  }
}

void Z80::SetRR(int rr, uint16_t v) {
  switch (rr & 3) {
    case 0: SetBC(v); break;
    case 1: SetDE(v); break;
    case 2: SetHL(v); break;
    default: sp_ = v; break;
  }
}

uint16_t Z80::GetRRp(int rr) const {
  if ((rr & 3) == 3) return static_cast<uint16_t>((a_ << 8) | f_);
  return GetRR(rr);
}

void Z80::SetRRp(int rr, uint16_t v) {
  if ((rr & 3) == 3) {
    a_ = static_cast<uint8_t>(v >> 8);
    f_ = static_cast<uint8_t>(v);
    return;
  }
  SetRR(rr, v);
}

uint8_t Z80::GetR(int r) const {
  switch (r & 7) {
    case 0: return b_;
    case 1: return c_;
    case 2: return d_;
    case 3: return e_;
    case 4: return h_;
    case 5: return l_;
    case 6: return Rd(GetHL());
    default: return a_;
  }
}

void Z80::SetR(int r, uint8_t v) {
  switch (r & 7) {
    case 0: b_ = v; break;
    case 1: c_ = v; break;
    case 2: d_ = v; break;
    case 3: e_ = v; break;
    case 4: h_ = v; break;
    case 5: l_ = v; break;
    case 6: Wr(GetHL(), v); break;
    default: a_ = v; break;
  }
}

uint8_t Z80::GetRIdx(uint16_t idx, int r) const {
  switch (r & 7) {
    case 4: return static_cast<uint8_t>(idx >> 8);   // IXH / IYH
    case 5: return static_cast<uint8_t>(idx);        // IXL / IYL
    default: return GetR(r);                         // r==6 never reaches here
  }
}

void Z80::SetRIdx(uint16_t& idx, int r, uint8_t v) {
  switch (r & 7) {
    case 4: idx = static_cast<uint16_t>((idx & 0x00FF) | (v << 8)); break;
    case 5: idx = static_cast<uint16_t>((idx & 0xFF00) | v); break;
    default: SetR(r, v); break;                      // r==6 never reaches here
  }
}

bool Z80::Cond(int cc) const {
  switch (cc & 7) {
    case 0: return !(f_ & kZ);   // NZ
    case 1: return (f_ & kZ);    // Z
    case 2: return !(f_ & kC);   // NC
    case 3: return (f_ & kC);    // C
    case 4: return !(f_ & kPV);  // PO
    case 5: return (f_ & kPV);   // PE
    case 6: return !(f_ & kS);   // P
    default: return (f_ & kS);   // M
  }
}

// ---------------------------------------------------------------------
// ALU helpers — every flag computed exactly as documented.
// ---------------------------------------------------------------------

uint8_t Z80::Add8(uint8_t x, uint8_t y, bool carryIn) {
  const int c = carryIn ? 1 : 0;
  const int res = x + y + c;
  const uint8_t r8 = static_cast<uint8_t>(res);
  uint8_t nf = Sz53(r8);
  if (((x & 0xF) + (y & 0xF) + c) > 0xF) nf |= kH;
  // Overflow: operands of like sign producing a result of unlike sign.
  if ((~(x ^ y) & (x ^ r8)) & 0x80) nf |= kPV;
  if (res > 0xFF) nf |= kC;
  f_ = nf;  // N = 0
  return r8;
}

uint8_t Z80::Sub8(uint8_t x, uint8_t y, bool carryIn, bool isCp) {
  const int c = carryIn ? 1 : 0;
  const int res = x - y - c;
  const uint8_t r8 = static_cast<uint8_t>(res);
  uint8_t nf = static_cast<uint8_t>(kN | (r8 & kS) | (r8 == 0 ? kZ : 0));
  // CP is the odd one out: bits 5/3 come from the operand, not the
  // (discarded) result.
  nf |= isCp ? (y & (kY | kX)) : (r8 & (kY | kX));
  if ((x & 0xF) - (y & 0xF) - c < 0) nf |= kH;
  // Overflow: operands of unlike sign, result sign differs from x.
  if (((x ^ y) & (x ^ r8)) & 0x80) nf |= kPV;
  if (res < 0) nf |= kC;
  f_ = nf;
  return r8;
}

uint8_t Z80::Inc8(uint8_t v) {
  const uint8_t r8 = static_cast<uint8_t>(v + 1);
  uint8_t nf = static_cast<uint8_t>((f_ & kC) | Sz53(r8));
  if ((r8 & 0xF) == 0) nf |= kH;      // carry out of bit 3
  if (v == 0x7F) nf |= kPV;           // 0x7F -> 0x80 overflows
  f_ = nf;                            // N = 0
  return r8;
}

uint8_t Z80::Dec8(uint8_t v) {
  const uint8_t r8 = static_cast<uint8_t>(v - 1);
  uint8_t nf = static_cast<uint8_t>((f_ & kC) | kN | Sz53(r8));
  if ((r8 & 0xF) == 0xF) nf |= kH;    // borrow into bit 3
  if (v == 0x80) nf |= kPV;           // 0x80 -> 0x7F overflows
  f_ = nf;
  return r8;
}

// ADD HL,rr / ADD IX,rr: S, Z and PV are preserved; H is the carry
// out of bit 11, C out of bit 15, bits 5/3 from the high result byte.
uint16_t Z80::Add16(uint16_t x, uint16_t y) {
  const int res = x + y;
  const uint16_t r16 = static_cast<uint16_t>(res);
  uint8_t nf = static_cast<uint8_t>(f_ & (kS | kZ | kPV));
  nf |= static_cast<uint8_t>((r16 >> 8) & (kY | kX));
  if (((x & 0xFFF) + (y & 0xFFF)) > 0xFFF) nf |= kH;
  if (res > 0xFFFF) nf |= kC;
  f_ = nf;  // N = 0
  return r16;
}

uint16_t Z80::Adc16(uint16_t x, uint16_t y) {
  const int c = (f_ & kC) ? 1 : 0;
  const int res = x + y + c;
  const uint16_t r16 = static_cast<uint16_t>(res);
  // Z comes from the full 16-bit result, not Sz53's high-byte test.
  uint8_t nf = static_cast<uint8_t>(Sz53(static_cast<uint8_t>(r16 >> 8)) & ~kZ);
  if (r16 == 0) nf |= kZ;
  if (((x & 0xFFF) + (y & 0xFFF) + c) > 0xFFF) nf |= kH;
  if ((~(x ^ y) & (x ^ r16)) & 0x8000) nf |= kPV;
  if (res > 0xFFFF) nf |= kC;
  f_ = nf;  // N = 0
  return r16;
}

uint16_t Z80::Sbc16(uint16_t x, uint16_t y) {
  const int c = (f_ & kC) ? 1 : 0;
  const int res = x - y - c;
  const uint16_t r16 = static_cast<uint16_t>(res);
  uint8_t nf = static_cast<uint8_t>(kN | (Sz53(static_cast<uint8_t>(r16 >> 8)) & ~kZ));
  if (r16 == 0) nf |= kZ;
  if (static_cast<int>(x & 0xFFF) - static_cast<int>(y & 0xFFF) - c < 0) nf |= kH;
  if (((x ^ y) & (x ^ r16)) & 0x8000) nf |= kPV;
  if (res < 0) nf |= kC;
  f_ = nf;
  return r16;
}

void Z80::AluOp(int which, uint8_t v) {
  switch (which & 7) {
    case 0: a_ = Add8(a_, v, false); break;
    case 1: a_ = Add8(a_, v, (f_ & kC) != 0); break;
    case 2: a_ = Sub8(a_, v, false, false); break;
    case 3: a_ = Sub8(a_, v, (f_ & kC) != 0, false); break;
    case 4:  // AND: H set, PV = parity
      a_ = static_cast<uint8_t>(a_ & v);
      f_ = static_cast<uint8_t>(Sz53Parity(a_) | kH);
      break;
    case 5:  // XOR
      a_ = static_cast<uint8_t>(a_ ^ v);
      f_ = Sz53Parity(a_);
      break;
    case 6:  // OR
      a_ = static_cast<uint8_t>(a_ | v);
      f_ = Sz53Parity(a_);
      break;
    default:  // CP: result discarded, bits 5/3 from the operand
      Sub8(a_, v, false, true);
      break;
  }
}

// DAA — decimal adjust after BCD addition/subtraction. The
// correction and flag rules follow the documented algorithm.
void Z80::DoDaa() {
  const uint8_t a = a_;
  const bool n = (f_ & kN) != 0;
  const bool h = (f_ & kH) != 0;
  bool c = (f_ & kC) != 0;
  uint8_t corr = 0;
  if (h || (a & 0x0F) > 9) corr |= 0x06;
  if (c || a > 0x99) {
    corr |= 0x60;
    c = true;
  }
  const uint8_t r8 = n ? static_cast<uint8_t>(a - corr)
                       : static_cast<uint8_t>(a + corr);
  uint8_t nf = static_cast<uint8_t>((f_ & kN) | Sz53Parity(r8));
  if (((a ^ corr ^ r8) & 0x10) != 0) nf |= kH;
  if (c) nf |= kC;
  f_ = nf;
  a_ = r8;
}

void Z80::DoRrd() {
  const uint16_t hl = GetHL();
  const uint8_t m = Rd(hl);
  Wr(hl, static_cast<uint8_t>(((a_ & 0x0F) << 4) | (m >> 4)));
  a_ = static_cast<uint8_t>((a_ & 0xF0) | (m & 0x0F));
  f_ = static_cast<uint8_t>((f_ & kC) | Sz53Parity(a_));
}

void Z80::DoRld() {
  const uint16_t hl = GetHL();
  const uint8_t m = Rd(hl);
  Wr(hl, static_cast<uint8_t>((m << 4) | (a_ & 0x0F)));
  a_ = static_cast<uint8_t>((a_ & 0xF0) | (m >> 4));
  f_ = static_cast<uint8_t>((f_ & kC) | Sz53Parity(a_));
}

// ---------------------------------------------------------------------
// Core control: reset, interrupt acceptance, the run loop
// ---------------------------------------------------------------------

void Z80::Reset() {
  a_ = f_ = b_ = c_ = d_ = e_ = h_ = l_ = 0;
  a2_ = f2_ = b2_ = c2_ = d2_ = e2_ = h2_ = l2_ = 0;
  ix_ = iy_ = sp_ = pc_ = 0;
  i_ = r_ = 0;
  im_ = 0;
  iff1_ = iff2_ = false;
  halted_ = false;
  irqLine_ = false;
  nmiPending_ = false;
  inhibit_ = false;
}

void Z80::SetIrq(bool asserted) { irqLine_ = asserted; }

void Z80::PulseNmi() { nmiPending_ = true; }

int Z80::AcceptInterrupt() {
  halted_ = false;
  IncRefresh();  // the acknowledge cycle performs a refresh
  iff1_ = iff2_ = false;
  if (onIrqAccept) onIrqAccept();
  Push16(pc_);
  if (im_ == 2) {
    // Bus byte assumed 0xFF (pulled up); table entries are word
    // aligned, so the low bit is masked off.
    const uint16_t vecAddr =
        static_cast<uint16_t>(((i_ << 8) | 0xFF) & 0xFFFE);
    pc_ = Rd16(vecAddr);
    return 19;
  }
  // IM 1 vectors to 0x38; IM 0 is treated identically (RST 38h),
  // which is what a device that puts nothing on the bus produces
  // when the bus floats at 0xFF... an RST 38h opcode is 0xFF.
  pc_ = 0x38;
  return 13;
}

int Z80::AcceptNmi() {
  halted_ = false;
  iff2_ = iff1_;
  iff1_ = false;
  Push16(pc_);
  pc_ = 0x66;
  return 11;
}

int Z80::Run(int budget) {
  if (budget <= 0) return 0;
  int total = 0;
  while (total < budget) {
    // Instruction boundary: NMI first (it ignores IFF and the EI
    // inhibit), then the maskable IRQ if the EI delay has expired.
    if (nmiPending_) {
      nmiPending_ = false;
      total += AcceptNmi();
    } else if (irqLine_ && iff1_ && !inhibit_) {
      total += AcceptInterrupt();
    }
    inhibit_ = false;  // the EI inhibit lasts exactly one boundary
    total += Step();
  }
  return total;
}

int Z80::Step() {
  if (halted_) {
    // HALT re-executes as an internal NOP: 4 T-states, one refresh,
    // PC stays put (it already points past the HALT opcode, which is
    // exactly where execution must resume after an interrupt).
    IncRefresh();
    return 4;
  }
  const uint8_t op = FetchOpcode();
  switch (op) {
    case 0xCB: return ExecCB();
    case 0xDD: return ExecPrefix(0);
    case 0xED: return ExecED();
    case 0xFD: return ExecPrefix(1);
    default: return ExecBase(op);
  }
}

// ---------------------------------------------------------------------
// Main opcode map. Pattern-decoded groups first (LD r,r', ALU A,r,
// the rr/INC r/LD r,n families, conditional branches, RST), then the
// one-off opcodes. Cycle counts are the standard published T-states.
// ---------------------------------------------------------------------

int Z80::ExecBase(uint8_t op) {
  // LD r,r' — 0x40..0x7F, except 0x76 (HALT).
  if ((op & 0xC0) == 0x40 && op != 0x76) {
    const int dst = (op >> 3) & 7;
    const int src = op & 7;
    SetR(dst, GetR(src));
    return (dst == 6 || src == 6) ? 7 : 4;
  }
  // ALU A,r — 0x80..0xBF.
  if ((op & 0xC0) == 0x80) {
    const int src = op & 7;
    AluOp((op >> 3) & 7, GetR(src));
    return src == 6 ? 7 : 4;
  }
  // LD rr,nn / INC rr / DEC rr / ADD HL,rr — bits 5-4 select the pair.
  if ((op & 0xCF) == 0x01) { SetRR((op >> 4) & 3, Fetch16()); return 10; }
  if ((op & 0xCF) == 0x03) { const int rr = (op >> 4) & 3; SetRR(rr, GetRR(rr) + 1); return 6; }
  if ((op & 0xCF) == 0x0B) { const int rr = (op >> 4) & 3; SetRR(rr, GetRR(rr) - 1); return 6; }
  if ((op & 0xCF) == 0x09) { SetHL(Add16(GetHL(), GetRR((op >> 4) & 3))); return 11; }
  // INC r / DEC r / LD r,n — bits 5-3 select the register.
  if ((op & 0xC7) == 0x04) {
    const int r = (op >> 3) & 7;
    SetR(r, Inc8(GetR(r)));
    return r == 6 ? 11 : 4;
  }
  if ((op & 0xC7) == 0x05) {
    const int r = (op >> 3) & 7;
    SetR(r, Dec8(GetR(r)));
    return r == 6 ? 11 : 4;
  }
  if ((op & 0xC7) == 0x06) {
    const int r = (op >> 3) & 7;
    SetR(r, Fetch());
    return r == 6 ? 10 : 7;
  }
  // RET cc / JP cc / CALL cc / ALU A,n / RST n.
  if ((op & 0xC7) == 0xC0) {
    if (Cond((op >> 3) & 7)) { pc_ = Pop16(); return 11; }
    return 5;
  }
  if ((op & 0xC7) == 0xC2) {
    const uint16_t addr = Fetch16();
    if (Cond((op >> 3) & 7)) pc_ = addr;
    return 10;
  }
  if ((op & 0xC7) == 0xC4) {
    const uint16_t addr = Fetch16();
    if (Cond((op >> 3) & 7)) {
      Push16(pc_);
      pc_ = addr;
      return 17;
    }
    return 10;
  }
  if ((op & 0xC7) == 0xC6) { AluOp((op >> 3) & 7, Fetch()); return 7; }
  if ((op & 0xC7) == 0xC7) {
    Push16(pc_);
    pc_ = static_cast<uint16_t>(op & 0x38);
    return 11;
  }
  // POP / PUSH (pair encoding with AF in slot 3).
  if ((op & 0xCF) == 0xC1) { SetRRp((op >> 4) & 3, Pop16()); return 10; }
  if ((op & 0xCF) == 0xC5) { Push16(GetRRp((op >> 4) & 3)); return 11; }
  // JR cc — conditions NZ, Z, NC, C only.
  if ((op & 0xE7) == 0x20) {
    const int8_t e = static_cast<int8_t>(Fetch());
    if (Cond((op >> 3) & 3)) {
      pc_ = static_cast<uint16_t>(pc_ + e);
      return 12;
    }
    return 7;
  }

  switch (op) {
    case 0x00: return 4;  // NOP
    case 0x02: Wr(GetBC(), a_); return 7;
    case 0x12: Wr(GetDE(), a_); return 7;
    case 0x0A: a_ = Rd(GetBC()); return 7;
    case 0x1A: a_ = Rd(GetDE()); return 7;

    case 0x07: {  // RLCA
      const uint8_t carry = static_cast<uint8_t>(a_ >> 7);
      a_ = static_cast<uint8_t>((a_ << 1) | carry);
      f_ = static_cast<uint8_t>((f_ & (kS | kZ | kPV)) | (a_ & (kY | kX)) | carry);
      return 4;
    }
    case 0x0F: {  // RRCA
      const uint8_t carry = static_cast<uint8_t>(a_ & 1);
      a_ = static_cast<uint8_t>((a_ >> 1) | (carry << 7));
      f_ = static_cast<uint8_t>((f_ & (kS | kZ | kPV)) | (a_ & (kY | kX)) | carry);
      return 4;
    }
    case 0x17: {  // RLA
      const uint8_t carry = static_cast<uint8_t>(a_ >> 7);
      a_ = static_cast<uint8_t>((a_ << 1) | ((f_ & kC) ? 1 : 0));
      f_ = static_cast<uint8_t>((f_ & (kS | kZ | kPV)) | (a_ & (kY | kX)) | carry);
      return 4;
    }
    case 0x1F: {  // RRA
      const uint8_t carry = static_cast<uint8_t>(a_ & 1);
      a_ = static_cast<uint8_t>((a_ >> 1) | ((f_ & kC) ? 0x80 : 0));
      f_ = static_cast<uint8_t>((f_ & (kS | kZ | kPV)) | (a_ & (kY | kX)) | carry);
      return 4;
    }

    case 0x08: {  // EX AF,AF'
      const uint8_t ta = a_, tf = f_;
      a_ = a2_; f_ = f2_; a2_ = ta; f2_ = tf;
      return 4;
    }
    case 0x10: {  // DJNZ
      const int8_t e = static_cast<int8_t>(Fetch());
      if (--b_ != 0) {
        pc_ = static_cast<uint16_t>(pc_ + e);
        return 13;
      }
      return 8;
    }
    case 0x18: {  // JR
      const int8_t e = static_cast<int8_t>(Fetch());
      pc_ = static_cast<uint16_t>(pc_ + e);
      return 12;
    }
    case 0x22: Wr16(Fetch16(), GetHL()); return 16;   // LD (nn),HL
    case 0x2A: SetHL(Rd16(Fetch16())); return 16;     // LD HL,(nn)
    case 0x27: DoDaa(); return 4;
    case 0x2F:  // CPL
      a_ = static_cast<uint8_t>(~a_);
      f_ = static_cast<uint8_t>((f_ & (kS | kZ | kPV | kC)) | kH | kN |
                                 (a_ & (kY | kX)));
      return 4;
    case 0x32: Wr(Fetch16(), a_); return 13;          // LD (nn),A
    case 0x3A: a_ = Rd(Fetch16()); return 13;         // LD A,(nn)
    case 0x37:  // SCF
      f_ = static_cast<uint8_t>((f_ & (kS | kZ | kPV)) | (a_ & (kY | kX)) | kC);
      return 4;
    case 0x3F: {  // CCF
      const bool oldC = (f_ & kC) != 0;
      f_ = static_cast<uint8_t>((f_ & (kS | kZ | kPV)) | (a_ & (kY | kX)) |
                                 (oldC ? kH : kC));
      return 4;
    }
    case 0x76: halted_ = true; return 4;              // HALT

    case 0xC3: pc_ = Fetch16(); return 10;            // JP nn
    case 0xC9: pc_ = Pop16(); return 10;              // RET
    case 0xCD: {                                      // CALL nn
      const uint16_t addr = Fetch16();
      Push16(pc_);
      pc_ = addr;
      return 17;
    }
    case 0xD3: {  // OUT (n),A
      const uint16_t port = static_cast<uint16_t>((a_ << 8) | Fetch());
      PortOut(port, a_);
      return 11;
    }
    case 0xDB: {  // IN A,(n)
      const uint16_t port = static_cast<uint16_t>((a_ << 8) | Fetch());
      a_ = PortIn(port);
      return 11;
    }
    case 0xD9: {  // EXX
      uint8_t t;
      t = b_; b_ = b2_; b2_ = t;
      t = c_; c_ = c2_; c2_ = t;
      t = d_; d_ = d2_; d2_ = t;
      t = e_; e_ = e2_; e2_ = t;
      t = h_; h_ = h2_; h2_ = t;
      t = l_; l_ = l2_; l2_ = t;
      return 4;
    }
    case 0xE3: {  // EX (SP),HL
      const uint16_t t = Rd16(sp_);
      Wr16(sp_, GetHL());
      SetHL(t);
      return 19;
    }
    case 0xE9: pc_ = GetHL(); return 4;               // JP (HL)
    case 0xEB: {                                      // EX DE,HL
      const uint16_t t = GetDE();
      SetDE(GetHL());
      SetHL(t);
      return 4;
    }
    case 0xF3:  // DI
      iff1_ = iff2_ = false;
      inhibit_ = false;
      return 4;
    case 0xF9: sp_ = GetHL(); return 6;               // LD SP,HL
    case 0xFB:  // EI
      iff1_ = iff2_ = true;
      inhibit_ = true;  // IRQ not accepted until after the next instruction
      return 4;

    default:
      // Unreachable for the documented map (CB/DD/ED/FD are routed
      // by Step, everything else is decoded above). Treat as NOP.
      return 4;
  }
}

// ---------------------------------------------------------------------
// CB prefix: rotates/shifts, BIT/RES/SET. One shared shift routine;
// the flag rules differ per group (shifts set S/Z/PV from the
// result, BIT has its own rules, RES/SET touch no flags).
// ---------------------------------------------------------------------

namespace {

// kind: 0=RLC 1=RRC 2=RL 3=RR 4=SLA 5=SRA 6=SLL 7=SRL.
// Returns the shifted value; carryOut receives the ejected bit.
uint8_t ShiftOp(int kind, uint8_t v, bool carryIn, bool& carryOut) {
  switch (kind & 7) {
    case 0:  // RLC
      carryOut = (v >> 7) != 0;
      return static_cast<uint8_t>((v << 1) | (v >> 7));
    case 1:  // RRC
      carryOut = (v & 1) != 0;
      return static_cast<uint8_t>((v >> 1) | (v << 7));
    case 2:  // RL
      carryOut = (v >> 7) != 0;
      return static_cast<uint8_t>((v << 1) | (carryIn ? 1 : 0));
    case 3:  // RR
      carryOut = (v & 1) != 0;
      return static_cast<uint8_t>((v >> 1) | (carryIn ? 0x80 : 0));
    case 4:  // SLA
      carryOut = (v >> 7) != 0;
      return static_cast<uint8_t>(v << 1);
    case 5:  // SRA
      carryOut = (v & 1) != 0;
      return static_cast<uint8_t>((v >> 1) | (v & 0x80));
    case 6:  // SLL (undocumented): SLA with bit 0 set
      carryOut = (v >> 7) != 0;
      return static_cast<uint8_t>((v << 1) | 1);
    default:  // SRL
      carryOut = (v & 1) != 0;
      return static_cast<uint8_t>(v >> 1);
  }
}

}  // namespace

int Z80::ExecCB() {
  const uint8_t op = FetchOpcode();
  const int group = op >> 6;
  const int r = op & 7;

  if (group == 1) {  // BIT n,r
    const int bit = (op >> 3) & 7;
    const uint8_t v = GetR(r);
    uint8_t nf = static_cast<uint8_t>((f_ & kC) | kH);
    if (((v >> bit) & 1) == 0) nf |= kZ | kPV;
    if (bit == 7 && (v & 0x80)) nf |= kS;
    // Bits 5/3: from the operand for registers; for (HL) they come
    // from the high byte of the address (the internal MEMPTR bus).
    nf |= (r == 6) ? static_cast<uint8_t>((GetHL() >> 8) & (kY | kX))
                   : (v & (kY | kX));
    f_ = nf;  // N = 0
    return r == 6 ? 12 : 8;
  }

  if (group == 0) {  // rotates / shifts
    bool carryOut = false;
    const uint8_t res = ShiftOp((op >> 3) & 7, GetR(r), (f_ & kC) != 0, carryOut);
    SetR(r, res);
    f_ = static_cast<uint8_t>(Sz53Parity(res) | (carryOut ? kC : 0));
    return r == 6 ? 15 : 8;
  }

  // RES (group 2) / SET (group 3): no flags affected.
  const int bit = (op >> 3) & 7;
  uint8_t v = GetR(r);
  if (group == 2)
    v = static_cast<uint8_t>(v & ~(1 << bit));
  else
    v = static_cast<uint8_t>(v | (1 << bit));
  SetR(r, v);
  return r == 6 ? 15 : 8;
}

// DD CB / FD CB: displacement byte first, then the opcode byte —
// which is a plain memory read, NOT an M1 fetch (R advances only
// for the DD/FD and CB fetches). Non-BIT results are also copied
// into the register named by the low 3 bits when it isn't 6.
int Z80::ExecDDCB(uint16_t idx) {
  const int8_t disp = static_cast<int8_t>(Fetch());
  const uint16_t eff = static_cast<uint16_t>(idx + disp);
  const uint8_t op = Rd(pc_++);  // not an opcode fetch: no refresh
  const int group = op >> 6;
  const int r = op & 7;

  if (group == 1) {  // BIT n,(IX+d): bits 5/3 from the address high byte
    const int bit = (op >> 3) & 7;
    const uint8_t v = Rd(eff);
    uint8_t nf = static_cast<uint8_t>((f_ & kC) | kH |
                                      ((eff >> 8) & (kY | kX)));
    if (((v >> bit) & 1) == 0) nf |= kZ | kPV;
    if (bit == 7 && (v & 0x80)) nf |= kS;
    f_ = nf;
    return 20;
  }

  uint8_t v = Rd(eff);
  if (group == 0) {
    bool carryOut = false;
    v = ShiftOp((op >> 3) & 7, v, (f_ & kC) != 0, carryOut);
    f_ = static_cast<uint8_t>(Sz53Parity(v) | (carryOut ? kC : 0));
  } else if (group == 2) {
    v = static_cast<uint8_t>(v & ~(1 << ((op >> 3) & 7)));
  } else {
    v = static_cast<uint8_t>(v | (1 << ((op >> 3) & 7)));
  }
  Wr(eff, v);
  if (r != 6) SetR(r, v);  // the DDCB register-copy behaviour
  return 23;
}

// ---------------------------------------------------------------------
// ED prefix. The 0x40..0x7F quadrant decodes by low bits; the block
// instructions live at 0xA0..0xBB; everything else documented is a
// single opcode, and undocumented ED opcodes execute as NOPs (8
// T-states). Block repeats re-execute the instruction (PC steps
// back over the ED+opcode pair), so interrupts are honoured
// between iterations, as on hardware: 21 T-states per repeated
// iteration, 16 for the final one.
// ---------------------------------------------------------------------

namespace {

// Block I/O flag rules (the documented "k" formulas): after the
// transfer, S/Z/bits 5/3 come from the decremented B, N is bit 7 of
// the transferred byte, H and C come from a sum involving the byte
// and the port/loop registers, and PV is the parity of
// ((sum & 7) XOR B).
uint8_t BlockIoFlags(uint8_t bAfter, uint8_t data, int sum) {
  uint8_t nf = Sz53(bAfter);
  if (data & 0x80) nf |= kN;
  if (sum > 0xFF) nf |= kH | kC;
  if (kParity[static_cast<uint8_t>((sum & 7) ^ bAfter)]) nf |= kPV;
  return nf;
}

}  // namespace

int Z80::ExecED() {
  const uint8_t op = FetchOpcode();

  // Block instructions.
  switch (op) {
    case 0xA0: case 0xA8: case 0xB0: case 0xB8: {  // LDI/LDD/LDIR/LDDR
      const bool down = (op & 0x08) != 0;
      const uint8_t data = Rd(GetHL());
      Wr(GetDE(), data);
      const int step = down ? -1 : 1;
      SetHL(static_cast<uint16_t>(GetHL() + step));
      SetDE(static_cast<uint16_t>(GetDE() + step));
      const uint16_t bc = static_cast<uint16_t>(GetBC() - 1);
      SetBC(bc);
      uint8_t nf = static_cast<uint8_t>(f_ & (kS | kZ | kC));
      const uint8_t t = static_cast<uint8_t>(a_ + data);
      if (t & 0x02) nf |= kY;
      if (t & 0x08) nf |= kX;
      if (bc != 0) nf |= kPV;
      f_ = nf;  // H = N = 0
      if ((op & 0x10) && bc != 0) {  // repeating form, condition holds
        pc_ = static_cast<uint16_t>(pc_ - 2);
        return 21;
      }
      return 16;
    }
    case 0xA1: case 0xA9: case 0xB1: case 0xB9: {  // CPI/CPD/CPIR/CPDR
      const bool down = (op & 0x08) != 0;
      const uint8_t v = Rd(GetHL());
      const uint8_t sub = static_cast<uint8_t>(a_ - v);
      const bool half = (a_ & 0xF) < (v & 0xF);
      SetHL(static_cast<uint16_t>(GetHL() + (down ? -1 : 1)));
      const uint16_t bc = static_cast<uint16_t>(GetBC() - 1);
      SetBC(bc);
      uint8_t nf = static_cast<uint8_t>((f_ & kC) | kN);
      nf |= (sub & kS) | (sub == 0 ? kZ : 0) | (half ? kH : 0);
      if (bc != 0) nf |= kPV;
      // Bits 5/3 come from A - (HL) - halfborrow.
      const uint8_t t = static_cast<uint8_t>(sub - (half ? 1 : 0));
      if (t & 0x02) nf |= kY;
      if (t & 0x08) nf |= kX;
      f_ = nf;
      if ((op & 0x10) && bc != 0 && !(nf & kZ)) {
        pc_ = static_cast<uint16_t>(pc_ - 2);
        return 21;
      }
      return 16;
    }
    case 0xA2: case 0xAA: case 0xB2: case 0xBA: {  // INI/IND/INIR/INDR
      const bool down = (op & 0x08) != 0;
      // B is decremented first; the port address uses the new B.
      b_ = static_cast<uint8_t>(b_ - 1);
      const uint8_t v = PortIn(GetBC());
      Wr(GetHL(), v);
      SetHL(static_cast<uint16_t>(GetHL() + (down ? -1 : 1)));
      f_ = BlockIoFlags(b_, v, v + ((c_ + (down ? -1 : 1)) & 0xFF));
      if ((op & 0x10) && b_ != 0) {
        pc_ = static_cast<uint16_t>(pc_ - 2);
        return 21;
      }
      return 16;
    }
    case 0xA3: case 0xAB: case 0xB3: case 0xBB: {  // OUTI/OUTD/OTIR/OTDR
      const bool down = (op & 0x08) != 0;
      const uint8_t v = Rd(GetHL());
      PortOut(GetBC(), v);  // port uses B before its decrement
      SetHL(static_cast<uint16_t>(GetHL() + (down ? -1 : 1)));
      b_ = static_cast<uint8_t>(b_ - 1);
      f_ = BlockIoFlags(b_, v, v + l_);
      if ((op & 0x10) && b_ != 0) {
        pc_ = static_cast<uint16_t>(pc_ - 2);
        return 21;
      }
      return 16;
    }
    default: break;
  }

  // The 0x40..0x7F quadrant.
  if (op >= 0x40 && op < 0x80) {
    const int sub = op & 7;
    const int r = (op >> 3) & 7;
    const int rr = (op >> 4) & 3;
    switch (sub) {
      case 0: {  // IN r,(C) — r==6 is the flags-only IN (C)
        const uint8_t v = PortIn(GetBC());
        if (r != 6) SetR(r, v);
        f_ = static_cast<uint8_t>((f_ & kC) | Sz53Parity(v));
        return 12;
      }
      case 1:  // OUT (C),r — r==6 outputs 0
        PortOut(GetBC(), r == 6 ? uint8_t{0} : GetR(r));
        return 12;
      case 2:  // SBC HL,rr (x2/xA pattern: bit 3 set = ADC)
        if (op & 0x08)
          SetHL(Adc16(GetHL(), GetRR(rr)));
        else
          SetHL(Sbc16(GetHL(), GetRR(rr)));
        return 15;
      case 3: {  // LD (nn),rr / LD rr,(nn) — bit 3 set = load
        const uint16_t addr = Fetch16();
        if (op & 0x08)
          SetRR(rr, Rd16(addr));
        else
          Wr16(addr, GetRR(rr));
        return 20;
      }
      case 4:  // NEG (all encodings in this column)
        a_ = Sub8(0, a_, false, false);
        return 8;
      case 5:  // RETI (0x4D) / RETN (all other encodings)
        pc_ = Pop16();
        iff1_ = iff2_;  // both restore IFF1 from IFF2 on the CPU
        return 14;
      case 6:  // IM n — encodings: x6/xE with the mode by address
        switch (op) {
          case 0x46: case 0x4E: case 0x66: case 0x6E: im_ = 0; break;
          case 0x56: case 0x76: im_ = 1; break;
          default: im_ = 2; break;  // 0x5E, 0x7E
        }
        return 8;
      default:  // sub == 7: LD I/R group and RRD/RLD
        switch (op) {
          case 0x47: i_ = a_; return 9;
          case 0x4F: r_ = a_; return 9;
          case 0x57:
            a_ = i_;
            f_ = static_cast<uint8_t>((f_ & kC) | Sz53(a_) | (iff2_ ? kPV : 0));
            return 9;
          case 0x5F:
            a_ = r_;
            f_ = static_cast<uint8_t>((f_ & kC) | Sz53(a_) | (iff2_ ? kPV : 0));
            return 9;
          case 0x67: DoRrd(); return 18;
          case 0x6F: DoRld(); return 18;
          default: return 8;  // undefined: NOP
        }
    }
  }

  return 8;  // every other ED opcode is an undocumented NOP
}

// ---------------------------------------------------------------------
// DD / FD prefixes. A second DD/FD replaces the first (each extra
// prefix costs 4 T-states); DD/FD before ED is ignored (ditto);
// before CB it forms the combined (IX+d) opcodes. Otherwise the
// opcode runs through ExecIndexed, which substitutes the index
// register where the base map uses HL — with the hardware rule
// that when (IX+d) is one operand of an LD, the other operand
// uses the real H/L, not the index halves.
// ---------------------------------------------------------------------

int Z80::ExecPrefix(int sel) {
  const uint8_t op = FetchOpcode();
  if (op == 0xDD) return 4 + ExecPrefix(0);
  if (op == 0xFD) return 4 + ExecPrefix(1);
  if (op == 0xCB) return ExecDDCB(sel ? iy_ : ix_);
  if (op == 0xED) return 4 + ExecED();
  return ExecIndexed(sel, op);
}

int Z80::ExecIndexed(int sel, uint8_t op) {
  uint16_t& idx = sel ? iy_ : ix_;

  // ADD idx,rr
  if ((op & 0xCF) == 0x09) {
    const int rr = (op >> 4) & 3;
    idx = Add16(idx, rr == 2 ? idx : GetRR(rr));
    return 15;
  }
  // INC/DEC idxH/idxL and LD idxH/idxL,n.
  if ((op & 0xC7) == 0x04 && (op == 0x24 || op == 0x2C)) {
    if (op == 0x24)
      idx = static_cast<uint16_t>((idx & 0x00FF) | (Inc8(static_cast<uint8_t>(idx >> 8)) << 8));
    else
      idx = static_cast<uint16_t>((idx & 0xFF00) | Inc8(static_cast<uint8_t>(idx)));
    return 8;
  }
  if ((op & 0xC7) == 0x05 && (op == 0x25 || op == 0x2D)) {
    if (op == 0x25)
      idx = static_cast<uint16_t>((idx & 0x00FF) | (Dec8(static_cast<uint8_t>(idx >> 8)) << 8));
    else
      idx = static_cast<uint16_t>((idx & 0xFF00) | Dec8(static_cast<uint8_t>(idx)));
    return 8;
  }
  if ((op & 0xC7) == 0x06 && (op == 0x26 || op == 0x2E)) {
    const uint8_t n = Fetch();
    if (op == 0x26)
      idx = static_cast<uint16_t>((idx & 0x00FF) | (n << 8));
    else
      idx = static_cast<uint16_t>((idx & 0xFF00) | n);
    return 11;
  }
  // LD r,r' with the (IX+d) operand rule.
  if ((op & 0xC0) == 0x40 && op != 0x76) {
    const int dst = (op >> 3) & 7;
    const int src = op & 7;
    if (dst == 6 || src == 6) {
      const int8_t d = static_cast<int8_t>(Fetch());
      const uint16_t eff = static_cast<uint16_t>(idx + d);
      const uint8_t v = (src == 6) ? Rd(eff) : GetR(src);  // real H/L here
      if (dst == 6)
        Wr(eff, v);
      else
        SetR(dst, v);
      return 19;
    }
    SetRIdx(idx, dst, GetRIdx(idx, src));
    return 8;
  }
  // ALU A,r — r==6 is (IX+d), 4/5 are the index halves.
  if ((op & 0xC0) == 0x80) {
    const int src = op & 7;
    if (src == 6) {
      const int8_t d = static_cast<int8_t>(Fetch());
      AluOp((op >> 3) & 7, Rd(static_cast<uint16_t>(idx + d)));
      return 19;
    }
    AluOp((op >> 3) & 7, GetRIdx(idx, src));
    return 8;
  }

  switch (op) {
    case 0x21: idx = Fetch16(); return 14;                       // LD idx,nn
    case 0x22: Wr16(Fetch16(), idx); return 20;                  // LD (nn),idx
    case 0x23: idx = static_cast<uint16_t>(idx + 1); return 10;  // INC idx
    case 0x2A: idx = Rd16(Fetch16()); return 20;                 // LD idx,(nn)
    case 0x2B: idx = static_cast<uint16_t>(idx - 1); return 10;  // DEC idx
    case 0x34: {                                                 // INC (idx+d)
      const uint16_t eff = static_cast<uint16_t>(idx + static_cast<int8_t>(Fetch()));
      Wr(eff, Inc8(Rd(eff)));
      return 23;
    }
    case 0x35: {                                                 // DEC (idx+d)
      const uint16_t eff = static_cast<uint16_t>(idx + static_cast<int8_t>(Fetch()));
      Wr(eff, Dec8(Rd(eff)));
      return 23;
    }
    case 0x36: {                                                 // LD (idx+d),n
      const int8_t d = static_cast<int8_t>(Fetch());
      Wr(static_cast<uint16_t>(idx + d), Fetch());
      return 19;
    }
    case 0xE1: idx = Pop16(); return 14;                         // POP idx
    case 0xE3: {                                                 // EX (SP),idx
      const uint16_t t = Rd16(sp_);
      Wr16(sp_, idx);
      idx = t;
      return 23;
    }
    case 0xE5: Push16(idx); return 15;                           // PUSH idx
    case 0xE9: pc_ = idx; return 8;                              // JP (idx)
    case 0xF9: sp_ = idx; return 10;                             // LD SP,idx
    default:
      // Any other opcode ignores the prefix: it executes exactly
      // as the base instruction, plus 4 T-states for the prefix.
      return 4 + ExecBase(op);
  }
}

}  // namespace openstallone::audio
