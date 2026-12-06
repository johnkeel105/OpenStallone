// Blast16 — Daybreak's classic 16-bit renderer: a Genesis/Mega Drive style tile
// renderer (the VDP model) as a pure CPU library. Part of
// daybreak_blast16 (see docs/blast16.md).
//
// Why this model: it is the renderer a 16-bit game actually draws
// with — two scrolling tile planes plus a window plane, a linked
// sprite list, four 16-colour palettes, per-line horizontal
// scrolling — and it is the model the Genesis source archive of
// Cliffhanger (Malibu Interactive, 1993; Chris Shrigley's project
// package, released for education) programs against: its
// GENESIS.EQU documents exactly the pattern-name word, the sprite
// attribute format and the display-priority table implemented
// here, and its MAIN.S sets the same scroll size (64x32 cells),
// line-scroll mode and window panel this header exposes. This is a
// clean-room implementation from the public hardware behaviour:
// no Cliffhanger code or data is used.
//
// The library has no SDL, GPU or asset dependency, so it builds
// and tests on its own (see tools/blast16_test). It rasterises
// into an RGBA8 framebuffer, rows top-down — the exact layout
// IRenderer::CreateTexture takes, so presenting it is one
// texture upload plus a BlitImage through the existing canvas
// (integer-scaled by CanvasFit). Games speak to it in hardware
// terms (tiles, name entries, CRAM colours) and never see a
// modern mesh or texture.
//
// Known limits (deliberate, documented so modules can rely on
// them): sprite masking (a sprite at x=0 hiding lower sprites
// on its line) is not emulated; the window is its own name map
// rather than a region of plane A's table, and a zero window
// extent on an axis means that axis does not gate; interlace
// and shadow/highlight modes are absent; sprite tile addressing
// wraps in the 11-bit pattern space; all public entry points
// clip or ignore out-of-range input instead of failing.
//
// Two display widths, one renderer: classic 320x224 (the
// hardware's H40) and a wide mode (400x224 recommended for
// 16:9), chosen per module in Blast16Config. Wide mode changes
// only how much of the planes is shown — the planes are up to
// 1024px across, so there is real picture out there — never how
// anything is drawn.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace daybreak::render::blast16 {

// Classic display: 320x224 visible pixels (H40, NTSC). The wide
// mode widens the visible width (see Blast16Config::displayWidth)
// up to kMaxDisplayWidth. H32 (256 wide), interlace and
// shadow/highlight are follow-ons, not v1.
inline constexpr int kScreenWidth = 320;
inline constexpr int kScreenHeight = 224;
inline constexpr int kWideWidth = 400;  // 50 cells, ~16:9 at 224 high
inline constexpr int kMaxDisplayWidth = 512;
inline constexpr int kTileWidth = 8;
inline constexpr int kTileHeight = 8;
inline constexpr int kTileBytes = 32;       // 8x8 pixels at 4bpp
inline constexpr int kMaxTiles = 2048;      // pattern index is 11 bits
inline constexpr int kPaletteCount = 4;
inline constexpr int kPaletteSize = 16;     // index 0 = transparent
inline constexpr int kMaxSprites = 80;      // hardware sprite table size
inline constexpr int kMaxSpritesPerLine = 20;   // H40 limit
inline constexpr int kMaxSpritePixelsPerLine = 320;  // H40 limit
// Hardware sprite coordinates are biased: screen (0,0) is (128,128).
inline constexpr int kSpriteCoordBias = 128;

enum class Plane : int { A = 0, B = 1, Window = 2 };
inline constexpr int kPlaneCount = 3;

// Horizontal scroll granularity (VDP mode set register 3, the
// mode Cliffhanger selects with reg11 = %11 is PerLine).
enum class HScrollMode : int { Full = 0, PerCell = 1, PerLine = 2 };
// Vertical scroll granularity: full-screen, or one value per
// 2-cell (16px) column pair.
enum class VScrollMode : int { Full = 0, PerColumn = 1 };

struct Blast16Config {
  // Visible width in pixels: kScreenWidth (320) is the classic
  // hardware picture; kWideWidth (400) is the widescreen mode.
  // Clamped to [128, kMaxDisplayWidth] and snapped down to a
  // multiple of 16 (the vertical-scroll column-pair size). The
  // height is always kScreenHeight in this version.
  int displayWidth = kScreenWidth;
  // Plane size in cells. Hardware allows 32/64/128 per axis;
  // Cliffhanger runs 64x32. Values are clamped to that set.
  int planeWidthCells = 64;
  int planeHeightCells = 32;
  // True emulates the per-line sprite limits (sprites past the
  // limit on a line are dropped, as on hardware). Off lets a
  // module overdraw freely. Default off: correctness of the
  // picture first, quirks opt-in.
  bool strictSpriteLimits = false;
};

