// z80.h — A complete, self-contained Z80 CPU core.
//
// Clean-room reimplementation written from the Z80's documented
// behaviour (instruction set, flag semantics and published T-state
// timings). No emulator source was copied. Intended to run real
// production Z80 code — in OpenStallone, the GEMS 2.5 sound driver
// taken from the user's own Genesis ROM — inside a memory map
// supplied by the owner through the read/write callbacks below.
//
// The core itself owns no memory: every fetch, data read and data
// write goes through the std::function hooks, so the owner decides
// what lives where (RAM, ROM window, memory-mapped YM2612/PSG...).
// No dynamic allocation happens inside Run(); execution is fully
// deterministic for a given memory/port implementation.

#pragma once

#include <cstdint>
#include <functional>

namespace openstallone::audio {

class Z80 {
 public:
  using ReadFn = std::function<uint8_t(uint16_t addr)>;
  using WriteFn = std::function<void(uint16_t addr, uint8_t value)>;
  using PortReadFn = std::function<uint8_t(uint16_t port)>;
  using PortWriteFn = std::function<void(uint16_t port, uint8_t value)>;

  ReadFn read;           // set by owner before use
  WriteFn write;         // set by owner before use
  PortReadFn portRead;   // may be empty -> reads return 0xFF
  PortWriteFn portWrite; // may be empty -> ignored

  // Power-on reset: all registers zeroed, IM 0, interrupts disabled,
  // PC = 0, SP = 0. (Real hardware leaves some registers undefined;
  // zero is the deterministic choice for an embedded core.)
  void Reset();

  // Execute instructions until at least `budget` T-states are
  // consumed; return the actual T-states consumed. Instructions are
  // never split, so the return value may overshoot the budget by up
  // to one instruction. The IRQ line is sampled at instruction
  // boundaries. While halted with no acceptable interrupt, time is
  // burned in 4-T-state steps (and the IRQ line keeps being checked).
  int Run(int budget);

  // Level-sensitive IRQ input (driven by the YM2612 timer in our
  // system). When asserted at an instruction boundary with IFF1 set,
  // the interrupt is accepted subject to the interrupt mode:
  //   IM 0 — treated as RST 38h (the interrupting device on a
  //          Genesis holds no instruction on the bus);
  //   IM 1 — vector to 0x38;
  //   IM 2 — vector read from the I-register page; the bus byte is
  //          assumed 0xFF (pulled-up data bus), masked to even.
  // Acceptance is inhibited until after the instruction following
  // EI, exactly as on hardware.
  void SetIrq(bool asserted);

  // Optional interrupt-acknowledge hook, invoked at the moment a
  // maskable interrupt is accepted (any IM). The GEMS player uses
  // it to clear the YM2612 timer flags, matching the behaviour the
  // retail driver expects: it never acknowledges the timer flags
  // itself, so on its hardware the act of taking the interrupt is
  // what drops the request.
  std::function<void()> onIrqAccept;

  // NMI support (edge-triggered): latches a pending NMI. On the next
  // instruction boundary the CPU copies IFF1 -> IFF2, clears IFF1,
  // pushes PC and vectors to 0x66. Repeated pulses before the
  // boundary collapse into one NMI, as an edge latch would.
  void PulseNmi();

  // Optional direct-memory window (Vita speed pass): addresses
  // below `limit` read and write mem[addr & mask] directly
  // instead of going through the read/write hooks. The owner
  // must map exactly that range to that memory in its hooks
  // too, so behaviour is unchanged; it only skips two
  // std::function calls per access for code and RAM traffic.
  // limit = 0 (the default) disables the window.
  void SetFastWindow(uint8_t* mem, uint16_t limit, uint16_t mask) {
    fastMem_ = mem;
    fastLimit_ = mem ? limit : 0;
    fastMask_ = mask;
  }

  // Register access for debugging/tests.
  uint16_t PC() const { return pc_; }
  uint16_t SP() const { return sp_; }
  uint8_t A() const { return a_; }
  uint16_t BC() const { return static_cast<uint16_t>((b_ << 8) | c_); }
  uint16_t DE() const { return static_cast<uint16_t>((d_ << 8) | e_); }
  uint16_t HL() const { return static_cast<uint16_t>((h_ << 8) | l_); }
  bool Halted() const { return halted_; }
  bool InterruptsEnabled() const { return iff1_; }

 private:
  // ---- register file -------------------------------------------------
  uint8_t a_ = 0, f_ = 0;
  uint8_t b_ = 0, c_ = 0, d_ = 0, e_ = 0, h_ = 0, l_ = 0;
  uint8_t a2_ = 0, f2_ = 0;                          // shadow AF'
  uint8_t b2_ = 0, c2_ = 0, d2_ = 0, e2_ = 0, h2_ = 0, l2_ = 0;  // shadows
  uint16_t ix_ = 0, iy_ = 0;
  uint16_t sp_ = 0, pc_ = 0;
  uint8_t i_ = 0, r_ = 0;
  int im_ = 0;                 // interrupt mode 0/1/2
  bool iff1_ = false, iff2_ = false;
  bool halted_ = false;
  bool irqLine_ = false;       // level-sensitive IRQ input
  bool nmiPending_ = false;    // edge latch for NMI
  bool inhibit_ = false;       // EI delay: skip IRQ acceptance once

