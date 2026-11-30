// GEMS playback engine — runs the actual GEMS 2.5 Z80 driver
// (loaded from the user's ROM at runtime, like every other
// OpenStallone asset) on an emulated Z80 + YM2612 + SN76489.
//
// The 68k-side protocol is the one the game's own GEMS library
// uses (GEMS.S): a 64-byte command FIFO at Z80 RAM 0x1B40 with
// its write pointer at 0x36; each command is a 0xFF sync byte,
// a command byte, then argument bytes. At init the driver is
// handed the four bank pointers (command 11). Commands used by
// the game: 16 start song, 18 stop song, 12 pause all,
// 13 resume all, 22 stop all.
//
// The Z80 is stepped at sample grain so driver writes to the
// FM chip (including streamed DAC sample data) land at the
// moment they would on hardware.
#pragma once

#include <cstdint>
#include <span>

#include "psg.h"
#include "ym2612.h"
#include "ymfm_ym2612.h"
#include "z80.h"

namespace openstallone::audio {

// Selectable YM2612 cores. Ymfm (the vendored BSD ymfm OPN2
// core) is the default; CleanRoom keeps OpenStallone's own
// core available for comparison.
enum class YmCore { Ymfm, CleanRoom };

class GemsPlayer {
 public:
  // Choose the YM2612 core; call before Init().
  void SetYmCore(YmCore core) { ymCore_ = core; }
  YmCore GetYmCore() const { return ymCore_; }
  // Parse the GEMS block header at ROM 0xF0000, load the driver
  // into Z80 RAM and send the init command. Returns false if the
  // ROM doesn't carry a plausible GEMS block.
  bool Init(std::span<const uint8_t> rom);
  bool Ready() const { return ready_; }

  void StartSong(int id);  // gemsstartsong
  // Like StartSong, but remembered as the current music: if
  // the driver wedges (see WedgeRecoveries) and is reset, the
  // music restarts from its beginning so the session's sound
  // survives. StopSong/StopAll clear the remembered id when
  // they stop it.
  void StartMusic(int id);
  void StopSong(int id);   // gemsstopsong
  void PauseAll();         // gemspauseall
  void ResumeAll();        // gemsresumeall
  void StopAll();          // gemsstopall

  // How many times Render() has found the driver wedged
  // (no sign of life for half a second of rendered audio:
  // heartbeat tick unaccepted, Z80 halted with interrupts
  // disabled, or execution in the ROM bank window) and
  // reset it. Zero in healthy playback; the shell logs it
  // so a wedged run is visible.
  int WedgeRecoveries() const { return wedgeRecoveries_; }

  // Render `frames` interleaved stereo samples at the YM2612
  // native rate (53,267 Hz).
  void Render(int16_t* out, int frames);

 private:
  uint8_t ReadMem(uint16_t addr);
  void WriteMem(uint16_t addr, uint8_t value);
  bool LoadDriver();       // (re)load + init the Z80 driver
  void RecoverFromWedge();  // reset a wedged driver, restart music
  void FifoWrite(uint8_t value);  // GEMS.S stdwrite
  void PutPtr(uint32_t ptr);      // GEMS.S gemsputptr (24-bit LE)
  void Command(uint8_t cmd);
  void CommandArg(uint8_t cmd, uint8_t arg);

  void YmReset() {
    if (ymCore_ == YmCore::Ymfm) ymFm_.Reset(); else ymClean_.Reset();
  }
  void YmWrite(int port, uint8_t v) {
    if (ymCore_ == YmCore::Ymfm) ymFm_.Write(port, v);
    else ymClean_.Write(port, v);
  }
  uint8_t YmStatus() const {
    return ymCore_ == YmCore::Ymfm ? ymFm_.Status() : ymClean_.Status();
  }
  void YmGenerate(int16_t& l, int16_t& r) {
    if (ymCore_ == YmCore::Ymfm) ymFm_.Generate(l, r);
    else ymClean_.Generate(l, r);
  }
  void YmAcknowledgeIrq() {
    if (ymCore_ == YmCore::Ymfm) ymFm_.AcknowledgeIrq();
    else ymClean_.AcknowledgeIrq();
  }

  Z80 z80_;
  YmCore ymCore_ = YmCore::Ymfm;
  YM2612 ymClean_;
  YmfmYM2612 ymFm_;
  PSG psg_;
  uint8_t ram_[0x2000] = {};
  const uint8_t* rom_ = nullptr;
  size_t romSize_ = 0;
  uint16_t bankReg_ = 0;
  int z80Acc_ = 0;
  float dcPrevIn_[2] = {0.0f, 0.0f};
  float dcPrevOut_[2] = {0.0f, 0.0f};
  // The driver's heartbeat: on the Genesis the Z80's only
  // interrupt source is the VDP's vertical blank (the YM2612's
  // IRQ pin is not wired to the Z80), so the driver is ticked
  // once per frame. Render() raises that tick at the NTSC
  // frame rate (59.94 Hz); the latch holds until the Z80
  // accepts it.
  bool tickPending_ = false;
  int64_t tickAcc_ = 0;
  bool ready_ = false;
  // Driver image length and the four bank pointers (absolute
  // ROM addresses) from the GEMS block header, kept so
  // LoadDriver() can reload the driver after a wedge.
  uint32_t drvLen_ = 0;
  uint32_t bankPtr_[4] = {};
  // The music sequence most recently started via
  // StartMusic() and not yet stopped; restarted by
  // RecoverFromWedge(). -1 = no music playing.
  int currentMusic_ = -1;
  // Consecutive rendered samples with no sign of driver
  // life (see Render), and how many wedge resets Render()
  // has performed.
  int wedgeSamples_ = 0;
  int wedgeRecoveries_ = 0;
};

}  // namespace openstallone::audio
