#include "game/level_loader.h"

#include "game/rom_image.h"

namespace openstallone {
namespace {

uint16_t BE16(std::span<const uint8_t> d, size_t off) {
  return static_cast<uint16_t>((d[off] << 8) | d[off + 1]);
}

void LoadPalettes(daybreak::render::blast16::Blast16Renderer& renderer,
                  std::span<const uint8_t> palettes) {
  using namespace daybreak::render::blast16;
  for (int p = 0; p < 4; ++p) {
    uint16_t cram[kPaletteSize];
    for (int i = 0; i < kPaletteSize; ++i)
      cram[i] = BE16(palettes, (static_cast<size_t>(p) * kPaletteSize + i) * 2);
    renderer.SetPalette(p, cram);
  }
}

}  // namespace

LevelVectors ReadLevelVectors(const RomImage& rom, int level) {
  auto entry = [&](size_t vector) {
    return rom.Read32(vector + static_cast<size_t>(level) * 4);
  };
  return LevelVectors{entry(kCharAVector), entry(kCharBVector),
                      entry(kBlockAVector), entry(kBlockBVector),
                      entry(kMapAVector), entry(kMapBVector)};
}

LevelDims ReadLevelDims(const RomImage& rom, int level) {
  const auto& d = rom.Data();
  auto word = [&](size_t vector) {
    const size_t off = vector + static_cast<size_t>(level) * 2;
    return static_cast<int>((d[off] << 8) | d[off + 1]);
  };
  const int wide = word(kWideVector);  // tiles; == row bytes
  const int deep = word(kDeepVector);  // tiles
  return LevelDims{wide / 2, deep / 2, wide};
}

void BuildPlane(daybreak::render::blast16::Blast16Renderer& renderer,
                daybreak::render::blast16::Plane plane, const LevelArt& art,
                int mapBlocksWide, int tileBase, int windowBlockX,
                int windowBlockY, int planeBlocksWide, int planeBlocksHigh) {
  using namespace daybreak::render::blast16;
  LoadPalettes(renderer, art.palettes);
  renderer.LoadTiles(static_cast<uint32_t>(tileBase), art.patterns.data(),
                     art.patterns.size());
  for (int by = 0; by < planeBlocksHigh; ++by) {
    for (int bx = 0; bx < planeBlocksWide; ++bx) {
      const size_t mi =
          (static_cast<size_t>(windowBlockY + by) * mapBlocksWide +
           (windowBlockX + bx)) *
          2;
      if (mi + 1 >= art.map.size()) continue;
      const uint16_t blockOffset = BE16(art.map, mi);
      for (int j = 0; j < 4; ++j) {
        const size_t bi = static_cast<size_t>(blockOffset) + j * 2;
        if (bi + 1 >= art.blocks.size()) continue;
        uint16_t name = BE16(art.blocks, bi);
        const uint16_t tile =
            static_cast<uint16_t>((name & 0x07ff) + tileBase);
        name = static_cast<uint16_t>((name & ~0x07ff) | (tile & 0x07ff));
        renderer.SetCell(plane, bx * 2 + (j & 1), by * 2 + (j >> 1), name);
      }
    }
  }
}

void BuildLevelBackground(daybreak::render::blast16::Blast16Renderer& renderer,
                          const LevelArt& art) {
  using namespace daybreak::render::blast16;
  renderer.LoadTiles(0, art.patterns.data(), art.patterns.size());
  LoadPalettes(renderer, art.palettes);
  const int mapBlocksHigh =
      static_cast<int>(art.map.size() / 2) / kLevel1BackgroundMapBlocksWide;
  for (int by = 0; by < mapBlocksHigh; ++by) {
    for (int bx = 0; bx < kLevel1BackgroundMapBlocksWide; ++bx) {
      const size_t off =
          BE16(art.map, (static_cast<size_t>(by) *
                             kLevel1BackgroundMapBlocksWide +
                         bx) *
                            2);
      for (int j = 0; j < 4; ++j) {
        const int cx = bx * 2 + (j & 1);
        const int cy = by * 2 + (j >> 1);
        renderer.SetCell(Plane::B, cx, cy, BE16(art.blocks, off + j * 2));
      }
    }
  }
  // Plane A transparent: point every cell at an empty tile in
  // the last pattern slot.
  const uint8_t empty[kTileBytes] = {};
  renderer.LoadTiles(2047, empty, kTileBytes);
  renderer.FillPlane(Plane::A, MakeName(false, 0, false, false, 2047));
}


SpawnTables LoadSpawnTables(const RomImage& rom, int level,
                            size_t detectBytes) {
  SpawnTables out;
  const auto& d = rom.Data();
  auto entry = [&](size_t vector) {
    return rom.Read32(vector + static_cast<size_t>(level) * 4);
  };
  const uint32_t detPtr = entry(kDetectVector);
  const uint32_t trgPtr = entry(kTrigVector);
  const uint32_t datPtr = entry(kTrigDatVector);
  if (detPtr + detectBytes <= d.size()) {
    out.detectTab.assign(d.begin() + detPtr, d.begin() + detPtr + detectBytes);
  }
  auto be16s = [&](size_t off) {
    return static_cast<int16_t>(
        static_cast<uint16_t>((d[off] << 8) | d[off + 1]));
  };
  // Spawn defs: 8 bytes each, terminated by pal/typ == -1.
  for (size_t off = trgPtr; off + 8 <= d.size(); off += 8) {
    if (d[off] == 0xff && d[off + 1] == 0xff) break;
    TriggerDef def;
    def.pal = static_cast<int8_t>(d[off]);
    def.typ = d[off + 1];
    def.x = be16s(off + 2);
    def.y = be16s(off + 4);
    def.nrg = d[off + 6];
    def.varia = d[off + 7];
    out.defs.push_back(def);
  }
  // Data entries: 14 bytes each, parallel to the defs.
  for (size_t k = 0; k < out.defs.size(); ++k) {
    const size_t off = datPtr + k * 14;
    if (off + 14 > d.size()) break;
    TriggerDat dat;
    dat.st = static_cast<uint16_t>(be16s(off));
    dat.st1 = static_cast<uint16_t>(be16s(off + 2));
    dat.st2 = static_cast<uint16_t>(be16s(off + 4));
    dat.ram = static_cast<uint16_t>(be16s(off + 6));
    dat.tmp1 = d[off + 8];
    dat.tmp1a = d[off + 9];
    dat.tmp2 = d[off + 10];
    dat.tmp2a = d[off + 11];
    dat.tmp3 = d[off + 12];
    dat.tmp3a = d[off + 13];
    out.dats.push_back(dat);
  }
  // The walk ends on the pal/typ == -1 terminator.
  out.defs.push_back(TriggerDef{-1, 0xff, 0, 0, 0, 0});
  out.dats.push_back(TriggerDat{});
  return out;
}

}  // namespace openstallone
