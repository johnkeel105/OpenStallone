// audiotest — headless GEMS playback check. Loads a ROM,
// starts a sequence on the emulated GEMS driver (Z80 + YM2612
// + PSG, all fed from the ROM), renders stereo audio at the
// YM2612 native rate, resamples to 44.1 kHz and writes a WAV.
// Reports peak/RMS and an FNV-1a hash of the native-rate
// samples so repeat runs can be checked for determinism.
//
// Usage: audiotest <rom> [seqId] [seconds] [out.wav]
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <span>
#include <string>
#include <vector>

#include "../../audio/gems_player.h"
#include "../../game/rom_image.h"

namespace {

void WriteWav(const char* path, const std::vector<int16_t>& samples,
              int rate) {
  FILE* f = std::fopen(path, "wb");
  if (!f) return;
  const uint32_t dataBytes =
      static_cast<uint32_t>(samples.size()) * 2;
  auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
  auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
  std::fwrite("RIFF", 1, 4, f);
  u32(36 + dataBytes);
  std::fwrite("WAVEfmt ", 1, 8, f);
  u32(16);
  u16(1);  // PCM
  u16(2);  // stereo
  u32(static_cast<uint32_t>(rate));
  u32(static_cast<uint32_t>(rate) * 4);
  u16(4);
  u16(16);
  std::fwrite("data", 1, 4, f);
  u32(dataBytes);
  std::fwrite(samples.data(), 2, samples.size(), f);
  std::fclose(f);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: audiotest <rom> [seq] [seconds] [wav]\n");
    return 2;
  }
  const int seq = argc > 2 ? std::atoi(argv[2]) : 0;
  const int seconds = argc > 3 ? std::atoi(argv[3]) : 8;
  const char* wavPath = argc > 4 ? argv[4] : "audiotest.wav";

  openstallone::RomImage rom;
  if (!rom.Load(argv[1])) {
    std::fprintf(stderr, "audiotest: cannot load rom: %s\n",
                 rom.Error().c_str());
    return 1;
  }
  openstallone::audio::GemsPlayer player;
  if (const char* core = std::getenv("OS_YM_CORE")) {
    if (std::strcmp(core, "cleanroom") == 0 ||
        std::strcmp(core, "clean-room") == 0)
      player.SetYmCore(openstallone::audio::YmCore::CleanRoom);
  }
  std::printf("audiotest: YM core %s\n",
              player.GetYmCore() == openstallone::audio::YmCore::Ymfm
                  ? "ymfm"
                  : "cleanroom");
  if (!player.Init(rom.Data())) {
    std::fprintf(stderr, "audiotest: GEMS block not found in rom\n");
    return 1;
  }
  player.StartSong(seq);

  const int nativeFrames = seconds * openstallone::audio::YM2612::kNativeRate;
  std::vector<int16_t> native(static_cast<size_t>(nativeFrames) * 2);
  // Render in 1/10 s chunks so the driver settles like real time.
  const int chunk = openstallone::audio::YM2612::kNativeRate / 10;
  for (int done = 0; done < nativeFrames; done += chunk) {
    const int n = std::min(chunk, nativeFrames - done);
    player.Render(native.data() + static_cast<size_t>(done) * 2, n);
  }

  double sumSq = 0;
  int peak = 0;
  uint64_t hash = 1469598103934665603ull;
  for (int16_t s : native) {
    const int v = s;
    sumSq += static_cast<double>(v) * v;
    if (std::abs(v) > peak) peak = std::abs(v);
    hash ^= static_cast<uint64_t>(static_cast<uint16_t>(s));
    hash *= 1099511628211ull;
  }
  const double rms =
      std::sqrt(sumSq / static_cast<double>(native.size()));
  std::printf("audiotest: seq %d, %d s, peak %d, rms %.1f, hash %016llx\n",
              seq, seconds, peak, rms,
              static_cast<unsigned long long>(hash));
  std::printf("audiotest: %s\n", rms > 50.0 ? "NON-SILENT" : "SILENT?");

  // Linear resample 53,267 -> 44,100 for a listenable WAV.
  const int outFrames = seconds * 44100;
  std::vector<int16_t> out(static_cast<size_t>(outFrames) * 2);
  const double step = 53267.0 / 44100.0;
  for (int i = 0; i < outFrames; ++i) {
    const double pos = i * step;
    const int i0 = static_cast<int>(pos);
    const double frac = pos - i0;
    for (int c = 0; c < 2; ++c) {
      const double a = native[static_cast<size_t>(i0) * 2 + c];
      const double b =
          native[static_cast<size_t>(std::min(i0 + 1, nativeFrames - 1)) * 2 + c];
      out[static_cast<size_t>(i) * 2 + c] =
          static_cast<int16_t>(a + (b - a) * frac);
    }
  }
  WriteWav(wavPath, out, 44100);
  std::printf("audiotest: wrote %s\n", wavPath);
  return rms > 50.0 ? 0 : 1;
}
