// romtest - OpenStallone's headless ROM check, in the spirit of
// Pearl's simtest: no window, no SDL, deterministic output.
//
//   romtest <cliffhanger-rom> [--devdata <dir>] [--wide]
//
// Always: verifies the ROM (Genesis header + CRC32 against the
// known US retail dump), locates Level 1's packed assets in it,
// and tries the SWD decompressor on them.
//
// --devdata <dir> additionally renders Level 1's background
// through Blast16 from a directory of UNPACKED level files
// (LVL1BV1.CHR/.BLK, LVL1B.MAP/.PAL from the source package).
// That path exists to verify the level->renderer wiring against
// known-good data while DecompressSwd is still being ported;
// the shipped game will only ever read the ROM.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/level_loader.h"
#include "game/rom_image.h"
#include "game/swd.h"
#include "src/render/blast16/blast16_renderer.h"

using namespace daybreak::render::blast16;
using namespace openstallone;

static std::vector<uint8_t> ReadFile(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return {};
  std::fseek(f, 0, SEEK_END);
  const long n = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  std::vector<uint8_t> d(static_cast<size_t>(n));
  std::fread(d.data(), 1, d.size(), f);
  std::fclose(f);
  return d;
}

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: romtest <cliffhanger-rom> [--devdata <dir>] [--wide]\n");
    return 2;
  }
  std::string devdata;
  bool wide = false;
  for (int i = 2; i < argc; ++i) {
    if (std::strcmp(argv[i], "--devdata") == 0 && i + 1 < argc)
      devdata = argv[++i];
    else if (std::strcmp(argv[i], "--wide") == 0)
      wide = true;
  }

  RomImage rom;
  if (!rom.Load(argv[1])) {
    std::printf("romtest FAIL: %s\n", rom.Error().c_str());
    return 1;
  }
  std::printf("rom: %zu bytes, header title \"%s\"\n", rom.Data().size(),
              rom.HeaderTitle().c_str());
  std::printf("rom: crc32 %08x - %s\n", rom.Crc32(),
              rom.IsKnownRetail() ? "known US retail dump"
                                  : "NOT the known US retail dump");

  // Packed Level 1 background assets, straight out of the ROM.
  const PackedAsset assets[3] = {kLevel1BackgroundPatterns,
                                 kLevel1BackgroundBlocks,
                                 kLevel1BackgroundMap};
  const char* names[3] = {"patterns", "blocks", "map"};
  bool swdOk = true;
  for (int i = 0; i < 3; ++i) {
    std::vector<uint8_t> out(assets[i].unpackedSize);
    const int n = DecompressSwd(rom.Data().data() + assets[i].romOffset,
                                assets[i].packedSize, out.data(), out.size());
    std::printf("rom: level1 background %-8s packed %zu @ %06zx -> %s\n",
                names[i], assets[i].packedSize, assets[i].romOffset,
                n >= 0 ? "decompressed" : "SWD NOT PORTED YET");
    if (n < 0) swdOk = false;
  }

  if (!devdata.empty()) {
    auto chr = ReadFile(devdata + "/LVL1BV1.CHR");
    auto blk = ReadFile(devdata + "/LVL1BV1.BLK");
    auto map = ReadFile(devdata + "/LVL1B.MAP");
    auto pal = ReadFile(devdata + "/LVL1B.PAL");
    if (chr.empty() || blk.empty() || map.empty() || pal.empty()) {
      std::printf("romtest FAIL: devdata dir is missing level files\n");
      return 1;
    }
    Blast16Renderer renderer;
    if (wide) {
      Blast16Config cfg;
      cfg.displayWidth = kWideWidth;
      renderer.Reset(cfg);
    }
    BuildLevelBackground(renderer, LevelArt{chr, blk, map, pal});
    renderer.Render();
    const uint64_t want =
        wide ? 0x5901c970cc62aedaULL : 0x218cce3458b3a7feULL;
    std::printf("devdata: level1 background hash %016llx - %s\n",
                (unsigned long long)renderer.FrameHash(),
                renderer.FrameHash() == want ? "MATCH" : "MISMATCH");
    if (renderer.FrameHash() != want) return 1;
  }

  std::printf("RESULT romtest %s (rom verified; swd %s)\n",
              rom.IsKnownRetail() ? "ok" : "ok-unknown-dump",
              swdOk ? "ported" : "pending");
  return 0;
}
