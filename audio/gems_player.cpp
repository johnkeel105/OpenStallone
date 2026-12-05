#include "gems_player.h"

#include <cstring>

namespace openstallone::audio {
namespace {
uint32_t BE32(std::span<const uint8_t> rom, size_t off) {
  return (static_cast<uint32_t>(rom[off]) << 24) |
         (static_cast<uint32_t>(rom[off + 1]) << 16) |
         (static_cast<uint32_t>(rom[off + 2]) << 8) |
         static_cast<uint32_t>(rom[off + 3]);
}
constexpr size_t kGemsBlock = 0xF0000;
constexpr uint16_t kFifoBase = 0x1B40;
constexpr uint16_t kWptrAddr = 0x36;
}  // namespace

bool GemsPlayer::Init(std::span<const uint8_t> rom) {
  ready_ = false;
  if (rom.size() < kGemsBlock + 20) return false;
  const uint32_t drvLen = BE32(rom, kGemsBlock + 0);
  const uint32_t patchOff = BE32(rom, kGemsBlock + 4);
  const uint32_t envOff = BE32(rom, kGemsBlock + 8);
  const uint32_t seqOff = BE32(rom, kGemsBlock + 12);
  const uint32_t sampOff = BE32(rom, kGemsBlock + 16);
  if (drvLen == 0 || drvLen >= 0x2000) return false;
  if (kGemsBlock + 20 + drvLen + 1 > rom.size()) return false;
  if (kGemsBlock + sampOff > rom.size()) return false;

  rom_ = rom.data();
  romSize_ = rom.size();
  drvLen_ = drvLen;
  bankPtr_[0] = static_cast<uint32_t>(kGemsBlock) + patchOff;
  bankPtr_[1] = static_cast<uint32_t>(kGemsBlock) + envOff;
  bankPtr_[2] = static_cast<uint32_t>(kGemsBlock) + seqOff;
  bankPtr_[3] = static_cast<uint32_t>(kGemsBlock) + sampOff;
  currentMusic_ = -1;
  wedgeSamples_ = 0;
  return LoadDriver();
}

bool GemsPlayer::LoadDriver() {
  std::memset(ram_, 0, sizeof(ram_));
  std::memcpy(ram_, rom_ + kGemsBlock + 20, drvLen_ + 1);  // dbra
  YmReset();
  psg_.Reset();
  bankReg_ = 0;
  z80Acc_ = 0;
  tickPending_ = false;
  tickAcc_ = 0;

  z80_.read = [this](uint16_t a) { return ReadMem(a); };
  z80_.write = [this](uint16_t a, uint8_t v) { WriteMem(a, v); };
  // Z80 RAM (0x0000-0x3FFF, 8 KB mirrored) direct, exactly as
  // ReadMem/WriteMem map it: driver code, stack and FIFO
  // traffic skip the std::function hooks.
  z80_.SetFastWindow(ram_, 0x4000, 0x1FFF);
  z80_.onIrqAccept = [this] {
    // The YM IRQ pin is not wired to the Z80 (P-18): the
    // driver polls and resets its timer flags itself via
    // reg $27, so vblank accept must not clear them.
    tickPending_ = false;
  };
  z80_.Reset();

  // gemsinit's byte stream: -1, command 11, then the four bank
  // pointers as 24-bit little-endian (patch, env, seq, samp).
  FifoWrite(0xFF);
  FifoWrite(11);
  for (uint32_t ptr : bankPtr_) PutPtr(ptr);

  // No timer setup: the retail driver never programs the YM
  // timer periods, and on the Genesis it couldn't be ticked by
  // them anyway — the YM2612's IRQ pin is not wired to the Z80.
  // The driver's heartbeat is the VDP's vertical-blank
  // interrupt, the Z80's only interrupt source on the machine,
  // and Render() raises it at the NTSC frame rate. (An earlier
  // build of this player invented a ~139 Hz Timer A heartbeat;
  // the music ran about 2.3x too fast — see BUGS.md P-18.)
  ready_ = true;
  return true;
}

void GemsPlayer::RecoverFromWedge() {
  wedgeSamples_ = 0;
  ++wedgeRecoveries_;
  const int music = currentMusic_;
  LoadDriver();
  if (music >= 0) StartSong(music);
}

void GemsPlayer::FifoWrite(uint8_t value) {
  const uint8_t wptr = ram_[kWptrAddr];
  ram_[kFifoBase + wptr] = value;
  ram_[kWptrAddr] = static_cast<uint8_t>((wptr + 1) & 63);
}

void GemsPlayer::PutPtr(uint32_t ptr) {
  FifoWrite(static_cast<uint8_t>(ptr));
  FifoWrite(static_cast<uint8_t>(ptr >> 8));
  FifoWrite(static_cast<uint8_t>(ptr >> 16));
}

void GemsPlayer::Command(uint8_t cmd) {
  if (!ready_) return;
  FifoWrite(0xFF);
  FifoWrite(cmd);
}

void GemsPlayer::CommandArg(uint8_t cmd, uint8_t arg) {
  if (!ready_) return;
  FifoWrite(0xFF);
  FifoWrite(cmd);
  FifoWrite(arg);
}

void GemsPlayer::StartSong(int id) {
  if (id >= 0 && id < 128) CommandArg(16, static_cast<uint8_t>(id));
}
void GemsPlayer::StartMusic(int id) {
  if (id >= 0 && id < 128) currentMusic_ = id;
  StartSong(id);
}
void GemsPlayer::StopSong(int id) {
  if (id == currentMusic_) currentMusic_ = -1;
  CommandArg(18, static_cast<uint8_t>(id));  // stdwrite emits the low byte
}
void GemsPlayer::PauseAll() { Command(12); }
void GemsPlayer::ResumeAll() { Command(13); }
void GemsPlayer::StopAll() {
  currentMusic_ = -1;
  Command(22);
}

uint8_t GemsPlayer::ReadMem(uint16_t addr) {
  if (addr < 0x4000) return ram_[addr & 0x1FFF];
  if (addr < 0x6000) return YmStatus();
  if (addr < 0x8000) return 0xFF;
  const size_t phys =
      ((static_cast<size_t>(bankReg_ & 0x1FF) << 15) | (addr & 0x7FFF)) %
      romSize_;
  return rom_[phys];
}

void GemsPlayer::WriteMem(uint16_t addr, uint8_t value) {
  if (addr < 0x4000) {
    ram_[addr & 0x1FFF] = value;
  } else if (addr < 0x6000) {
    YmWrite(addr & 3, value);
  } else if (addr < 0x6100) {
    bankReg_ = static_cast<uint16_t>((bankReg_ >> 1) | ((value & 1) << 8));
  } else if (addr >= 0x7F00 && addr < 0x8000) {
    if ((addr & 0xFF) == 0x11) psg_.Write(value);
  }
}

void GemsPlayer::Render(int16_t* out, int frames) {
  for (int i = 0; i < frames; ++i) {
    if (ready_) {
      // One heartbeat tick per video frame: 59.94 Hz =
      // 60 * 1000/1001, i.e. one tick per 53,267 * 1001 / 60,000
      // samples. The latch holds until the Z80 accepts it.
      tickAcc_ += 599227;
      if (tickAcc_ >= 532670000) {
        tickAcc_ -= 532670000;
        tickPending_ = true;
      }
      z80_.SetIrq(tickPending_);
      // 3,579,545 Z80 cycles per second / 53,267 samples.
      z80Acc_ += 3579545;
      const int cycles = z80Acc_ / YM2612::kNativeRate;
      z80Acc_ %= YM2612::kNativeRate;
      if (cycles > 0) {
        // Carry instruction overshoot as debt: discarding
        // it ran the Z80 ~4-8% fast (DAC samples sharp).
        const int ran = z80_.Run(cycles);
        z80Acc_ -= (ran - cycles) * YM2612::kNativeRate;
      }
      // Wedge watchdog (BUGS.md P-43): sequence 47 (the
      // woodbreak sample) drives the retail driver into a
      // state it never leaves in the port — its DAC chunk
      // refill computes a copy length of 0, LDIR with BC=0
      // copies 64 KB over the driver's own RAM, code and
      // stack, and execution runs away into the ROM bank
      // window and stops in sample data. Music and effects
      // then stay dead for the rest of the session while
      // the game plays on. A live driver shows none of
      // these signs for more than a sample or two (it
      // accepts its heartbeat tick the sample it is
      // raised, halts only with interrupts enabled, and
      // never executes from the bank window), so half a
      // second of them means the driver is gone: reset it
      // and restart the music instead of losing the
      // session's sound.
      if ((z80_.Halted() && !z80_.InterruptsEnabled()) ||
          z80_.PC() >= 0x8000 || tickPending_) {
        if (++wedgeSamples_ >= 26633) RecoverFromWedge();
      } else {
        wedgeSamples_ = 0;
      }
    }
    int16_t l, r;
    YmGenerate(l, r);
    const int32_t p = psg_.Generate() / 2;
    int32_t ol = l + p, orr = r + p;
    // DC-blocking high-pass (~8 Hz): the YM DAC idle
    // offset (+756) never reaches speakers on hardware.
    {
      const float in[2] = {static_cast<float>(ol),
                           static_cast<float>(orr)};
      int32_t filtered[2];
      for (int ch = 0; ch < 2; ++ch) {
        const float y = in[ch] - dcPrevIn_[ch] + 0.99906f * dcPrevOut_[ch];
        dcPrevIn_[ch] = in[ch];
        dcPrevOut_[ch] = y;
        filtered[ch] = static_cast<int32_t>(y);
      }
      ol = filtered[0];
      orr = filtered[1];
    }
    if (ol > 32767) ol = 32767;
    if (ol < -32768) ol = -32768;
    if (orr > 32767) orr = 32767;
    if (orr < -32768) orr = -32768;
    out[2 * i] = static_cast<int16_t>(ol);
    out[2 * i + 1] = static_cast<int16_t>(orr);
  }
}

}  // namespace openstallone::audio
