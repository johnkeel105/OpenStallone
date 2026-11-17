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

}  // namespace openstallone
