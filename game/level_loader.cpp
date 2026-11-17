#include "game/level_loader.h"

namespace openstallone {
namespace {

uint16_t BE16(std::span<const uint8_t> d, size_t off) {
  return static_cast<uint16_t>((d[off] << 8) | d[off + 1]);
}

}  // namespace

void BuildLevelBackground(daybreak::render::blast16::Blast16Renderer& renderer,
                          const LevelArt& art) {
  using namespace daybreak::render::blast16;
  renderer.LoadTiles(0, art.patterns.data(), art.patterns.size());
  for (int p = 0; p < 4; ++p) {
    uint16_t cram[16];
    for (int i = 0; i < 16; ++i)
      cram[i] = BE16(art.palettes, (static_cast<size_t>(p) * 16 + i) * 2);
    renderer.SetPalette(p, cram);
  }
  for (int by = 0; by < art.mapBlocksHigh; ++by) {
    for (int bx = 0; bx < art.mapBlocksWide; ++bx) {
      const size_t off =
          BE16(art.map, (static_cast<size_t>(by) * art.mapBlocksWide + bx) * 2);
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
