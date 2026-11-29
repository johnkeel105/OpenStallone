// SN76489 PSG core — clean-room implementation from the chip's
// documented behaviour, for OpenStallone's GEMS playback (the
// Z80 driver writes it at 0x7F11). Three square channels plus
// noise, rendered in the YM2612's native sample domain.
#pragma once

#include <cstdint>

namespace openstallone::audio {

class PSG {
 public:
  PSG() { Reset(); }
  void Reset();
  // One command/data byte, as written to the PSG port.
  void Write(uint8_t value);
  // Render one mono sample at 53,267 Hz.
  int16_t Generate();
  int16_t GenerateStep();

 private:
  int latch_ = 0;             // latched register (0-7)
  uint16_t tonePeriod_[3] = {0, 0, 0};
  uint8_t volume_[4] = {15, 15, 15, 15};
  uint8_t noiseCtrl_ = 0;
  double phase_[3] = {0, 0, 0};
  double noisePhase_ = 0;
  uint16_t lfsr_ = 0x8000;
  bool noiseBit_ = false;
};

}  // namespace openstallone::audio