// One CRAM colour expanded to RGBA8. Genesis colours are 3 bits
// per channel (stored 0000 BBB0 GGG0 RRR0); expansion uses the
// standard level table so 0..7 spreads across the full range.
struct Rgba {
  uint8_t r = 0, g = 0, b = 0, a = 255;
};
Rgba ExpandCram(uint16_t cram);

// A pattern name entry, the 16-bit word every plane cell holds:
// bit 15 priority, bits 14-13 palette, bit 12 vertical flip,
// bit 11 horizontal flip, bits 10-0 tile (pattern) index.
inline constexpr uint16_t MakeName(bool priority, int palette, bool vFlip,
                                   bool hFlip, uint32_t tile) {
  return static_cast<uint16_t>((priority ? 0x8000u : 0u) |
                               (static_cast<uint32_t>(palette & 3) << 13) |
                               (vFlip ? 0x1000u : 0u) | (hFlip ? 0x0800u : 0u) |
                               (tile & 0x07FFu));
}
inline constexpr bool NamePriority(uint16_t name) { return (name & 0x8000u) != 0; }
inline constexpr int NamePalette(uint16_t name) { return (name >> 13) & 3; }
inline constexpr bool NameVFlip(uint16_t name) { return (name & 0x1000u) != 0; }
inline constexpr bool NameHFlip(uint16_t name) { return (name & 0x0800u) != 0; }
inline constexpr uint32_t NameTile(uint16_t name) { return name & 0x07FFu; }

// One sprite attribute entry, in hardware layout order: vertical
// position, size + link, pattern name word, horizontal position.
// Positions carry the hardware bias (add kSpriteCoordBias to a
// screen coordinate). Size is in cells, 1..4 per axis. Link is
// the index of the next sprite to draw; 0 ends the list. Sprite
// tiles are laid out column-first in the pattern store: the tile
// index advances down each column before moving to the next.
struct Sprite {
  int y = kSpriteCoordBias;  // top edge, biased
  int widthCells = 1;
  int heightCells = 1;
  int link = 0;
  uint16_t name = 0;  // MakeName() word; tile = top-left tile
  int x = kSpriteCoordBias;  // left edge, biased
};
// Convenience: a sprite from plain screen coordinates.
inline Sprite MakeSprite(int screenX, int screenY, int widthCells,
                         int heightCells, uint16_t name, int link = 0) {
  Sprite s;
  s.x = screenX + kSpriteCoordBias;
  s.y = screenY + kSpriteCoordBias;
  s.widthCells = widthCells;
  s.heightCells = heightCells;
  s.name = name;
  s.link = link;
  return s;
}

class Blast16Renderer {
public:
  Blast16Renderer() { Reset(Blast16Config{}); }

  // Clears tiles, planes, palettes, scroll, sprites and the
  // window, and applies the config. Palette 0 colour 0 (the
  // backdrop default) starts black.
  void Reset(const Blast16Config& cfg);
  const Blast16Config& Config() const { return config_; }
  // The visible size in pixels: Config().displayWidth after
  // clamping/snapping, and kScreenHeight.
  int DisplayWidth() const { return displayWidth_; }
  // Change the display width without clearing VRAM/state
  // (runtime widescreen toggle, Tyler 2026-12-04).
  void SetDisplayWidth(int width);
  int DisplayHeight() const { return kScreenHeight; }

  // --- patterns (tiles) ---
  // Copies raw 4bpp tile data (kTileBytes per tile) into the
  // pattern store at `firstTile`. Out-of-range writes are
  // clipped, never fatal. Null data is ignored.
  void LoadTiles(uint32_t firstTile, const uint8_t* data, size_t bytes);
  // The 4-bit palette index of one pixel of one tile (0..15),
  // before flips. Out-of-range asks return 0.
  int TilePixel(uint32_t tile, int x, int y) const;

  // --- palettes (CRAM) ---
  void SetPaletteColor(int palette, int index, uint16_t cram);
  void SetPalette(int palette, const uint16_t cram[kPaletteSize]);
  uint16_t PaletteColor(int palette, int index) const;
  // The backdrop: the colour shown where nothing opaque draws,
  // chosen by palette + index exactly like the background-colour
  // register (Cliffhanger sets it with reg7).
  void SetBackgroundColor(int palette, int index);

