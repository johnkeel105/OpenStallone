// YM2612 (OPN2) FM synthesis core — clean-room implementation
// from the chip's documented register behaviour, written for
// OpenStallone's GEMS playback (the Z80 driver from the user's
// ROM programs this chip; nothing here contains Yamaha or Sega
// code/data).
//
// Time model: the chip is rendered at its native output rate,
// master/144 = 7,670,454/144 ≈ 53,267 Hz. One call to
// Generate() produces one stereo sample and advances the two
// hardware timers by 24 FM clocks (master/6), which is what
// drives the GEMS sequencer tick via the IRQ line.
//
// Envelope timing uses increments derived from the manual's
// published rate times rather than a cycle-exact EG counter
// model; pitch, algorithm routing, TL/EG attenuation steps
// (0.75 dB TL steps, 0.09375 dB EG steps), feedback, LFO and
// the DAC path follow the documented register semantics.
#pragma once

#include <cstdint>

namespace openstallone::audio {

class YM2612 {
 public:
  static constexpr int kNativeRate = 53267;  // 7670454 / 144

  YM2612();
  void Reset();

  // Z80-side register ports: 0 = addr part 1, 1 = data part 1,
  // 2 = addr part 2, 3 = data part 2.
  void Write(int port, uint8_t value);
  // Status byte: bit 0 = timer A flag, bit 1 = timer B flag,
  // bit 7 = busy (never set here; writes are instant).
  uint8_t Status() const;

  // True while a timer overflow flag is set and its IRQ
  // enable (register 0x27) is on — wired to the Z80 IRQ.
  bool IrqAsserted() const { return irq_; }

  // Drop both timer flags and the IRQ line. Called by the player
  // when the Z80 accepts a timer interrupt: the retail GEMS
  // driver never resets the flags in its interrupt stub or poll
  // loop, so acceptance itself is the acknowledgement in the
  // environment it was written for.
  void AcknowledgeIrq();

  // Render one stereo sample at the native rate.
  void Generate(int16_t& left, int16_t& right);

 private:
  struct Operator {
    uint8_t mult = 0, dt = 0;      // 0x30
    uint8_t tl = 0;                // 0x40 (0 = loudest)
    uint8_t rs = 0, ar = 0;        // 0x50
    uint8_t am = 0, dr = 0;        // 0x60
    uint8_t sr = 0;                // 0x70
    uint8_t sl = 0, rr = 0;        // 0x80
    uint8_t ssgEg = 0;             // 0x90
    uint32_t phase = 0;            // 20-bit phase accumulator
    int32_t phaseInc = 0;
    int32_t egLevel = 1023;        // attenuation 0..1023 (+SSG range)
    float egFrac = 0.0f;           // fractional EG increment carry
    int egState = 4;               // 0 atk 1 dec 2 sus 3 rel 4 off
    bool key = false;
    int32_t outPrev[2] = {0, 0};   // feedback history (op1)
    void RecalcInc(int block, int fnum, int keycode);
  };
  struct Channel {
    Operator ops[4];
    int fnum = 0, block = 0;       // 0xA0/0xA4
    int fnum3[4] = {0, 0, 0, 0};   // ch3 special-mode freqs
    int block3[4] = {0, 0, 0, 0};
    uint8_t fb = 0, alg = 0;       // 0xB0
    uint8_t lr = 0, ams = 0, pms = 0;  // 0xB4
  };

  void WriteReg(int part, int reg, uint8_t value);
  void KeyOnOff(uint8_t value);
  void UpdateTimers();
  int32_t OpOutput(Channel& ch, int opIdx, int32_t phaseMod);
  void EgAdvance(Channel& ch, Operator& op, int keycode);
  void RefreshIncrements(Channel& ch);

  Channel ch_[6];
  uint8_t addr_[2] = {0, 0};
  // Global state
  uint8_t lfoOn_ = 0, lfoFreq_ = 0;      // 0x22
  int32_t lfoPhase_ = 0, lfoCounter_ = 0;
  int timerAValue_ = 0, timerBValue_ = 0;  // 0x24-0x26 (counts)
  int timerAPeriod_ = 0, timerBPeriod_ = 0;
  int timerAAcc_ = 0, timerBAcc_ = 0;
  bool timerALoad_ = false, timerBLoad_ = false;
  bool timerAEnable_ = false, timerBEnable_ = false;
  bool flagA_ = false, flagB_ = false;
  bool irq_ = false;
  int ch3Mode_ = 0;                       // 0x27 bits 6-7
  uint8_t dacData_ = 0;                   // 0x2A
  bool dacEnable_ = false;                // 0x2B
};

}  // namespace openstallone::audio
