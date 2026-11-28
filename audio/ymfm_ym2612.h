// YM2612 adapter for the ymfm OPN2 core (audio/ymfm/, BSD
// 3-Clause; see audio/ymfm/LICENSE). Exposes the same small
// interface as the clean-room YM2612 core so GemsPlayer can
// select either core at startup.
#pragma once

#include <cstdint>

#include "ymfm/ymfm_opn.h"

namespace openstallone::audio {

class YmfmYM2612 {
 public:
  YmfmYM2612();
  void Reset();

  // Z80-side register ports: 0 = addr part 1, 1 = data part 1,
  // 2 = addr part 2, 3 = data part 2.
  void Write(int port, uint8_t value);
  // Status byte: bit 0 = timer A flag, bit 1 = timer B flag.
  // The busy bit is never set, matching the clean-room core's
  // instant-write behaviour that the GEMS driver timing here
  // was built around.
  uint8_t Status() const;

  bool IrqAsserted() const { return irq_; }
  void AcknowledgeIrq();

  // Render one stereo sample at the native rate.
  void Generate(int16_t& left, int16_t& right);

 private:
  struct Host : ymfm::ymfm_interface {
    void ymfm_set_timer(uint32_t tnum, int32_t duration_in_clocks) override;
    void ymfm_update_irq(bool asserted) override { irq = asserted; }
    void ExpireTimer(uint32_t tnum) { m_engine->engine_timer_expired(tnum); }

    // Timer time left, in native-rate samples; -1 = stopped.
    // ymfm reports timer durations in input clocks; one
    // native sample is 144 input clocks (prescale 6 x 24
    // operators).
    int32_t timerSamples[2] = {-1, -1};
    bool irq = false;
  };

  Host host_;
  ymfm::ym2612 chip_;
  uint8_t addr_[2] = {0, 0};
  uint8_t modeShadow_ = 0;  // last 0x27 value, reset bits cleared
  bool irq_ = false;
};

}  // namespace openstallone::audio
