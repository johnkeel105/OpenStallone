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
  std::string dumpframe;
  bool wide = false;
  for (int i = 2; i < argc; ++i) {
    if (std::strcmp(argv[i], "--devdata") == 0 && i + 1 < argc)
      devdata = argv[++i];
    else if (std::strcmp(argv[i], "--dumpframe") == 0 && i + 1 < argc)
      dumpframe = argv[++i];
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

  // Packed Level 1 background assets, straight out of the ROM,
  // decompressed with the ported SWD routine and fingerprinted
  // against the known unpacked data (CRC32 of the retail dump's
  // decompressed blocks).
  const PackedAsset assets[6] = {kLevel1PatternsA, kLevel1BlocksA, kLevel1MapA,
                                 kLevel1BackgroundPatterns,
                                 kLevel1BackgroundBlocks, kLevel1BackgroundMap};
  const char* names[6] = {"fg patterns", "fg blocks", "fg map",
                          "bg patterns", "bg blocks", "bg map"};
  const uint32_t wantCrc[6] = {0xb4bc3c99, 0x17936875, 0x27f98a84,
                               0xa3d5cc98, 0xbf68a6e0, 0x49091d1c};
  bool swdOk = true;
  for (int i = 0; i < 6; ++i) {
    std::vector<uint8_t> out(assets[i].unpackedSize);
    const int n = DecompressSwd(rom.Data().data() + assets[i].romOffset,
                                assets[i].packedSize, out.data(), out.size());
    const uint32_t crc =
        n >= 0 ? ComputeCrc32(out.data(), static_cast<size_t>(n)) : 0;
    const bool ok = n == static_cast<int>(assets[i].unpackedSize) &&
                    crc == wantCrc[i];
    std::printf("rom: level1 %-11s packed %zu @ %06zx -> %s\n", names[i],
                assets[i].packedSize, assets[i].romOffset,
                ok ? "decompressed, crc match" : "FAILED");
    if (!ok) swdOk = false;
  }
  if (!swdOk) return 1;

  // Inventory: every level's six assets, located through the
  // ROM's own pointer vectors and decompressed. Proves the
  // loader generalises beyond Level 1.
  {
    std::vector<uint8_t> scratch(65536);
    bool invOk = true;
    for (int lvl = 0; lvl < kLevelCount; ++lvl) {
      const LevelVectors v = ReadLevelVectors(rom, lvl);
      const uint32_t ptrs[6] = {v.patternsA, v.patternsB, v.blocksA,
                                v.blocksB, v.mapA, v.mapB};
      int sizes[6];
      for (int k = 0; k < 6; ++k) {
        sizes[k] = DecompressSwd(rom.Data().data() + ptrs[k],
                                 rom.Data().size() - ptrs[k], scratch.data(),
                                 scratch.size());
        if (sizes[k] <= 0) invOk = false;
      }
      std::printf(
          "rom: level %2d assets: chrA %d chrB %d blkA %d blkB %d mapA %d "
          "mapB %d\n",
          lvl, sizes[0], sizes[1], sizes[2], sizes[3], sizes[4], sizes[5]);
    }
    if (!invOk) {
      std::printf("romtest FAIL: inventory decompress failed\n");
      return 1;
    }
  }

  // Level dimensions: wide_v / deep_v (MAIN.S set_dims) must
  // predict each level's decompressed plane A map size
  // exactly (blocks wide x blocks deep x 2 bytes), and every
  // plane B map must be the fixed 32x16-block plane.
  {
    std::vector<uint8_t> scratch(65536);
    bool dimOk = true;
    for (int lvl = 0; lvl < kLevelDimsCount; ++lvl) {
      const LevelDims dims = ReadLevelDims(rom, lvl);
      const LevelVectors v = ReadLevelVectors(rom, lvl);
      const int mapA = DecompressSwd(rom.Data().data() + v.mapA,
                                     rom.Data().size() - v.mapA,
                                     scratch.data(), scratch.size());
      const int mapB = DecompressSwd(rom.Data().data() + v.mapB,
                                     rom.Data().size() - v.mapB,
                                     scratch.data(), scratch.size());
      const int wantA = dims.mapBlocksWide * dims.mapBlocksDeep * 2;
      const int wantB = kLevel1BackgroundMapBlocksWide *
                        kBackgroundMapBlocksHigh * 2;
      const bool ok = mapA == wantA && mapB == wantB &&
                      dims.mapRowBytes == dims.mapBlocksWide * 2;
      std::printf(
          "rom: level %2d dims: plane A %3d x %3d blocks (row %d "
          "bytes), mapA %d bytes - %s\n",
          lvl, dims.mapBlocksWide, dims.mapBlocksDeep,
          dims.mapRowBytes, mapA, ok ? "ok" : "FAILED");
      if (!ok) dimOk = false;
    }
    if (!dimOk) {
      std::printf("romtest FAIL: level dims mismatch\n");
      return 1;
    }
  }

  // Spawn/collision tables: every level's detect_tab +
  // trigger lists, located through the set_tables vectors.
  {
    bool tabOk = true;
    for (int lvl = 0; lvl < kTableLevelCount; ++lvl) {
      const SpawnTables st = LoadSpawnTables(rom, lvl, 2048);
      const bool ok = !st.defs.empty() && st.defs.size() < 1024 &&
                      st.dats.size() == st.defs.size() &&
                      st.detectTab.size() == 2048;
      std::printf("rom: level %2d spawn tables: %zu defs, %zu dats - %s\n",
                  lvl, st.defs.size(), st.dats.size(), ok ? "ok" : "FAILED");
      if (!ok) tabOk = false;
    }
    if (!tabOk) {
      std::printf("romtest FAIL: spawn table parse failed\n");
      return 1;
    }
  }

  // ROM-only render: Level 1's background built entirely from
  // the ROM - decompressed patterns/blocks/map plus palette
  // bank 1 (the only bank the background's name words select).
  {
    std::vector<uint8_t> chr(kLevel1BackgroundPatterns.unpackedSize);
    std::vector<uint8_t> blk(kLevel1BackgroundBlocks.unpackedSize);
    std::vector<uint8_t> map(kLevel1BackgroundMap.unpackedSize);
    DecompressSwd(rom.Data().data() + kLevel1BackgroundPatterns.romOffset,
                  kLevel1BackgroundPatterns.packedSize, chr.data(), chr.size());
    DecompressSwd(rom.Data().data() + kLevel1BackgroundBlocks.romOffset,
                  kLevel1BackgroundBlocks.packedSize, blk.data(), blk.size());
    DecompressSwd(rom.Data().data() + kLevel1BackgroundMap.romOffset,
                  kLevel1BackgroundMap.packedSize, map.data(), map.size());
    std::vector<uint8_t> pal(128, 0);
    std::memcpy(pal.data() + 32,
                rom.Data().data() + kLevel1PalettePoolOffset + 32, 32);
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
    std::printf("rom: level1 background render hash %016llx - %s\n",
                (unsigned long long)renderer.FrameHash(),
                renderer.FrameHash() == want ? "MATCH" : "MISMATCH");
    if (renderer.FrameHash() != want) return 1;
  }

  // ROM-only composite: Level 1's start window, both planes.
  // Plane A patterns at tile base 0, plane B's at base 456
  // (plane A's tile count); palettes are Level 1's four pool
  // banks. Verified pixel-exact against an independent decode.
  {
    auto load = [&](const PackedAsset& a) {
      std::vector<uint8_t> out(a.unpackedSize);
      DecompressSwd(rom.Data().data() + a.romOffset, a.packedSize, out.data(),
                    out.size());
      return out;
    };
    auto chrA = load(kLevel1PatternsA);
    auto blkA = load(kLevel1BlocksA);
    auto mapA = load(kLevel1MapA);
    auto chrB = load(kLevel1BackgroundPatterns);
    auto blkB = load(kLevel1BackgroundBlocks);
    auto mapB = load(kLevel1BackgroundMap);
    std::vector<uint8_t> pal(128);
    std::memcpy(pal.data(), rom.Data().data() + kLevel1PalettePoolOffset, 128);
    Blast16Renderer renderer;
    if (wide) {
      Blast16Config cfg;
      cfg.displayWidth = kWideWidth;
      renderer.Reset(cfg);
    }
    const int baseB = static_cast<int>(chrA.size() / kTileBytes);
    BuildPlane(renderer, Plane::A, LevelArt{chrA, blkA, mapA, pal},
               kLevel1ForegroundMapBlocksWide, 0);
    BuildPlane(renderer, Plane::B, LevelArt{chrB, blkB, mapB, pal},
               kLevel1BackgroundMapBlocksWide, baseB);
    renderer.Render();
    std::printf("rom: level1 composite render hash %016llx - %s\n",
                (unsigned long long)renderer.FrameHash(),
                (!wide && renderer.FrameHash() == 0x85ef3ba564ac6261ULL)
                    ? "MATCH"
                    : (wide ? "wide" : "MISMATCH"));
    if (!wide && renderer.FrameHash() != 0x85ef3ba564ac6261ULL) return 1;
    if (!dumpframe.empty()) {
      FILE* f = std::fopen(dumpframe.c_str(), "wb");
      if (f) {
        std::fwrite(renderer.FrameData(), 1,
                    static_cast<size_t>(renderer.DisplayWidth()) *
                        kScreenHeight * 4,
                    f);
        std::fclose(f);
      }
    }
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

  std::printf("RESULT romtest %s (rom verified; swd byte-exact)\n",
              rom.IsKnownRetail() ? "ok" : "ok-unknown-dump");
  return 0;
}
