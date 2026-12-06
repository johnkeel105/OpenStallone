// Blast16 — Daybreak's classic 16-bit renderer: Genesis/Mega Drive style
// tile rasteriser (the VDP model). See blast16_renderer.h and
// docs/blast16.md. Pure CPU, no dependencies beyond the standard
// library: scanline compositing in the hardware's display
// priority order — backdrop, plane B low, plane A low, sprite
// low, plane B high, plane A high, sprite high.
#include "blast16/blast16_renderer.h"

#include <algorithm>
#include <cstring>

namespace daybreak::render::blast16 {
namespace {

// The 3-bit to 8-bit colour level table: spreads 0..7 across the
// full range instead of leaving the picture dark (a plain shift
// tops out at 224). This is the table Genesis emulators ship.
constexpr std::array<uint8_t, 8> kColourLevels = {0,   52,  87,  116,
                                                  144, 172, 208, 255};

int ClampPlaneSize(int cells) {
  if (cells <= 32) return 32;
  if (cells <= 64) return 64;
  return 128;
}

int Wrap(int value, int size) {
  int r = value % size;
  return r < 0 ? r + size : r;
}

// Layer ranks for the display-priority table: higher wins.
constexpr int kRankBackdrop = 0;
constexpr int kRankBLow = 1;
constexpr int kRankALow = 2;
constexpr int kRankSpriteLow = 3;
constexpr int kRankBHigh = 4;
constexpr int kRankAHigh = 5;
constexpr int kRankSpriteHigh = 6;

}  // namespace

Rgba ExpandCram(uint16_t cram) {
  Rgba out;
  out.r = kColourLevels[(cram >> 1) & 7];
  out.g = kColourLevels[(cram >> 5) & 7];
  out.b = kColourLevels[(cram >> 9) & 7];
  out.a = 255;
  return out;
}

void Blast16Renderer::SetDisplayWidth(int width) {
  displayWidth_ = std::clamp(width, 128, kMaxDisplayWidth);
  displayWidth_ -= displayWidth_ % 16;
  config_.displayWidth = displayWidth_;
  // The frame buffer is sized by the display width (Reset
  // assigns it); resizing here is load-bearing — without
  // it Render writes past the old allocation and the
  // widescreen toggle crashes (Tyler, 2026-12-04).
  frame_.assign(static_cast<size_t>(displayWidth_) * kScreenHeight * 4, 0);
}

void Blast16Renderer::Reset(const Blast16Config& cfg) {
  config_ = cfg;
  // Sanitise the display width like RenderConfig sanitises MSAA:
  // clamp to the supported range and snap down to a whole
  // vertical-scroll column pair (16px). Config() reports the
  // effective value, never the raw ask.
  displayWidth_ = std::clamp(cfg.displayWidth, 128, kMaxDisplayWidth);
  displayWidth_ -= displayWidth_ % 16;
  config_.displayWidth = displayWidth_;
  planeW_ = ClampPlaneSize(cfg.planeWidthCells);
  planeH_ = ClampPlaneSize(cfg.planeHeightCells);
  tiles_.fill(0);
  cram_ = {};
  bgPalette_ = 0;
  bgIndex_ = 0;
  for (auto& plane : planes_) {
    plane.assign(static_cast<size_t>(planeW_) * planeH_, 0);
  }
  fullH_ = {0, 0};
  fullV_ = {0, 0};
  hScrollMode_ = HScrollMode::Full;
  vScrollMode_ = VScrollMode::Full;
  lineScroll_ = {};
  columnScroll_ = {};
  windowEnabled_ = false;
  windowHCells_ = 0;
  windowFromRight_ = false;
  windowVCells_ = 0;
  windowFromBottom_ = false;
  ClearSprites();
  frame_.assign(static_cast<size_t>(displayWidth_) * kScreenHeight * 4, 0);
}

void Blast16Renderer::LoadTiles(uint32_t firstTile, const uint8_t* data,
                                size_t bytes) {
  if (data == nullptr || bytes == 0 || firstTile >= kMaxTiles) return;
  const size_t offset = static_cast<size_t>(firstTile) * kTileBytes;
  const size_t room = tiles_.size() - offset;
  std::memcpy(tiles_.data() + offset, data, std::min(bytes, room));
}

int Blast16Renderer::TilePixel(uint32_t tile, int x, int y) const {
  if (tile >= kMaxTiles || x < 0 || x >= kTileWidth || y < 0 ||
      y >= kTileHeight) {
    return 0;
  }
  const uint8_t byte =
      tiles_[static_cast<size_t>(tile) * kTileBytes + y * 4 + x / 2];
  return (x & 1) == 0 ? (byte >> 4) & 0xF : byte & 0xF;
}

void Blast16Renderer::SetPaletteColor(int palette, int index, uint16_t cram) {
  if (palette < 0 || palette >= kPaletteCount || index < 0 ||
      index >= kPaletteSize) {
    return;
  }
  cram_[palette][index] = cram;
}

void Blast16Renderer::SetPalette(int palette,
                                 const uint16_t cram[kPaletteSize]) {
  if (palette < 0 || palette >= kPaletteCount || cram == nullptr) return;
  for (int i = 0; i < kPaletteSize; ++i) cram_[palette][i] = cram[i];
}

uint16_t Blast16Renderer::PaletteColor(int palette, int index) const {
  if (palette < 0 || palette >= kPaletteCount || index < 0 ||
      index >= kPaletteSize) {
    return 0;
  }
  return cram_[palette][index];
}

void Blast16Renderer::SetBackgroundColor(int palette, int index) {
  if (palette < 0 || palette >= kPaletteCount || index < 0 ||
      index >= kPaletteSize) {
    return;
  }
  bgPalette_ = palette;
  bgIndex_ = index;
}

void Blast16Renderer::SetCell(Plane plane, int cellX, int cellY,
                              uint16_t name) {
  const int p = static_cast<int>(plane);
  if (p < 0 || p >= kPlaneCount || cellX < 0 || cellX >= planeW_ ||
      cellY < 0 || cellY >= planeH_) {
    return;
  }
  planes_[p][static_cast<size_t>(cellY) * planeW_ + cellX] = name;
}

uint16_t Blast16Renderer::GetCell(Plane plane, int cellX, int cellY) const {
  const int p = static_cast<int>(plane);
  if (p < 0 || p >= kPlaneCount || cellX < 0 || cellX >= planeW_ ||
      cellY < 0 || cellY >= planeH_) {
    return 0;
  }
  return planes_[p][static_cast<size_t>(cellY) * planeW_ + cellX];
}

void Blast16Renderer::FillPlane(Plane plane, uint16_t name) {
  const int p = static_cast<int>(plane);
  if (p < 0 || p >= kPlaneCount) return;
  std::fill(planes_[p].begin(), planes_[p].end(), name);
}

void Blast16Renderer::SetScroll(Plane plane, int h, int v) {
  const int p = static_cast<int>(plane);
  if (p < 0 || p > 1) return;  // the window never scrolls
  fullH_[p] = h;
  fullV_[p] = v;
}

void Blast16Renderer::SetLineScroll(int line, int hA, int hB) {
  if (line < 0 || line >= kScreenHeight) return;
  lineScroll_[line] = {hA, hB};
}

void Blast16Renderer::SetColumnScroll(int columnPair, int vA, int vB) {
  if (columnPair < 0 ||
      columnPair >= static_cast<int>(columnScroll_.size())) {
    return;
  }
  columnScroll_[columnPair] = {vA, vB};
}

void Blast16Renderer::SetWindow(int hCells, bool fromRight, int vCells,
                                bool fromBottom) {
  windowEnabled_ = true;
  windowHCells_ = std::clamp(hCells, 0, displayWidth_ / kTileWidth);
  windowFromRight_ = fromRight;
  windowVCells_ = std::clamp(vCells, 0, kScreenHeight / kTileHeight);
  windowFromBottom_ = fromBottom;
}

void Blast16Renderer::SetSprite(int index, const Sprite& sprite) {
  if (index < 0 || index >= kMaxSprites) return;
  sprites_[index] = sprite;
}

const Sprite& Blast16Renderer::GetSprite(int index) const {
  static const Sprite kEmpty{};
  if (index < 0 || index >= kMaxSprites) return kEmpty;
  return sprites_[index];
}

void Blast16Renderer::ClearSprites() {
  sprites_ = {};
  for (auto& s : sprites_) {
    s.x = -kSpriteCoordBias;  // parked fully off-screen
    s.y = -kSpriteCoordBias;
    s.widthCells = 1;
    s.heightCells = 1;
    s.link = 0;
  }
}

int Blast16Renderer::HScrollFor(Plane plane, int line) const {
  const int p = static_cast<int>(plane);
  switch (hScrollMode_) {
    case HScrollMode::PerLine:
      return lineScroll_[line][p];
    case HScrollMode::PerCell:
      return lineScroll_[line & ~7][p];
    case HScrollMode::Full:
    default:
      return fullH_[p];
  }
}

int Blast16Renderer::VScrollFor(Plane plane, int screenX) const {
  const int p = static_cast<int>(plane);
  if (vScrollMode_ == VScrollMode::PerColumn) {
    return columnScroll_[screenX / 16][p];
  }
  return fullV_[p];
}

bool Blast16Renderer::WindowActive(int screenX, int screenY) const {
  if (!windowEnabled_) return false;
  const bool inH = windowFromRight_
                       ? screenX >= windowHCells_ * kTileWidth
                       : screenX < windowHCells_ * kTileWidth;
  const bool inV = windowFromBottom_
                       ? screenY >= windowVCells_ * kTileHeight
                       : screenY < windowVCells_ * kTileHeight;
  // A zero extent on an axis means that axis does not gate the
  // window (a full-width HUD strip has no vertical partner).
  const bool hGates = windowHCells_ > 0;
  const bool vGates = windowVCells_ > 0;
  if (hGates && vGates) return inH && inV;
  if (hGates) return inH;
  if (vGates) return inV;
  return false;
}

Blast16Renderer::Sample Blast16Renderer::SamplePlane(Plane plane, int screenX,
                                                     int screenY, int hScroll,
                                                     int vScroll) const {
  Sample out;
  const int planePxW = planeW_ * kTileWidth;
  const int planePxH = planeH_ * kTileHeight;
  const int px = Wrap(screenX + hScroll, planePxW);
  const int py = Wrap(screenY + vScroll, planePxH);
  const uint16_t name = GetCell(plane, px / kTileWidth, py / kTileHeight);
  int tx = px % kTileWidth;
  int ty = py % kTileHeight;
  if (NameHFlip(name)) tx = kTileWidth - 1 - tx;
  if (NameVFlip(name)) ty = kTileHeight - 1 - ty;
  const int index = TilePixel(NameTile(name), tx, ty);
  if (index == 0) return out;  // palette index 0 is transparent
  out.opaque = true;
  out.priority = NamePriority(name);
  out.color = ExpandCram(cram_[NamePalette(name)][index]);
  return out;
}

Blast16Renderer::Sample Blast16Renderer::SampleWindow(int screenX,
                                                      int screenY) const {
  Sample out;
  // The window is not scrolled and does not wrap: cells outside
  // the map are empty.
  const uint16_t name = GetCell(Plane::Window, screenX / kTileWidth,
                                screenY / kTileHeight);
  int tx = screenX % kTileWidth;
  int ty = screenY % kTileHeight;
  if (NameHFlip(name)) tx = kTileWidth - 1 - tx;
  if (NameVFlip(name)) ty = kTileHeight - 1 - ty;
  const int index = TilePixel(NameTile(name), tx, ty);
  if (index == 0) return out;
  out.opaque = true;
  out.priority = NamePriority(name);
  out.color = ExpandCram(cram_[NamePalette(name)][index]);
  return out;
}

Blast16Renderer::Sample Blast16Renderer::SampleSprites(
    int screenX, int screenY, const std::array<int, kMaxSprites>& lineSprites,
    const std::array<int, kMaxSprites>& lineAllowances, int lineCount) const {
  Sample out;
  // The first opaque sprite in link order wins over later sprites.
  for (int i = 0; i < lineCount; ++i) {
    const Sprite& s = sprites_[lineSprites[i]];
    const int wPx = std::clamp(s.widthCells, 1, 4) * kTileWidth;
    const int hPx = std::clamp(s.heightCells, 1, 4) * kTileHeight;
    int dx = screenX - (s.x - kSpriteCoordBias);
    int dy = screenY - (s.y - kSpriteCoordBias);
    if (dx < 0 || dx >= wPx || dy < 0 || dy >= hPx) continue;
    // The line buffer fills in screen order: a sprite that
    // straddles the pixel budget contributes only its first
    // allowance pixels (before any horizontal flip).
    if (dx >= lineAllowances[i]) continue;
    if (NameHFlip(s.name)) dx = wPx - 1 - dx;
    if (NameVFlip(s.name)) dy = hPx - 1 - dy;
    // Sprite tiles are stored column-first: the tile index runs
    // down a column before stepping to the next one. The sum
    // wraps in the 11-bit pattern space, as the hardware's
    // VRAM addressing does.
    const uint32_t tile = (NameTile(s.name) +
                           static_cast<uint32_t>(dx / kTileWidth) *
                               std::clamp(s.heightCells, 1, 4) +
                           static_cast<uint32_t>(dy / kTileHeight)) &
                          0x07FFu;
    const int index = TilePixel(tile, dx % kTileWidth, dy % kTileHeight);
    if (index == 0) continue;
    out.opaque = true;
    out.priority = NamePriority(s.name);
    out.color = ExpandCram(cram_[NamePalette(s.name)][index]);
    return out;
  }
  return out;
}

void Blast16Renderer::Render() {
  // Scanline compositor (Vita speed pass, 2026-12-05): the
  // same priority rules and output as the per-pixel sampler
  // it replaces, restructured into per-layer passes over a
  // line buffer. Colours are expanded once per frame into a
  // 64-entry table, plane sizes are powers of two so wraps
  // are masks, and sprites are walked once per line instead
  // of once per pixel. Output is byte-identical to the
  // previous Render (checked by fuzzing the two against each
  // other over random VRAM/scroll/window/sprite states).
  uint32_t lut[kPaletteCount][kPaletteSize];
  for (int p = 0; p < kPaletteCount; ++p) {
    for (int i = 0; i < kPaletteSize; ++i) {
      const Rgba c = ExpandCram(cram_[p][i]);
      lut[p][i] = static_cast<uint32_t>(c.r) |
                  (static_cast<uint32_t>(c.g) << 8) |
                  (static_cast<uint32_t>(c.b) << 16) | 0xFF000000u;
    }
  }
  const uint32_t backdrop = lut[bgPalette_][bgIndex_];
  const int width = displayWidth_;
  const int planePxW = planeW_ * kTileWidth;
  const int planePxH = planeH_ * kTileHeight;
  const int maskX = planePxW - 1;  // plane sizes are 32/64/128 cells
  const int maskY = planePxH - 1;
  const uint8_t* tiles = tiles_.data();

  uint32_t lineColor[kMaxDisplayWidth];
  uint8_t lineRank[kMaxDisplayWidth];
  uint8_t spriteIdx[kMaxDisplayWidth];   // 0 = no sprite pixel
  uint16_t spriteName[kMaxDisplayWidth];

  // Pixel index from a name and in-tile coordinates (after flips).
  auto pixelOf = [tiles](uint16_t name, int tx, int ty) -> int {
    if (NameHFlip(name)) tx = kTileWidth - 1 - tx;
    if (NameVFlip(name)) ty = kTileHeight - 1 - ty;
    const uint8_t byte =
        tiles[static_cast<size_t>(NameTile(name)) * kTileBytes + ty * 4 +
              (tx >> 1)];
    return (tx & 1) == 0 ? (byte >> 4) & 0xF : byte & 0xF;
  };
  auto put = [&](int x, uint16_t name, int index, int lowRank,
                 int highRank) {
    if (index == 0) return;
    const int rank = NamePriority(name) ? highRank : lowRank;
    if (rank > lineRank[x]) {
      lineRank[x] = static_cast<uint8_t>(rank);
      lineColor[x] = lut[NamePalette(name)][index];
    }
  };
  // One scrolled plane over [x0, x1) of line y.
  auto drawPlane = [&](Plane plane, int y, int x0, int x1, int lowRank,
                       int highRank) {
    if (x0 >= x1) return;
    const int p = static_cast<int>(plane);
    const uint16_t* map = planes_[p].data();
    const int h = HScrollFor(plane, y);
    const bool perColumn = vScrollMode_ == VScrollMode::PerColumn;
    int v = fullV_[p];
    int x = x0;
    while (x < x1) {
      // Runs never cross a 16px column pair (vertical scroll
      // granularity) or a tile edge.
      if (perColumn) v = columnScroll_[x / 16][p];
      const int py = (y + v) & maskY;
      const uint16_t* row =
          map + static_cast<size_t>(py / kTileHeight) * planeW_;
      const int ty = py % kTileHeight;
      const int pairEnd = std::min(x1, perColumn ? (x / 16 + 1) * 16 : x1);
      while (x < pairEnd) {
        const int px = (x + h) & maskX;
        const uint16_t name = row[px / kTileWidth];
        int tx = px % kTileWidth;
        const int run = std::min(kTileWidth - tx, pairEnd - x);
        for (int k = 0; k < run; ++k, ++tx, ++x)
          put(x, name, pixelOf(name, tx, ty), lowRank, highRank);
      }
    }
  };

  for (int y = 0; y < kScreenHeight; ++y) {
    for (int x = 0; x < width; ++x) {
      lineColor[x] = backdrop;
      lineRank[x] = kRankBackdrop;
    }
    // Plane B.
    drawPlane(Plane::B, y, 0, width, kRankBLow, kRankBHigh);

    // Plane A, replaced by the window inside its region.
    int wx0 = 0, wx1 = 0;  // window span on this line
    if (windowEnabled_) {
      const bool hGates = windowHCells_ > 0;
      const bool vGates = windowVCells_ > 0;
      const bool inV = windowFromBottom_ ? y >= windowVCells_ * kTileHeight
                                         : y < windowVCells_ * kTileHeight;
      if ((hGates || vGates) && (!vGates || inV)) {
        if (hGates) {
          const int edge = std::min(windowHCells_ * kTileWidth, width);
          if (windowFromRight_) {
            wx0 = edge;
            wx1 = width;
          } else {
            wx0 = 0;
            wx1 = edge;
          }
        } else {
          wx0 = 0;
          wx1 = width;
        }
      }
    }
    if (wx1 <= wx0) {
      drawPlane(Plane::A, y, 0, width, kRankALow, kRankAHigh);
    } else {
      drawPlane(Plane::A, y, 0, wx0, kRankALow, kRankAHigh);
      drawPlane(Plane::A, y, wx1, width, kRankALow, kRankAHigh);
      // The window is not scrolled and does not wrap: cells
      // outside the map read as name 0 (tile 0), as GetCell.
      const int cy = y / kTileHeight;
      const int ty = y % kTileHeight;
      const uint16_t* map = planes_[static_cast<int>(Plane::Window)].data();
      for (int x = wx0; x < wx1; ++x) {
        const int cx = x / kTileWidth;
        const uint16_t name =
            (cx < planeW_ && cy < planeH_)
                ? map[static_cast<size_t>(cy) * planeW_ + cx]
                : static_cast<uint16_t>(0);
        put(x, name, pixelOf(name, x % kTileWidth, ty), kRankALow,
            kRankAHigh);
      }
    }

    // Sprites on this line, in link order, with the hardware
    // limits when they are switched on.
    std::array<int, kMaxSprites> lineSprites{};
    std::array<int, kMaxSprites> lineAllowances{};
    int lineCount = 0;
    int spritePixels = 0;
    {
      int index = 0;
      int guard = 0;
      while (guard++ < kMaxSprites) {
        const Sprite& s = sprites_[index];
        const int top = s.y - kSpriteCoordBias;
        const int hPx = std::clamp(s.heightCells, 1, 4) * kTileHeight;
        if (y >= top && y < top + hPx) {
          int allowance = std::clamp(s.widthCells, 1, 4) * kTileWidth;
          if (config_.strictSpriteLimits) {
            if (lineCount >= kMaxSpritesPerLine) break;
            // The hardware pixel budget is one per visible
            // pixel: 320 in classic mode (kMaxSpritePixelsPerLine),
            // the display width in wide mode. A sprite that
            // straddles the budget is clipped, not dropped.
            const int remaining = displayWidth_ - spritePixels;
            if (remaining <= 0) break;
            allowance = std::min(allowance, remaining);
            spritePixels += allowance;
          }
          lineSprites[lineCount] = index;
          lineAllowances[lineCount] = allowance;
          ++lineCount;
          if (config_.strictSpriteLimits && spritePixels >= displayWidth_)
            break;
        }
        if (s.link == 0 || s.link >= kMaxSprites || s.link == index) break;
        index = s.link;
      }
    }
    if (lineCount > 0) {
      // The first opaque sprite in link order wins: later
      // sprites only fill pixels still empty.
      std::memset(spriteIdx, 0, static_cast<size_t>(width));
      for (int i = 0; i < lineCount; ++i) {
        const Sprite& s = sprites_[lineSprites[i]];
        const int hc = std::clamp(s.heightCells, 1, 4);
        const int wPx = std::clamp(s.widthCells, 1, 4) * kTileWidth;
        const int hPx = hc * kTileHeight;
        const int left = s.x - kSpriteCoordBias;
        int dy = y - (s.y - kSpriteCoordBias);
        if (NameVFlip(s.name)) dy = hPx - 1 - dy;
        const int span = std::min(wPx, lineAllowances[i]);
        const int xa = std::max(0, left);
        const int xb = std::min(width, left + span);
        for (int x = xa; x < xb; ++x) {
          if (spriteIdx[x] != 0) continue;
          int dx = x - left;
          if (NameHFlip(s.name)) dx = wPx - 1 - dx;
          const uint32_t tile =
              (NameTile(s.name) +
               static_cast<uint32_t>(dx / kTileWidth) * hc +
               static_cast<uint32_t>(dy / kTileHeight)) &
              0x07FFu;
          const int tx = dx % kTileWidth;
          const uint8_t byte =
              tiles[static_cast<size_t>(tile) * kTileBytes +
                    (dy % kTileHeight) * 4 + (tx >> 1)];
          const int idx = (tx & 1) == 0 ? (byte >> 4) & 0xF : byte & 0xF;
          if (idx == 0) continue;
          spriteIdx[x] = static_cast<uint8_t>(idx);
          spriteName[x] = s.name;
        }
      }
      for (int x = 0; x < width; ++x) {
        if (spriteIdx[x] != 0)
          put(x, spriteName[x], spriteIdx[x], kRankSpriteLow,
              kRankSpriteHigh);
      }
    }

    std::memcpy(&frame_[static_cast<size_t>(y) * width * 4], lineColor,
                static_cast<size_t>(width) * 4);
  }
}

uint64_t Blast16Renderer::FrameHash() const {
  uint64_t hash = 1469598103934665603ULL;  // FNV-1a 64 offset basis
  for (uint8_t byte : frame_) {
    hash ^= byte;
    hash *= 1099511628211ULL;  // FNV prime
  }
  return hash;
}

}  // namespace daybreak::render::blast16
