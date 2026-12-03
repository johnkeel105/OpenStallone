// YM2612 core — see ym2612.h for the model notes.
#include "ym2612.h"

#include <algorithm>
#include <cmath>

namespace openstallone::audio {
namespace {

// Generated tables (built once from math functions; the chip's
// sine + logarithmic attenuation behaviour).
struct Tables {
  float sin[1024];        // full-cycle sine
  float amp[2048];        // att (EG units) -> linear amplitude
  float egInc[64];          // rate -> level inc per sample (1/256 fp)
  int atkNum[64];         // rate -> attack fraction (1/65536 fp)
  uint32_t lfoInc[8];     // LFO rate -> phase inc per sample
  Tables() {
    for (int i = 0; i < 1024; ++i)
      sin[i] = std::sin(static_cast<float>(i) * 6.28318530718f / 1024.0f);
    for (int i = 0; i < 2048; ++i)
      amp[i] = std::pow(2.0f, -static_cast<float>(i) / 64.0f);
    // Envelope full-range traverse time by effective rate:
    // the chip's rate doubles every 4 rate steps, anchored at
    // ~7 ms for R=62 (the manual's fastest decay). Attacks
    // traverse about 4x faster than decays at the same rate.
    for (int r = 0; r < 64; ++r) {
      const double t = 0.007 * std::pow(2.0, (62 - r) / 4.0);
      egInc[r] = static_cast<float>(1024.0 * 256.0 / (t * 53267.0));
      const double ta = t / 4.0;
      const double p = 1.0 - std::exp(-6.9 / (ta * 53267.0));
      atkNum[r] = static_cast<int>(p * 65536.0);
    }
    // Documented LFO frequencies (Hz).
    const double hz[8] = {3.98, 5.56, 6.02, 6.37,
                          6.88, 9.63, 48.1, 72.2};
    for (int i = 0; i < 8; ++i)
      lfoInc[i] = static_cast<uint32_t>(hz[i] * 4294967296.0 / 53267.0);
  }
};
const Tables& T() {
  static const Tables t;
  return t;
}

// Register operator select: address bits 3-2 pick operators in
// the order 1,3,2,4.
constexpr int kOpMap[4] = {0, 2, 1, 3};
// Sustain level in EG units (SL=15 is 992: decays to
// silence, per ymfm's 5-bit sustain expansion).
constexpr int kSlLevel[16] = {0,   32,  64,  96,  128, 160, 192, 224,
                              256, 288, 320, 352, 384, 416, 448, 992};
// AMS depth in EG units; PMS depth in phase units.
constexpr int kAmsDepth[4] = {0, 15, 63, 126};
constexpr int kPmsDepth[8] = {0, 34, 68, 136, 272, 544, 1088, 2176};
// Detune adjustment in fnum units by keycode (ymfm's
// verified table).
constexpr uint8_t kDtTable[32][4] = {
    {0,0,1,2},{0,0,1,2},{0,0,1,2},{0,0,1,2},
    {0,1,2,2},{0,1,2,3},{0,1,2,3},{0,1,2,3},
    {0,1,2,4},{0,1,3,4},{0,1,3,4},{0,1,3,5},
    {0,2,4,5},{0,2,4,6},{0,2,4,6},{0,2,5,7},
    {0,2,5,8},{0,3,6,8},{0,3,6,9},{0,3,7,10},
    {0,4,8,11},{0,4,8,12},{0,4,9,13},{0,5,10,14},
    {0,5,11,16},{0,6,12,17},{0,6,13,19},{0,7,14,20},
    {0,8,16,22},{0,8,16,22},{0,8,16,22},{0,8,16,22}};

int KeycodeOf(int block, int fnum) {
  const int blockFreq = (block << 11) | fnum;
  return (((blockFreq >> 10) & 0xF) << 1) |
         ((0xfe80 >> ((blockFreq >> 7) & 0xF)) & 1);
}

}  // namespace

YM2612::YM2612() { Reset(); }

void YM2612::Reset() {
  for (auto& c : ch_) c = Channel();
  for (auto& c : ch_)
    for (auto& o : c.ops) {
      o.egLevel = 1023 << 8;
      o.egState = 4;
    }
  addr_[0] = addr_[1] = 0;
  lfoOn_ = lfoFreq_ = 0;
  lfoPhase_ = lfoCounter_ = 0;
  timerAValue_ = timerBValue_ = 0;
  timerAPeriod_ = timerBPeriod_ = 0;
  timerAAcc_ = timerBAcc_ = 0;
  timerALoad_ = timerBLoad_ = false;
  timerAEnable_ = timerBEnable_ = false;
  flagA_ = flagB_ = irq_ = false;
  ch3Mode_ = 0;
  dacData_ = 0;
  dacEnable_ = false;
}

void YM2612::AcknowledgeIrq() {
  flagA_ = false;
  flagB_ = false;
  irq_ = false;
}

uint8_t YM2612::Status() const {
  return static_cast<uint8_t>((flagA_ ? 1 : 0) | (flagB_ ? 2 : 0));
}

void YM2612::Write(int port, uint8_t value) {
  switch (port & 3) {
    case 0: addr_[0] = value; break;
    case 2: addr_[1] = value; break;
    case 1: WriteReg(0, addr_[0], value); break;
    case 3: WriteReg(1, addr_[1], value); break;
  }
}

void YM2612::Operator::RecalcInc(int block, int fnum, int /*keycode*/) {
  const int sign = (dt & 4) ? -1 : 1;
  const int dtAdj = sign * kDtTable[KeycodeOf(block, fnum)][dt & 3];
  int32_t inc = ((fnum + dtAdj) << block) >> 1;
  if (mult == 0)
    inc >>= 1;
  else
    inc *= mult;
  phaseInc = inc;
}

void YM2612::RefreshIncrements(Channel& ch) {
  const bool special = (&ch == &ch_[2]) && ch3Mode_ != 0;
  for (int i = 0; i < 4; ++i) {
    int fnum = ch.fnum, block = ch.block;
    if (special && i < 3) {  // op4 keeps the normal freq
      fnum = ch.fnum3[i];
      block = ch.block3[i];
    }
    const int kc = (block << 2) | ((fnum >> 9) & 3);
    ch.ops[i].RecalcInc(block, fnum, kc);
  }
}

void YM2612::KeyOnOff(uint8_t v) {
  const int sel = v & 7;
  int chIdx;
  if (sel < 3)
    chIdx = sel;
  else if (sel >= 4 && sel < 7)
    chIdx = sel - 1;
  else
    return;
  Channel& ch = ch_[chIdx];
  for (int i = 0; i < 4; ++i) {
    Operator& op = ch.ops[i];
    const bool on = (v >> (4 + i)) & 1;
    if (on && !op.key) {
      op.key = true;
      op.egState = 0;  // attack (from current level)
      op.phase = 0;
    } else if (!on && op.key) {
      op.key = false;
      op.egState = 3;  // release
    }
  }
}

void YM2612::WriteReg(int part, int reg, uint8_t v) {
  if (reg < 0x20) return;
  if (reg < 0x30) {
    if (part != 0) return;  // globals live on part 1 only
    switch (reg) {
      case 0x22:
        lfoOn_ = (v >> 3) & 1;
        lfoFreq_ = v & 7;
        break;
      case 0x24:  // Timer A bits 9..2
        timerAValue_ = (timerAValue_ & 0x3) | (v << 2);
        timerAPeriod_ = 24 * (1024 - timerAValue_);
        break;
      case 0x25:  // Timer A bits 1..0
        timerAValue_ = (timerAValue_ & 0x3FC) | (v & 0x3);
        timerAPeriod_ = 24 * (1024 - timerAValue_);
        break;
      case 0x26:
        timerBValue_ = v;
        timerBPeriod_ = 384 * (256 - timerBValue_);
        break;
      case 0x27: {
        ch3Mode_ = (v >> 6) & 3;
        if (v & 1) flagA_ = false;
        if (v & 2) flagB_ = false;
        timerAEnable_ = (v & 4) != 0;
        timerBEnable_ = (v & 8) != 0;
        const bool la = (v & 0x10) != 0, lb = (v & 0x20) != 0;
        if (la && !timerALoad_) timerAAcc_ = 0;
        if (lb && !timerBLoad_) timerBAcc_ = 0;
        // Sticky load: once a timer has been started it keeps
        // running even if a later 0x27 write clears the load
        // bits. The GEMS driver writes 0x27 with the load bits
        // clear as part of voice setup (flag reset + IRQ enable
        // only); in its environment that does not stop a timer
        // that is already running.
        timerALoad_ = timerALoad_ || la;
        timerBLoad_ = timerBLoad_ || lb;
        irq_ = (flagA_ && timerAEnable_) || (flagB_ && timerBEnable_);
        RefreshIncrements(ch_[2]);
        break;
      }
      case 0x28:
        KeyOnOff(v);
        break;
      case 0x2A:
        dacData_ = v;
        break;
      case 0x2B:
        dacEnable_ = (v & 0x80) != 0;
        break;
      default:
        break;
    }
    return;
  }
  const int chIdx = part * 3 + (reg & 3);
  if ((reg & 3) == 3) return;  // no channel 4 in a part
  Channel& ch = ch_[chIdx];
  if (reg < 0xA0) {
    Operator& op = ch.ops[kOpMap[(reg >> 2) & 3]];
    switch (reg & 0xF0) {
      case 0x30:
        op.dt = (v >> 4) & 7;
        op.mult = v & 15;
        break;
      case 0x40:
        op.tl = v & 0x7F;
        break;
      case 0x50:
        op.rs = (v >> 6) & 3;
        op.ar = v & 31;
        break;
      case 0x60:
        op.am = (v >> 7) & 1;
        op.dr = v & 31;
        break;
      case 0x70:
        op.sr = v & 31;
        break;
      case 0x80:
        op.sl = (v >> 4) & 15;
        op.rr = v & 15;
        break;
      case 0x90:
        op.ssgEg = v & 15;
        break;
    }
    if ((reg & 0xF0) == 0x30) RefreshIncrements(ch);
    return;
  }
  switch (reg & 0xFC) {
    case 0xA0:
      ch.fnum = (ch.fnum & 0x700) | v;
      RefreshIncrements(ch);
      break;
    case 0xA4:
      ch.block = (v >> 3) & 7;
      ch.fnum = (ch.fnum & 0xFF) | ((v & 7) << 8);
      RefreshIncrements(ch);
      break;
    case 0xA8: {  // ch3 special freqs (part 1, ch 3)
      if (part != 0) break;
      const int oi = (reg & 3) == 0 ? 2 : (reg & 3) - 1;  // A8->op3, A9->op1, AA->op2
      if (oi <= 3) {
        ch_[2].fnum3[oi] = (ch_[2].fnum3[oi] & 0x700) | v;
        RefreshIncrements(ch_[2]);
      }
      break;
    }
    case 0xAC: {
      const int oi = (reg & 3) == 0 ? 2 : (reg & 3) - 1;
      if (oi <= 3) {
        ch_[2].block3[oi] = (v >> 3) & 7;
        ch_[2].fnum3[oi] = (ch_[2].fnum3[oi] & 0xFF) | ((v & 7) << 8);
        RefreshIncrements(ch_[2]);
      }
      break;
    }
    case 0xB0:
      ch.fb = (v >> 3) & 7;
      ch.alg = v & 7;
      break;
    case 0xB4:
      ch.lr = (v >> 6) & 3;
      ch.ams = (v >> 4) & 3;
      ch.pms = v & 7;
      break;
    default:
      break;
  }
}

void YM2612::EgAdvance(Channel& ch, Operator& op, int keycode) {
  const auto& t = T();
  const int rsOff = keycode >> (op.rs ^ 3);
  const int levelFp = op.egLevel;
  switch (op.egState) {
    case 0: {  // attack (exponential approach to 0)
      if (op.ar == 0) break;
      const int r = std::min(63, 2 * op.ar + rsOff);
      int dec = (levelFp >> 8) * t.atkNum[r] >> 8;
      if (dec < 1) dec = 1;  // always progress (fp units)
      op.egLevel = levelFp - dec;
      if (op.egLevel <= 0) {
        op.egLevel = 0;
        op.egState = 1;
      }
      break;
    }
    case 1: {  // decay -> sustain level (or SSG cycle end)
      if (op.dr == 0) break;  // rate 0 never progresses
      const int r = std::min(63, 2 * op.dr + rsOff);
      op.egFrac += t.egInc[r];
      const int add = static_cast<int>(op.egFrac);
      op.egFrac -= static_cast<float>(add);
      op.egLevel = levelFp + add;
      const bool ssg = (op.ssgEg & 8) != 0;
      const int target = ssg ? (1023 << 8) : (kSlLevel[op.sl] << 8);
      if (op.egLevel >= target) {
        if (ssg) {
          const int type = op.ssgEg & 7;
          if (type & 1) {  // hold variants: pin and sustain
            op.egLevel = (type == 3 || type == 5) ? 0 : (1023 << 8);
            op.egState = 2;
          } else {  // repeat variants: restart the cycle
            op.egLevel = 1023 << 8;
            op.egState = 0;
          }
        } else {
          op.egLevel = target;
          op.egState = 2;
        }
      }
      break;
    }
    case 2: {  // sustain
      if (op.ssgEg & 8) break;  // SSG holds its pinned level
      if (op.sr == 0) break;  // rate 0 never progresses
      const int r = std::min(63, 2 * op.sr + rsOff);
      op.egFrac += t.egInc[r];
      const int add = static_cast<int>(op.egFrac);
      op.egFrac -= static_cast<float>(add);
      op.egLevel = std::min(1023 << 8, levelFp + add);
      break;
    }
    case 3: {  // release
      const int r = std::min(63, 4 * op.rr + 2 + rsOff);
      op.egFrac += t.egInc[r];
      const int add = static_cast<int>(op.egFrac);
      op.egFrac -= static_cast<float>(add);
      op.egLevel = levelFp + add;
      if (op.egLevel >= (1023 << 8)) {
        op.egLevel = 1023 << 8;
        op.egState = 4;
      }
      break;
    }
    default:
      break;
  }
  (void)ch;
}

int32_t YM2612::OpOutput(Channel& ch, int opIdx, int32_t phaseMod) {
  Operator& op = ch.ops[opIdx];
  const bool special = (&ch == &ch_[2]) && ch3Mode_ != 0;
  const int fnum = (special && opIdx < 3) ? ch.fnum3[opIdx] : ch.fnum;
  const int block = (special && opIdx < 3) ? ch.block3[opIdx] : ch.block;
  const int keycode = KeycodeOf(block, fnum);
  EgAdvance(ch, op, keycode);
  // LFO pitch modulation scales the phase increment
  // (hardware PM acts on fnum), depth in cents by PMS.
  int32_t inc = op.phaseInc;
  if (lfoOn_ && ch.pms) {
    const uint32_t lp = static_cast<uint32_t>(lfoPhase_);
    const int tri = lp < 0x80000000u
                        ? static_cast<int>(lp >> 23)
                        : 255 - static_cast<int>((lp - 0x80000000u) >> 23);
    static const int kPmsCents[8] = {0, 3, 7, 10, 14, 20, 40, 80};
    const float frac = (tri - 128) / 128.0f * kPmsCents[ch.pms] * 0.000578f;
    inc += static_cast<int32_t>(inc * frac);
  }
  op.phase = (op.phase + static_cast<uint32_t>(inc)) & 0xFFFFF;
  const uint32_t ph =
      (op.phase + static_cast<uint32_t>(phaseMod)) & 0xFFFFF;
  int att = (op.egLevel >> 8) + op.tl * 8;
  if (lfoOn_ && op.am && ch.ams) {
    const uint32_t lp = static_cast<uint32_t>(lfoPhase_);
    const int tri = lp < 0x80000000u
                        ? static_cast<int>(lp >> 23)
                        : 255 - static_cast<int>((lp - 0x80000000u) >> 23);
    att += (tri * kAmsDepth[ch.ams]) >> 8;
  }
  if (att > 2047) att = 2047;
  const float s = T().sin[(ph >> 10) & 0x3FF];
  return static_cast<int32_t>(s * T().amp[att] * 8192.0f);
}

void YM2612::UpdateTimers() {
  if (timerALoad_ && timerAPeriod_ > 0) {
    timerAAcc_ += 24;
    while (timerAAcc_ >= timerAPeriod_) {
      timerAAcc_ -= timerAPeriod_;
      flagA_ = true;
    }
  }
  if (timerBLoad_ && timerBPeriod_ > 0) {
    timerBAcc_ += 24;
    while (timerBAcc_ >= timerBPeriod_) {
      timerBAcc_ -= timerBPeriod_;
      flagB_ = true;
    }
  }
  irq_ = (flagA_ && timerAEnable_) || (flagB_ && timerBEnable_);
}

void YM2612::Generate(int16_t& left, int16_t& right) {
  UpdateTimers();
  if (lfoOn_) lfoPhase_ += static_cast<int32_t>(T().lfoInc[lfoFreq_]);
  int32_t mixL = 0, mixR = 0;
  for (int ci = 0; ci < 6; ++ci) {
    Channel& ch = ch_[ci];
    int32_t out;
    if (ci == 5 && dacEnable_) {
      out = (static_cast<int>(dacData_) - 128) * 64;
    } else {
      Operator& op1 = ch.ops[0];
      const int32_t fbPhase =
          ch.fb == 0
              ? 0
              : (((op1.outPrev[0] + op1.outPrev[1]) >> 1) << 9) >>
                    (8 - std::min(7, static_cast<int>(ch.fb)));
      int32_t o1, o2, o3, o4;
      switch (ch.alg) {
        case 0:
          o1 = OpOutput(ch, 0, fbPhase);
          o2 = OpOutput(ch, 1, o1 << 9);
          o3 = OpOutput(ch, 2, o2 << 9);
          o4 = OpOutput(ch, 3, o3 << 9);
          out = o4;
          break;
        case 1:
          o1 = OpOutput(ch, 0, fbPhase);
          o2 = OpOutput(ch, 1, 0);
          o3 = OpOutput(ch, 2, (o1 + o2) << 9);
          o4 = OpOutput(ch, 3, o3 << 9);
          out = o4;
          break;
        case 2:
          o1 = OpOutput(ch, 0, fbPhase);
          o2 = OpOutput(ch, 1, 0);
          o3 = OpOutput(ch, 2, o2 << 9);
          o4 = OpOutput(ch, 3, (o1 + o3) << 9);
          out = o4;
          break;
        case 3:
          o1 = OpOutput(ch, 0, fbPhase);
          o2 = OpOutput(ch, 1, o1 << 9);
          o3 = OpOutput(ch, 2, 0);
          o4 = OpOutput(ch, 3, (o2 + o3) << 9);
          out = o4;
          break;
        case 4:
          o1 = OpOutput(ch, 0, fbPhase);
          o2 = OpOutput(ch, 1, o1 << 9);
          o3 = OpOutput(ch, 2, 0);
          o4 = OpOutput(ch, 3, o3 << 9);
          out = o2 + o4;
          break;
        case 5:
          o1 = OpOutput(ch, 0, fbPhase);
          o2 = OpOutput(ch, 1, o1 << 9);
          o3 = OpOutput(ch, 2, o1 << 9);
          o4 = OpOutput(ch, 3, o1 << 9);
          out = o2 + o3 + o4;
          break;
        case 6:
          o1 = OpOutput(ch, 0, fbPhase);
          o2 = OpOutput(ch, 1, o1 << 9);
          o3 = OpOutput(ch, 2, 0);
          o4 = OpOutput(ch, 3, 0);
          out = o2 + o3 + o4;
          break;
        default:  // 7
          o1 = OpOutput(ch, 0, fbPhase);
          o2 = OpOutput(ch, 1, 0);
          o3 = OpOutput(ch, 2, 0);
          o4 = OpOutput(ch, 3, 0);
          out = o1 + o2 + o3 + o4;
          break;
      }
      op1.outPrev[1] = op1.outPrev[0];
      op1.outPrev[0] = o1;
    }
    if (ch.lr & 2) mixL += out;
    if (ch.lr & 1) mixR += out;
    if (ch.lr == 0) {  // unpanned writes still sound (defensive)
      mixL += out;
      mixR += out;
    }
  }
  const auto clamp16 = [](int32_t v) {
    return static_cast<int16_t>(std::max(-32768, std::min(32767, v)));
  };
  left = clamp16(mixL);
  right = clamp16(mixR);
}

}  // namespace openstallone::audio
