#include "psg.h"

#include <cmath>

namespace openstallone::audio {
namespace {
// Documented volume steps (2 dB apart), 15 = silent.
constexpr int16_t kVol[16] = {8192, 6507, 5168, 4105, 3261, 2590, 2057,
                              1634, 1298, 1031, 819,  651,  517,  411,
                              327,  0};
}  // namespace

void PSG::Reset() {
  latch_ = 0;
  tonePeriod_[0] = tonePeriod_[1] = tonePeriod_[2] = 0;
  volume_[0] = volume_[1] = volume_[2] = volume_[3] = 15;
  noiseCtrl_ = 0;
  phase_[0] = phase_[1] = phase_[2] = 0;
  noisePhase_ = 0;
  lfsr_ = 0x8000;
  noiseBit_ = false;
}

void PSG::Write(uint8_t v) {
  if (v & 0x80) {
    latch_ = (v >> 4) & 7;
    const int reg = latch_;
    if (reg < 6 && (reg & 1) == 0) {
      // Tone period low 4 bits.
      tonePeriod_[reg >> 1] = (tonePeriod_[reg >> 1] & 0x3F0) | (v & 0xF);
    } else if (reg == 6) {
      noiseCtrl_ = v & 7;
      lfsr_ = 0x8000;
    } else {
      volume_[reg >> 1] = v & 0xF;
    }
  } else {
    const int reg = latch_;
    if (reg < 6 && (reg & 1) == 0) {
      // Tone period high 6 bits.
      tonePeriod_[reg >> 1] = (tonePeriod_[reg >> 1] & 0xF) |
                               ((v & 0x3F) << 4);
    } else if (reg == 6) {
      noiseCtrl_ = v & 7;
      lfsr_ = 0x8000;
    } else if (reg < 8) {
      volume_[reg >> 1] = v & 0xF;
    }
  }
}

int16_t PSG::Generate() {
  // 4x oversampling averaged down: naive once-per-sample
  // squares alias harshly vs the hardware analog stage.
  int32_t total = 0;
  for (int sub = 0; sub < 4; ++sub) total += GenerateStep();
  return static_cast<int16_t>(total / 4);
}

int16_t PSG::GenerateStep() {
  int32_t out = 0;
  for (int i = 0; i < 3; ++i) {
    const int period = tonePeriod_[i] == 0 ? 1 : tonePeriod_[i];
    // Tone frequency: clock / (32 * period). Phase in cycles.
    phase_[i] += (3579545.0 / (32.0 * period)) / (53267.0 * 4);
    phase_[i] -= std::floor(phase_[i]);
    const int16_t v = kVol[volume_[i]];
    out += (phase_[i] < 0.5) ? v : -v;
  }
  // Noise: rate from control bits (or slaved to tone 3).
  const int rateSel = noiseCtrl_ & 3;
  double noiseFreq;
  if (rateSel == 3) {
    const int period = tonePeriod_[2] == 0 ? 1 : tonePeriod_[2];
    noiseFreq = 3579545.0 / (32.0 * period);
  } else {
    // Datasheet divider chain: (clock / 16) / (32 << rateSel),
    // i.e. shift rates of clock/512, /1024, /2048.
    noiseFreq = 3579545.0 / (16.0 * (32 << rateSel));
  }
  noisePhase_ += noiseFreq / (53267.0 * 4);
  while (noisePhase_ >= 1.0) {
    noisePhase_ -= 1.0;
    if (noiseCtrl_ & 4) {  // white noise: LFSR with taps
      const int fb = ((lfsr_ & 1) ^ ((lfsr_ >> 3) & 1)) & 1;
      lfsr_ = (lfsr_ >> 1) | (fb << 15);
    } else {  // periodic: single rotating bit
      lfsr_ = (lfsr_ >> 1) | ((lfsr_ & 1) << 15);
    }
    noiseBit_ = (lfsr_ & 1) != 0;
  }
  const int16_t nv = kVol[volume_[3]];
  out += noiseBit_ ? nv : -nv;
  out >>= 2;
  if (out > 32767) out = 32767;
  if (out < -32768) out = -32768;
  return static_cast<int16_t>(out);
}

}  // namespace openstallone::audio
