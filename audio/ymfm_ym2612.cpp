// YM2612 adapter for the ymfm OPN2 core — see ymfm_ym2612.h.
#include "ymfm_ym2612.h"

#include <algorithm>

namespace openstallone::audio {
namespace {

int16_t Clamp16(int32_t v) {
  return static_cast<int16_t>(std::clamp(v, -32768, 32767));
}

}  // namespace

void YmfmYM2612::Host::ymfm_set_timer(uint32_t tnum,
                                      int32_t duration_in_clocks) {
  if (tnum > 1) return;
  timerSamples[tnum] =
      duration_in_clocks < 0 ? -1 : std::max(1, duration_in_clocks / 144);
}

YmfmYM2612::YmfmYM2612() : chip_(host_) { Reset(); }

void YmfmYM2612::Reset() {
  chip_.reset();
  host_.timerSamples[0] = host_.timerSamples[1] = -1;
  host_.irq = false;
  addr_[0] = addr_[1] = 0;
  modeShadow_ = 0;
  irq_ = false;
}

void YmfmYM2612::Write(int port, uint8_t value) {
  switch (port & 3) {
    case 0: addr_[0] = value; break;
    case 2: addr_[1] = value; break;
    case 1:
      if (addr_[0] == 0x27) modeShadow_ = value & ~0x30;
      break;
    default: break;
  }
  chip_.write(static_cast<uint32_t>(port & 3), value);
  irq_ = host_.irq;
}

uint8_t YmfmYM2612::Status() const {
  // ymfm's read_status is non-const (it consults the host busy
  // state); the chip object is logically mutable here.
  return static_cast<uint8_t>(
      const_cast<ymfm::ym2612&>(chip_).read_status() & 0x03);
}

void YmfmYM2612::AcknowledgeIrq() {
  // Mirror the clean-room core: accepting the interrupt drops
  // both timer flags. In ymfm that is a mode-register write
  // with the reset bits set, preserving the load/enable and
  // channel-3 mode bits the driver last programmed.
  if (Status() & 0x03) {
    chip_.write(0, 0x27);
    chip_.write(1, static_cast<uint8_t>(modeShadow_ | 0x30));
  }
  irq_ = host_.irq;
}

void YmfmYM2612::Generate(int16_t& left, int16_t& right) {
  for (uint32_t t = 0; t < 2; ++t) {
    if (host_.timerSamples[t] > 0 && --host_.timerSamples[t] == 0)
      host_.ExpireTimer(t);
  }
  ymfm::ym2612::output_data out;
  chip_.generate(&out, 1);
  // Match the clean-room core's loudness (title seq: ymfm
  // RMS ~1110 vs clean-room ~1597) so switching cores does
  // not also change the FM/PSG balance Tyler hears.
  // x3/2 gain with a soft knee: hard-clamping at the
  // scaled peak clipped beyond 68% of chip max.
  auto soft = [](int32_t v) {
    v = v * 3 / 2;
    if (v > 21845) v = 21845 + (v - 21845) / 4;
    if (v < -21845) v = -21845 + (v + 21845) / 4;
    return Clamp16(v);
  };
  left = soft(out.data[0]);
  right = soft(out.data[1]);
  irq_ = host_.irq;
}

}  // namespace openstallone::audio