  // --- planes ---
  void SetCell(Plane plane, int cellX, int cellY, uint16_t name);
  uint16_t GetCell(Plane plane, int cellX, int cellY) const;
  void FillPlane(Plane plane, uint16_t name);
  int PlaneWidthCells() const { return planeW_; }
  int PlaneHeightCells() const { return planeH_; }

  // --- scrolling ---
  // Scroll values are sampling offsets: the plane is sampled at
  // (screen + scroll), wrapping at the plane edge — so a
  // positive horizontal scroll moves the picture left, matching
  // the hardware's negated stored value once converted.
  void SetScroll(Plane plane, int h, int v);  // Plane::Window ignored
  void SetHScrollMode(HScrollMode mode) { hScrollMode_ = mode; }
  void SetVScrollMode(VScrollMode mode) { vScrollMode_ = mode; }
  // Per-line horizontal scroll (both planes at once, as the
  // hardware table pairs them). Lines outside [0,224) are ignored.
  void SetLineScroll(int line, int hA, int hB);
  // Per-2-cell-column vertical scroll (column pair = x / 16).
  void SetColumnScroll(int columnPair, int vA, int vB);

  // --- window plane ---
  // The window replaces plane A inside its region and is never
  // scrolled. Positions are in cells, with the hardware meaning:
  // horizontally the window covers from the left edge up to
  // hCells (fromRight = false) or from hCells to the right edge
  // (fromRight = true); vertically the same with vCells /
  // fromBottom. Cliffhanger uses it for its HUD panel.
  void SetWindow(int hCells, bool fromRight, int vCells, bool fromBottom);
  void DisableWindow() { windowEnabled_ = false; }

  // --- sprites ---
  void SetSprite(int index, const Sprite& sprite);
  const Sprite& GetSprite(int index) const;
  void ClearSprites();

  // --- render ---
  // Rasterises the current state into the internal framebuffer
  // (DisplayWidth() x kScreenHeight RGBA8, rows top-down).
  void Render();
  const uint8_t* FrameData() const { return frame_.data(); }
  // FNV-1a 64 over the framebuffer — the behavioural fingerprint
  // for tests, in the Pearl simtest style.
  uint64_t FrameHash() const;

private:
  struct Sample {
    bool opaque = false;
    bool priority = false;
    Rgba color{};
  };
  Sample SamplePlane(Plane plane, int screenX, int screenY,
                     int hScroll, int vScroll) const;
  Sample SampleWindow(int screenX, int screenY) const;
  Sample SampleSprites(int screenX, int screenY,
                       const std::array<int, kMaxSprites>& lineSprites,
                       const std::array<int, kMaxSprites>& lineAllowances,
                       int lineCount) const;
  bool WindowActive(int screenX, int screenY) const;
  int HScrollFor(Plane plane, int line) const;
  int VScrollFor(Plane plane, int screenX) const;

  Blast16Config config_{};
  int displayWidth_ = kScreenWidth;
  int planeW_ = 64;
  int planeH_ = 32;
  std::array<uint8_t, kMaxTiles * kTileBytes> tiles_{};
  std::array<std::array<uint16_t, kPaletteSize>, kPaletteCount> cram_{};
  int bgPalette_ = 0;
  int bgIndex_ = 0;
  // One name map per plane, planeW_ * planeH_ entries, row-major.
  std::array<std::vector<uint16_t>, kPlaneCount> planes_;
  std::array<int, 2> fullH_{0, 0};
  std::array<int, 2> fullV_{0, 0};
  HScrollMode hScrollMode_ = HScrollMode::Full;
  VScrollMode vScrollMode_ = VScrollMode::Full;
  std::array<std::array<int, 2>, kScreenHeight> lineScroll_{};
  // Sized for the widest display; only DisplayWidth()/16 pairs
  // are ever read.
  std::array<std::array<int, 2>, kMaxDisplayWidth / 16> columnScroll_{};
  bool windowEnabled_ = false;
  int windowHCells_ = 0;
  bool windowFromRight_ = false;
  int windowVCells_ = 0;
  bool windowFromBottom_ = false;
  std::array<Sprite, kMaxSprites> sprites_{};
  std::vector<uint8_t> frame_;
};

}  // namespace daybreak::render::blast16