  // ---- memory / stack helpers ---------------------------------------
  uint8_t* fastMem_ = nullptr;
  uint16_t fastLimit_ = 0;
  uint16_t fastMask_ = 0;
  uint8_t Rd(uint16_t addr) const {
    if (addr < fastLimit_) return fastMem_[addr & fastMask_];
    return read(addr);
  }
  void Wr(uint16_t addr, uint8_t v) {
    if (addr < fastLimit_) {
      fastMem_[addr & fastMask_] = v;
      return;
    }
    write(addr, v);
  }
  uint16_t Rd16(uint16_t addr) const {
    return static_cast<uint16_t>(Rd(addr) |
                                 (static_cast<uint16_t>(Rd(addr + 1)) << 8));
  }
  void Wr16(uint16_t addr, uint16_t v) {
    Wr(addr, static_cast<uint8_t>(v & 0xFF));
    Wr(addr + 1, static_cast<uint8_t>(v >> 8));
  }
  void Push16(uint16_t v) {
    Wr(--sp_, static_cast<uint8_t>(v >> 8));
    Wr(--sp_, static_cast<uint8_t>(v & 0xFF));
  }
  uint16_t Pop16() {
    const uint8_t lo = Rd(sp_++);
    const uint8_t hi = Rd(sp_++);
    return static_cast<uint16_t>(lo | (static_cast<uint16_t>(hi) << 8));
  }
  uint8_t PortIn(uint16_t port) const {
    return portRead ? portRead(port) : static_cast<uint8_t>(0xFF);
  }
  void PortOut(uint16_t port, uint8_t v) const {
    if (portWrite) portWrite(port, v);
  }

  // ---- fetch helpers --------------------------------------------------
  // Operand fetch: a plain memory read through PC, no refresh.
  uint8_t Fetch() { return Rd(pc_++); }
  uint16_t Fetch16() {
    const uint8_t lo = Fetch();
    const uint8_t hi = Fetch();
    return static_cast<uint16_t>(lo | (static_cast<uint16_t>(hi) << 8));
  }
  // Opcode fetch: an M1 cycle — increments the low 7 bits of R.
  uint8_t FetchOpcode() {
    IncRefresh();
    return Fetch();
  }
  void IncRefresh() { r_ = static_cast<uint8_t>((r_ & 0x80) | ((r_ + 1) & 0x7F)); }

  // ---- register-pair / operand helpers --------------------------------
  uint16_t GetBC() const { return static_cast<uint16_t>((b_ << 8) | c_); }
  uint16_t GetDE() const { return static_cast<uint16_t>((d_ << 8) | e_); }
  uint16_t GetHL() const { return static_cast<uint16_t>((h_ << 8) | l_); }
  void SetBC(uint16_t v) { b_ = static_cast<uint8_t>(v >> 8); c_ = static_cast<uint8_t>(v); }
  void SetDE(uint16_t v) { d_ = static_cast<uint8_t>(v >> 8); e_ = static_cast<uint8_t>(v); }
  void SetHL(uint16_t v) { h_ = static_cast<uint8_t>(v >> 8); l_ = static_cast<uint8_t>(v); }
  uint16_t GetRR(int rr) const;    // 0=BC 1=DE 2=HL 3=SP
  void SetRR(int rr, uint16_t v);
  uint16_t GetRRp(int rr) const;   // 0=BC 1=DE 2=HL 3=AF (push/pop encoding)
  void SetRRp(int rr, uint16_t v);
  // The 3-bit register encoding: 0=B 1=C 2=D 3=E 4=H 5=L 6=(HL) 7=A.
  uint8_t GetR(int r) const;
  void SetR(int r, uint8_t v);
  // Same, under a DD/FD prefix: H/L become the index register halves,
  // (HL) becomes (index+d) — handled by the caller, never r==6 here.
  uint8_t GetRIdx(uint16_t idx, int r) const;
  void SetRIdx(uint16_t& idx, int r, uint8_t v);

  bool Cond(int cc) const;  // 0=NZ 1=Z 2=NC 3=C 4=PO 5=PE 6=P 7=M

  // ---- flag / ALU helpers (defined in z80.cpp) ------------------------
  void AluOp(int which, uint8_t v);  // 0=ADD 1=ADC 2=SUB 3=SBC 4=AND 5=XOR 6=OR 7=CP
  uint8_t Add8(uint8_t x, uint8_t y, bool carryIn);
  uint8_t Sub8(uint8_t x, uint8_t y, bool carryIn, bool isCp);
  uint8_t Inc8(uint8_t v);
  uint8_t Dec8(uint8_t v);
  uint16_t Add16(uint16_t x, uint16_t y);        // ADD HL,rr flag rules
  uint16_t Adc16(uint16_t x, uint16_t y);
  uint16_t Sbc16(uint16_t x, uint16_t y);
  void DoDaa();
  void DoRrd();
  void DoRld();

  // ---- execution -------------------------------------------------------
  int Step();                       // one instruction (or one HALT tick)
  int ExecBase(uint8_t op);         // main opcode map
  int ExecCB();                     // CB prefix (opcode already fetched next)
  int ExecDDCB(uint16_t idx);       // DD CB / FD CB combined opcodes
  int ExecED();                     // ED prefix
  int ExecPrefix(int sel);          // sel: 0 = IX (DD), 1 = IY (FD)
  int ExecIndexed(int sel, uint8_t op);
  int AcceptInterrupt();
  int AcceptNmi();
};

}  // namespace openstallone::audio
