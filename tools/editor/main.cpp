// OpenStallone level editor.
//
// Select-and-paint editing of a level's art: every 16x16
// block (2x2 tiles) and every 8x8 tile of both scroll
// planes is listed in the palette; click a block to select
// it, click or drag on the map to paint it. Tile mode lets
// a block's four tiles be redefined (tile, palette bank,
// flips). Edits save as a .oslevel pack (levelNN.oslevel)
// that the game loads as an override for that level, so an
// edited level is playable without touching the ROM.
//
// Tiles are the Genesis native format: 8x8 pixels at 4bpp,
// 32 bytes per tile, each pixel a 0-15 index into one of
// four 16-colour CRAM palette banks. In the ROM the pattern
// sets sit SWD-compressed; the editor works on the unpacked
// bytes, exactly like the game's loader.

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/level_loader.h"
#include "game/rom_image.h"
#include "game/swd.h"

namespace os = openstallone;

namespace {

constexpr uint32_t kAddrPalVector = 0x11FE;  // pal_v

uint16_t BE16(const uint8_t* p) {
  return static_cast<uint16_t>((p[0] << 8) | p[1]);
}
void PutBE16(uint8_t* p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v >> 8);
  p[1] = static_cast<uint8_t>(v & 0xFF);
}

struct LevelData {
  int level = 0;
  std::vector<uint8_t> patA, blkA, mapA, patB, blkB, mapB;
  std::array<uint8_t, 128> paletteBytes{};
  int mapBlocksWide = 32;
  int mapBlocksDeep = 16;
  os::SpawnTables spawn;
  bool dirty = false;
};

std::vector<uint8_t> Unpack(const os::RomImage& rom, uint32_t addr) {
  std::vector<uint8_t> out(0x40000);
  const size_t avail = rom.Data().size() - addr;
  const int n = os::DecompressSwd(rom.Data().data() + addr, avail,
                                  out.data(), out.size());
  out.resize(n > 0 ? static_cast<size_t>(n) : 0);
  return out;
}

bool LoadFromRom(const os::RomImage& rom, int level, LevelData& out) {
  if (level < 0 || level >= os::kLevelCount) return false;
  const os::LevelVectors v = os::ReadLevelVectors(rom, level);
  out = LevelData{};
  out.level = level;
  out.patA = Unpack(rom, v.patternsA);
  out.blkA = Unpack(rom, v.blocksA);
  out.mapA = Unpack(rom, v.mapA);
  out.patB = Unpack(rom, v.patternsB);
  out.blkB = Unpack(rom, v.blocksB);
  out.mapB = Unpack(rom, v.mapB);
  const os::LevelDims dims = os::ReadLevelDims(rom, level);
  out.mapBlocksWide = dims.mapBlocksWide;
  out.mapBlocksDeep = dims.mapBlocksDeep;
  size_t maxOff = 0;
  for (size_t i = 0; i + 1 < out.mapA.size(); i += 2)
    maxOff = std::max(maxOff, static_cast<size_t>(BE16(&out.mapA[i])));
  for (size_t i = 0; i + 1 < out.mapB.size(); i += 2)
    maxOff = std::max(maxOff, static_cast<size_t>(BE16(&out.mapB[i])));
  out.spawn = os::LoadSpawnTables(rom, level, (maxOff >> 3) + 64);
  const uint32_t palAddr = rom.Read32(kAddrPalVector + 4 * level);
  if (palAddr + 128 <= rom.Data().size())
    std::memcpy(out.paletteBytes.data(), rom.Data().data() + palAddr, 128);
  return !out.patA.empty() && !out.blkA.empty() && !out.mapA.empty();
}

// .oslevel pack: "OSLV", u32 version, u32 level, u32 wide,
// u32 deep, then six u32 sizes, the six blobs, 128 palette
// bytes. The game reads the same layout as an override.
std::string PackPath(int level) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "level%02d.oslevel", level);
  return buf;
}

bool SavePack(const LevelData& d) {
  FILE* f = std::fopen(PackPath(d.level).c_str(), "wb");
  if (!f) return false;
  auto u32 = [&](uint32_t v) {
    const uint8_t b[4] = {static_cast<uint8_t>(v),
                          static_cast<uint8_t>(v >> 8),
                          static_cast<uint8_t>(v >> 16),
                          static_cast<uint8_t>(v >> 24)};
    std::fwrite(b, 1, 4, f);
  };
  std::fwrite("OSLV", 1, 4, f);
  u32(2);
  u32(static_cast<uint32_t>(d.level));
  u32(static_cast<uint32_t>(d.mapBlocksWide));
  u32(static_cast<uint32_t>(d.mapBlocksDeep));
  const std::vector<uint8_t>* blobs[6] = {&d.patA, &d.blkA, &d.mapA,
                                          &d.patB, &d.blkB, &d.mapB};
  for (const auto* b : blobs) u32(static_cast<uint32_t>(b->size()));
  for (const auto* b : blobs) std::fwrite(b->data(), 1, b->size(), f);
  std::fwrite(d.paletteBytes.data(), 1, 128, f);
  // Spawn tables (v2): count, defs (8 bytes BE each), dats
  // (14 bytes BE each), detect table.
  u32(static_cast<uint32_t>(d.spawn.defs.size()));
  for (const auto& def : d.spawn.defs) {
    uint8_t b[8];
    b[0] = static_cast<uint8_t>(def.pal);
    b[1] = def.typ;
    PutBE16(b + 2, static_cast<uint16_t>(def.x));
    PutBE16(b + 4, static_cast<uint16_t>(def.y));
    b[6] = def.nrg;
    b[7] = def.varia;
    std::fwrite(b, 1, 8, f);
  }
  for (const auto& dat : d.spawn.dats) {
    uint8_t b[14];
    PutBE16(b, dat.st);
    PutBE16(b + 2, dat.st1);
    PutBE16(b + 4, dat.st2);
    PutBE16(b + 6, dat.ram);
    b[8] = dat.tmp1; b[9] = dat.tmp1a; b[10] = dat.tmp2;
    b[11] = dat.tmp2a; b[12] = dat.tmp3; b[13] = dat.tmp3a;
    std::fwrite(b, 1, 14, f);
  }
  u32(static_cast<uint32_t>(d.spawn.detectTab.size()));
  std::fwrite(d.spawn.detectTab.data(), 1, d.spawn.detectTab.size(), f);
  std::fclose(f);
  return true;
}

bool LoadPack(int level, LevelData& out) {
  FILE* f = std::fopen(PackPath(level).c_str(), "rb");
  if (!f) return false;
  std::vector<uint8_t> all;
  uint8_t buf[8192];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
    all.insert(all.end(), buf, buf + n);
  std::fclose(f);
  if (all.size() < 4 + 4 * 10 + 128 || std::memcmp(all.data(), "OSLV", 4))
    return false;
  auto u32 = [&](size_t off) {
    return static_cast<uint32_t>(all[off]) |
           (static_cast<uint32_t>(all[off + 1]) << 8) |
           (static_cast<uint32_t>(all[off + 2]) << 16) |
           (static_cast<uint32_t>(all[off + 3]) << 24);
  };
  out = LevelData{};
  out.level = static_cast<int>(u32(8));
  out.mapBlocksWide = static_cast<int>(u32(12));
  out.mapBlocksDeep = static_cast<int>(u32(16));
  std::vector<uint8_t>* blobs[6] = {&out.patA, &out.blkA, &out.mapA,
                                    &out.patB, &out.blkB, &out.mapB};
  size_t off = 4 + 4 * 10;
  for (int i = 0; i < 6; ++i) {
    const uint32_t sz = u32(20 + 4 * i);
    if (off + sz > all.size()) return false;
    blobs[i]->assign(all.begin() + off, all.begin() + off + sz);
    off += sz;
  }
  if (off + 128 > all.size()) return false;
  std::memcpy(out.paletteBytes.data(), all.data() + off, 128);
  off += 128;
  if (u32(4) >= 2 && off + 4 <= all.size()) {
    const uint32_t count = u32(off);
    off += 4;
    if (off + count * 8 + count * 14 + 4 > all.size()) return false;
    for (uint32_t i = 0; i < count; ++i) {
      os::TriggerDef def;
      const uint8_t* b = &all[off + i * 8];
      def.pal = static_cast<int8_t>(b[0]);
      def.typ = b[1];
      def.x = static_cast<int16_t>(BE16(b + 2));
      def.y = static_cast<int16_t>(BE16(b + 4));
      def.nrg = b[6];
      def.varia = b[7];
      out.spawn.defs.push_back(def);
    }
    off += count * 8;
    for (uint32_t i = 0; i < count; ++i) {
      os::TriggerDat dat;
      const uint8_t* b = &all[off + i * 14];
      dat.st = BE16(b); dat.st1 = BE16(b + 2);
      dat.st2 = BE16(b + 4); dat.ram = BE16(b + 6);
      dat.tmp1 = b[8]; dat.tmp1a = b[9]; dat.tmp2 = b[10];
      dat.tmp2a = b[11]; dat.tmp3 = b[12]; dat.tmp3a = b[13];
      out.spawn.dats.push_back(dat);
    }
    off += count * 14;
    const uint32_t detSize = u32(off);
    off += 4;
    if (off + detSize > all.size()) return false;
    out.spawn.detectTab.assign(all.begin() + off,
                               all.begin() + off + detSize);
  }
  return true;
}

// Genesis CRAM word -> RGB. Colour 0 of each bank is the
// transparent/backdrop entry; the editor shows it dark.
SDL_Color CramColor(uint16_t w) {
  auto chan = [](int v) {
    return static_cast<uint8_t>(std::clamp(v * 255 / 14, 0, 255));
  };
  return SDL_Color{chan((w & 0xF) ), chan((w >> 4) & 0xF),
                   chan((w >> 8) & 0xF), 255};
}

struct Editor {
  SDL_Window* win = nullptr;
  SDL_Renderer* ren = nullptr;
  os::RomImage rom;
  LevelData data;
  int plane = 0;            // 0 = A (foreground), 1 = B
  bool tileMode = false;
  bool enemyMode = false;
  int selSpawn = -1;        // selected spawn index
  int selType = -1;         // selected enemy type to place
  bool draggingSpawn = false;
  int selBlock = 0;
  int selTile = 0;
  int selQuad = 0;          // quadrant of selBlock in tile mode
  int scrollX = 0, scrollY = 0;      // map scroll, blocks
  int palScroll = 0;                 // palette scroll, rows
  int zoom = 2;                      // block = 16*zoom px
  bool grid = true;
  bool painting = false;
  std::string status = "ready";

  std::vector<uint8_t>& Pat() { return plane == 0 ? data.patA : data.patB; }
  std::vector<uint8_t>& Blk() { return plane == 0 ? data.blkA : data.blkB; }
  std::vector<uint8_t>& Map() { return plane == 0 ? data.mapA : data.mapB; }
  int MapWide() const { return plane == 0 ? data.mapBlocksWide : 32; }
  int MapDeep() const { return plane == 0 ? data.mapBlocksDeep : 16; }
  int BlockCount() { return static_cast<int>(Blk().size() / 8); }
  int TileCount() { return static_cast<int>(Pat().size() / 32); }

  SDL_Color PalColor(int bank, int idx) const {
    const uint16_t w = BE16(&data.paletteBytes[(bank * 16 + idx) * 2]);
    if (idx == 0) return SDL_Color{24, 24, 32, 255};
    return CramColor(w);
  }

  // Draw one 8x8 tile at pixel (x,y), scaled by s.
  void DrawTile(int tile, int bank, bool hf, bool vf, int x, int y, int s) {
    const auto& pat = Pat();
    if (tile < 0 || tile >= TileCount()) return;
    const uint8_t* t = &pat[tile * 32];
    for (int row = 0; row < 8; ++row) {
      const int r = vf ? 7 - row : row;
      for (int col = 0; col < 8; ++col) {
        const int c = hf ? 7 - col : col;
        const uint8_t byte = t[r * 4 + c / 2];
        const int idx = (c % 2 == 0) ? (byte >> 4) : (byte & 0xF);
        const SDL_Color cc = PalColor(bank, idx);
        SDL_SetRenderDrawColor(ren, cc.r, cc.g, cc.b, 255);
        SDL_FRect rc{static_cast<float>(x + col * s),
                     static_cast<float>(y + row * s),
                     static_cast<float>(s), static_cast<float>(s)};
        SDL_RenderFillRect(ren, &rc);
      }
    }
  }

  uint16_t BlockName(int block, int quad) {
    const auto& blk = Blk();
    if (block < 0 || block >= BlockCount()) return 0;
    return BE16(&blk[block * 8 + quad * 2]);
  }

  void DrawBlock(int block, int x, int y, int s) {
    for (int q = 0; q < 4; ++q) {
      const uint16_t name = BlockName(block, q);
      DrawTile(name & 0x7FF, (name >> 13) & 3, (name >> 11) & 1,
               (name >> 12) & 1, x + (q & 1) * 8 * s, y + (q >> 1) * 8 * s,
               s);
    }
  }

  int MapBlockAt(int bx, int by) {
    if (bx < 0 || by < 0 || bx >= MapWide() || by >= MapDeep()) return -1;
    const size_t off = (static_cast<size_t>(by) * MapWide() + bx) * 2;
    if (off + 1 >= Map().size()) return -1;
    return BE16(&Map()[off]) / 8;
  }

  void PaintAt(int bx, int by) {
    if (bx < 0 || by < 0 || bx >= MapWide() || by >= MapDeep()) return;
    const size_t off = (static_cast<size_t>(by) * MapWide() + bx) * 2;
    if (off + 1 >= Map().size()) return;
    PutBE16(&Map()[off], static_cast<uint16_t>(selBlock * 8));
    data.dirty = true;
  }

  void SetQuadTile(int tile) {
    auto& blk = Blk();
    if (selBlock < 0 || selBlock >= BlockCount()) return;
    uint8_t* p = &blk[selBlock * 8 + selQuad * 2];
    uint16_t name = BE16(p);
    name = static_cast<uint16_t>((name & ~0x7FF) | (tile & 0x7FF));
    PutBE16(p, name);
    data.dirty = true;
  }

  void CycleQuadBank() {
    auto& blk = Blk();
    if (selBlock < 0 || selBlock >= BlockCount()) return;
    uint8_t* p = &blk[selBlock * 8 + selQuad * 2];
    uint16_t name = BE16(p);
    const int bank = ((name >> 13) & 3) + 1;
    name = static_cast<uint16_t>((name & ~(3 << 13)) | ((bank & 3) << 13));
    PutBE16(p, name);
    data.dirty = true;
  }

  // Distinct spawn types present in the level, in order.
  std::vector<int> SpawnTypes() {
    std::vector<int> types;
    for (const auto& d : data.spawn.defs)
      if (std::find(types.begin(), types.end(), d.typ) == types.end())
        types.push_back(d.typ);
    return types;
  }

  int SpawnAtBlock(int bx, int by) {
    for (int i = 0; i < static_cast<int>(data.spawn.defs.size()); ++i) {
      const auto& d = data.spawn.defs[i];
      if (d.x / 16 == bx && d.y / 16 == by) return i;
    }
    return -1;
  }

  // Place a clone of the first spawn of the selected type
  // at a block, inserted in x order so the game's trigger
  // walk reaches it in sequence.
  void PlaceSpawn(int bx, int by) {
    if (selType < 0) return;
    int src = -1;
    for (int i = 0; i < static_cast<int>(data.spawn.defs.size()); ++i)
      if (data.spawn.defs[i].typ == selType) { src = i; break; }
    if (src < 0) return;
    os::TriggerDef def = data.spawn.defs[src];
    os::TriggerDat dat = src < static_cast<int>(data.spawn.dats.size())
                             ? data.spawn.dats[src]
                             : os::TriggerDat{};
    def.x = static_cast<int16_t>(bx * 16);
    def.y = static_cast<int16_t>(by * 16);
    size_t at = data.spawn.defs.size();
    for (size_t i = 0; i < data.spawn.defs.size(); ++i)
      if (data.spawn.defs[i].x > def.x) { at = i; break; }
    data.spawn.defs.insert(data.spawn.defs.begin() + at, def);
    data.spawn.dats.insert(data.spawn.dats.begin() + at, dat);
    selSpawn = static_cast<int>(at);
    data.dirty = true;
  }

  void DeleteSpawn(int i) {
    if (i < 0 || i >= static_cast<int>(data.spawn.defs.size())) return;
    data.spawn.defs.erase(data.spawn.defs.begin() + i);
    if (i < static_cast<int>(data.spawn.dats.size()))
      data.spawn.dats.erase(data.spawn.dats.begin() + i);
    selSpawn = -1;
    data.dirty = true;
  }

  void ToggleQuadFlip(bool horiz) {
    auto& blk = Blk();
    if (selBlock < 0 || selBlock >= BlockCount()) return;
    uint8_t* p = &blk[selBlock * 8 + selQuad * 2];
    PutBE16(p, static_cast<uint16_t>(BE16(p) ^ (horiz ? (1 << 11)
                                                       : (1 << 12))));
    data.dirty = true;
  }
};

constexpr int kWinW = 1280;
constexpr int kWinH = 800;
constexpr int kPalX = 0;
constexpr int kPalW = 272;
constexpr int kMapX = kPalW + 8;
constexpr int kTopY = 56;

void DrawText(Editor& e, int x, int y, const std::string& s) {
  SDL_SetRenderDrawColor(e.ren, 230, 230, 230, 255);
  SDL_RenderDebugText(e.ren, static_cast<float>(x), static_cast<float>(y),
                      s.c_str());
}

void Render(Editor& e) {
  SDL_SetRenderDrawColor(e.ren, 16, 16, 22, 255);
  SDL_RenderClear(e.ren);

  char title[256];
  std::snprintf(title, sizeof(title),
                "Level %d  Plane %s  %s  Block %d/%d  Tile %d/%d  %s%s",
                e.data.level, e.plane == 0 ? "A" : "B",
                e.enemyMode ? "ENEMY MODE"
                            : (e.tileMode ? "TILE MODE" : "PAINT MODE"),
                e.selBlock,
                e.BlockCount() - 1, e.selTile, e.TileCount() - 1,
                e.status.c_str(), e.data.dirty ? "  *unsaved*" : "");
  DrawText(e, 8, 8, title);
  DrawText(e, 8, 24,
           "Click palette=select  Click/drag map=paint  Right-click=pick  "
           "1/2 plane  T tile mode  Ctrl+S save  [ ] level  G grid  +/- zoom");
  DrawText(e, 8, 40,
           "Tile mode: click tile, click block quadrant to assign; B bank, "
           "H/V flip. E enemy mode: click place, drag move, Del delete.");

  // Selected block preview (also the quadrant picker).
  DrawText(e, 8, kTopY, "Selected block:");
  e.DrawBlock(e.selBlock, 8, kTopY + 16, 4);
  SDL_SetRenderDrawColor(e.ren, 255, 220, 80, 255);
  SDL_FRect q{static_cast<float>(8 + (e.selQuad & 1) * 32),
              static_cast<float>(kTopY + 16 + (e.selQuad >> 1) * 32), 32,
              32};
  SDL_RenderRect(e.ren, &q);
  const uint16_t qn = e.BlockName(e.selBlock, e.selQuad);
  char qb[128];
  std::snprintf(qb, sizeof(qb), "quad %d tile %d bank %d%s%s", e.selQuad,
                qn & 0x7FF, (qn >> 13) & 3, (qn >> 11) & 1 ? " H" : "",
                (qn >> 12) & 1 ? " V" : "");
  DrawText(e, 84, kTopY + 16, qb);
  DrawText(e, 84, kTopY + 32,
           e.enemyMode ? "Palette: ENEMY TYPES"
                       : (e.tileMode ? "Palette: TILES"
                                     : "Palette: BLOCKS"));
  if (e.enemyMode) {
    char eb[160];
    if (e.selSpawn >= 0 &&
        e.selSpawn < static_cast<int>(e.data.spawn.defs.size())) {
      const auto& d = e.data.spawn.defs[e.selSpawn];
      std::snprintf(eb, sizeof(eb),
                    "spawn %d type %d nrg %d varia %d at %d,%d",
                    e.selSpawn, d.typ, d.nrg, d.varia, d.x, d.y);
    } else {
      std::snprintf(eb, sizeof(eb), "%d spawns; type %d selected",
                    static_cast<int>(e.data.spawn.defs.size()),
                    e.selType);
    }
    DrawText(e, 84, kTopY + 48, eb);
  }

  // Palette: blocks (32px) or tiles (16px), 8 per row.
  const int palY = kTopY + 92;
  if (e.enemyMode) {
    const auto types = e.SpawnTypes();
    for (int i = 0; i < static_cast<int>(types.size()); ++i) {
      const int y = palY + i * 16;
      if (y > kWinH - 24) break;
      int count = 0;
      for (const auto& d : e.data.spawn.defs)
        if (d.typ == types[i]) count++;
      char tb[64];
      std::snprintf(tb, sizeof(tb), "%s type %d  x%d",
                    types[i] == e.selType ? ">" : " ", types[i], count);
      DrawText(e, 8, y, tb);
    }
  }
  const int cell = e.tileMode ? 16 : 32;
  const int perRow = e.tileMode ? 16 : 8;
  const int count = e.tileMode ? e.TileCount() : e.BlockCount();
  const int rowsVisible = (kWinH - palY - 8) / cell;
  for (int i = 0; !e.enemyMode && i < count; ++i) {
    const int row = i / perRow - e.palScroll;
    if (row < 0 || row >= rowsVisible) continue;
    const int x = kPalX + 8 + (i % perRow) * cell;
    const int y = palY + row * cell;
    if (e.tileMode)
      e.DrawTile(i, (qn >> 13) & 3, false, false, x, y, 2);
    else
      e.DrawBlock(i, x, y, 2);
    const int sel = e.tileMode ? e.selTile : e.selBlock;
    if (i == sel) {
      SDL_SetRenderDrawColor(e.ren, 255, 220, 80, 255);
      SDL_FRect rc{static_cast<float>(x), static_cast<float>(y),
                   static_cast<float>(cell), static_cast<float>(cell)};
      SDL_RenderRect(e.ren, &rc);
    }
  }

  // Map canvas.
  const int bs = 16 * e.zoom;
  const int cols = (kWinW - kMapX - 8) / bs;
  const int rows = (kWinH - kTopY - 8) / bs;
  for (int r = 0; r < rows; ++r) {
    for (int c = 0; c < cols; ++c) {
      const int b = e.MapBlockAt(e.scrollX + c, e.scrollY + r);
      if (b < 0) continue;
      e.DrawBlock(b, kMapX + c * bs, kTopY + r * bs, e.zoom);
      if (e.grid) {
        SDL_SetRenderDrawColor(e.ren, 60, 60, 80, 255);
        SDL_FRect rc{static_cast<float>(kMapX + c * bs),
                     static_cast<float>(kTopY + r * bs),
                     static_cast<float>(bs), static_cast<float>(bs)};
        SDL_RenderRect(e.ren, &rc);
      }
    }
  }
  if (e.enemyMode) {
    for (int i = 0; i < static_cast<int>(e.data.spawn.defs.size());
         ++i) {
      const auto& d = e.data.spawn.defs[i];
      const int bx = d.x / 16 - e.scrollX;
      const int by = d.y / 16 - e.scrollY;
      if (bx < 0 || by < 0 || bx >= cols || by >= rows) continue;
      const int x = kMapX + bx * bs;
      const int y = kTopY + by * bs;
      const bool sel = i == e.selSpawn;
      SDL_SetRenderDrawColor(e.ren, sel ? 255 : 230, sel ? 220 : 60,
                             60, 255);
      SDL_FRect rc{static_cast<float>(x + bs / 4),
                   static_cast<float>(y + bs / 4),
                   static_cast<float>(bs / 2),
                   static_cast<float>(bs / 2)};
      SDL_RenderFillRect(e.ren, &rc);
      char nb[16];
      std::snprintf(nb, sizeof(nb), "%d", d.typ);
      DrawText(e, x + 2, y + 2, nb);
    }
  }
  SDL_RenderPresent(e.ren);
}

bool MouseToMap(Editor& e, int mx, int my, int& bx, int& by) {
  const int bs = 16 * e.zoom;
  if (mx < kMapX || my < kTopY) return false;
  bx = e.scrollX + (mx - kMapX) / bs;
  by = e.scrollY + (my - kTopY) / bs;
  return bx < e.MapWide() && by < e.MapDeep();
}

void HandleClick(Editor& e, int mx, int my, bool right) {
  // Block preview quadrants.
  if (mx >= 8 && mx < 72 && my >= kTopY + 16 && my < kTopY + 80) {
    e.selQuad = ((my - kTopY - 16) / 32) * 2 + (mx - 8) / 32;
    if (e.tileMode) e.SetQuadTile(e.selTile);
    return;
  }
  // Palette.
  const int palY = kTopY + 92;
  if (e.enemyMode && mx >= kPalX && mx < kPalX + kPalW && my >= palY) {
    const auto types = e.SpawnTypes();
    const int idx = (my - palY) / 16;
    if (idx >= 0 && idx < static_cast<int>(types.size()))
      e.selType = types[idx];
    return;
  }
  if (mx >= kPalX && mx < kPalX + kPalW && my >= palY) {
    const int cell = e.tileMode ? 16 : 32;
    const int perRow = e.tileMode ? 16 : 8;
    const int idx = (e.palScroll + (my - palY) / cell) * perRow +
                    (mx - kPalX - 8) / cell;
    const int count = e.tileMode ? e.TileCount() : e.BlockCount();
    if (idx >= 0 && idx < count) {
      if (e.tileMode)
        e.selTile = idx;
      else
        e.selBlock = idx;
    }
    return;
  }
  // Map.
  int bx, by;
  if (MouseToMap(e, mx, my, bx, by)) {
    if (e.enemyMode) {
      const int hit = e.SpawnAtBlock(bx, by);
      if (right) {
        if (hit >= 0) e.DeleteSpawn(hit);
      } else if (hit >= 0) {
        e.selSpawn = hit;
        e.draggingSpawn = true;
      } else {
        e.PlaceSpawn(bx, by);
      }
      return;
    }
    if (right) {
      const int b = e.MapBlockAt(bx, by);
      if (b >= 0) e.selBlock = b;
    } else {
      e.PaintAt(bx, by);
      e.painting = true;
    }
  }
}

void LoadLevel(Editor& e, int level) {
  LevelData d;
  if (LoadPack(level, d)) {
    if (d.spawn.defs.empty()) {
      LevelData romData;
      if (LoadFromRom(e.rom, level, romData)) d.spawn = romData.spawn;
    }
    e.data = d;
    e.status = "loaded pack";
  } else if (LoadFromRom(e.rom, level, d)) {
    e.data = d;
    e.status = "loaded from ROM";
  } else {
    e.status = "level load failed";
    return;
  }
  e.selBlock = 0;
  e.selTile = 0;
  e.scrollX = e.scrollY = e.palScroll = 0;
}

int SelfTest(const char* romPath) {
  os::RomImage rom;
  if (!rom.Load(romPath)) {
    std::fprintf(stderr, "selftest: cannot load ROM\n");
    return 1;
  }
  LevelData d;
  if (!LoadFromRom(rom, 0, d)) {
    std::fprintf(stderr, "selftest: level load failed\n");
    return 1;
  }
  const int blocks = static_cast<int>(d.blkA.size() / 8);
  const int tiles = static_cast<int>(d.patA.size() / 32);
  std::printf("selftest: level 0 blocks=%d tiles=%d map=%dx%d\n", blocks,
              tiles, d.mapBlocksWide, d.mapBlocksDeep);
  // Paint block 1 at (0,0), redefine its quadrant 0 tile,
  // save, reload, verify.
  PutBE16(&d.mapA[0], static_cast<uint16_t>(1 * 8));
  uint16_t name = BE16(&d.blkA[1 * 8]);
  name = static_cast<uint16_t>((name & ~0x7FF) | 5);
  PutBE16(&d.blkA[1 * 8], name);
  if (!SavePack(d)) {
    std::fprintf(stderr, "selftest: save failed\n");
    return 1;
  }
  LevelData back;
  if (!LoadPack(0, back)) {
    std::fprintf(stderr, "selftest: reload failed\n");
    return 1;
  }
  const bool ok = back.mapA == d.mapA && back.blkA == d.blkA &&
                  back.patA == d.patA && back.mapB == d.mapB &&
                  back.paletteBytes == d.paletteBytes &&
                  back.mapBlocksWide == d.mapBlocksWide &&
                  back.spawn.defs.size() == d.spawn.defs.size() &&
                  back.spawn.dats.size() == d.spawn.dats.size() &&
                  back.spawn.detectTab == d.spawn.detectTab &&
                  (d.spawn.defs.empty() ||
                   (back.spawn.defs[0].x == d.spawn.defs[0].x &&
                    back.spawn.defs[0].typ == d.spawn.defs[0].typ));
  std::printf("selftest: spawns=%d\n",
              static_cast<int>(d.spawn.defs.size()));
  std::printf("selftest: pack round-trip %s\n", ok ? "OK" : "MISMATCH");
  return ok ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  std::string romPath = "Cliffhanger (USA).md";
  std::string shotPath;
  bool startEnemy = false;
  int startLevel = 0;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--selftest") {
      const char* rom = i + 1 < argc ? argv[i + 1] : romPath.c_str();
      return SelfTest(rom);
    }
    if (a == "--screenshot" && i + 1 < argc)
      shotPath = argv[++i];
    else if (a == "--enemy")
      startEnemy = true;
    else if (a.rfind("--level=", 0) == 0)
      startLevel = std::atoi(a.c_str() + 8);
    else if (!a.empty() && a[0] != '-')
      romPath = a;
  }

  Editor e;
  if (!e.rom.Load(romPath)) {
    std::fprintf(stderr, "OpenStalloneEditor: cannot load ROM '%s'\n",
                 romPath.c_str());
    return 1;
  }
  if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
  e.win = SDL_CreateWindow("OpenStallone Level Editor", kWinW, kWinH, 0);
  e.ren = SDL_CreateRenderer(e.win, nullptr);
  if (!e.win || !e.ren) return 1;
  LoadLevel(e, startLevel);
  if (startEnemy) {
    e.enemyMode = true;
    const auto types = e.SpawnTypes();
    if (!types.empty()) e.selType = types[0];
  }

  if (!shotPath.empty()) {
    Render(e);
    SDL_Surface* surf = SDL_RenderReadPixels(e.ren, nullptr);
    if (surf) {
      SDL_SaveBMP(surf, shotPath.c_str());
      SDL_DestroySurface(surf);
    }
    return surf ? 0 : 1;
  }

  bool quit = false;
  while (!quit) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_EVENT_QUIT) quit = true;
      if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        HandleClick(e, static_cast<int>(ev.button.x),
                    static_cast<int>(ev.button.y),
                    ev.button.button == SDL_BUTTON_RIGHT);
      }
      if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        e.painting = false;
        e.draggingSpawn = false;
      }
      if (ev.type == SDL_EVENT_MOUSE_MOTION && e.draggingSpawn &&
          e.selSpawn >= 0) {
        int bx, by;
        if (MouseToMap(e, static_cast<int>(ev.motion.x),
                       static_cast<int>(ev.motion.y), bx, by)) {
          auto& d = e.data.spawn.defs[e.selSpawn];
          d.x = static_cast<int16_t>(bx * 16);
          d.y = static_cast<int16_t>(by * 16);
          e.data.dirty = true;
        }
      }
      if (ev.type == SDL_EVENT_MOUSE_MOTION && e.painting) {
        int bx, by;
        if (MouseToMap(e, static_cast<int>(ev.motion.x),
                       static_cast<int>(ev.motion.y), bx, by))
          e.PaintAt(bx, by);
      }
      if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
        const int dir = ev.wheel.y > 0 ? -1 : 1;
        if (ev.wheel.x < kPalW)
          e.palScroll = std::max(0, e.palScroll + dir);
        else if (SDL_GetModState() & SDL_KMOD_SHIFT)
          e.scrollX = std::max(0, e.scrollX + dir);
        else
          e.scrollY = std::max(0, e.scrollY + dir);
      }
      if (ev.type == SDL_EVENT_KEY_DOWN) {
        const SDL_Keycode k = ev.key.key;
        const bool ctrl = (ev.key.mod & SDL_KMOD_CTRL) != 0;
        if (k == SDLK_ESCAPE) quit = true;
        if (k == SDLK_1) e.plane = 0;
        if (k == SDLK_2) e.plane = 1;
        if (k == SDLK_TAB) e.plane = 1 - e.plane;
        if (k == SDLK_T) e.tileMode = !e.tileMode;
        if (k == SDLK_E) {
          e.enemyMode = !e.enemyMode;
          if (e.enemyMode && e.selType < 0) {
            const auto types = e.SpawnTypes();
            if (!types.empty()) e.selType = types[0];
          }
        }
        if (k == SDLK_DELETE && e.enemyMode) e.DeleteSpawn(e.selSpawn);
        if (k == SDLK_Q && e.enemyMode && e.selSpawn >= 0)
          e.data.spawn.defs[e.selSpawn].nrg--;
        if (k == SDLK_W && e.enemyMode && e.selSpawn >= 0)
          e.data.spawn.defs[e.selSpawn].nrg++;
        if (k == SDLK_G) e.grid = !e.grid;
        if (k == SDLK_B && e.tileMode) e.CycleQuadBank();
        if (k == SDLK_H && e.tileMode) e.ToggleQuadFlip(true);
        if (k == SDLK_V && e.tileMode) e.ToggleQuadFlip(false);
        if (k == SDLK_EQUALS) e.zoom = std::min(4, e.zoom + 1);
        if (k == SDLK_MINUS) e.zoom = std::max(1, e.zoom - 1);
        if (k == SDLK_LEFT) e.scrollX = std::max(0, e.scrollX - 1);
        if (k == SDLK_RIGHT) e.scrollX++;
        if (k == SDLK_UP) e.scrollY = std::max(0, e.scrollY - 1);
        if (k == SDLK_DOWN) e.scrollY++;
        if (k == SDLK_LEFTBRACKET)
          LoadLevel(e, std::max(0, e.data.level - 1));
        if (k == SDLK_RIGHTBRACKET)
          LoadLevel(e, std::min(os::kLevelCount - 1, e.data.level + 1));
        if (k == SDLK_S && ctrl) {
          if (SavePack(e.data)) {
            e.data.dirty = false;
            e.status = "saved " + PackPath(e.data.level);
          } else {
            e.status = "save failed";
          }
        }
        if (k == SDLK_R && ctrl) {  // reset level from ROM
          LevelData d;
          if (LoadFromRom(e.rom, e.data.level, d)) {
            e.data = d;
            e.status = "reset from ROM";
          }
        }
      }
    }
    e.scrollX = std::min(e.scrollX, std::max(0, e.MapWide() - 1));
    e.scrollY = std::min(e.scrollY, std::max(0, e.MapDeep() - 1));
    Render(e);
    SDL_Delay(16);
  }
  SDL_DestroyRenderer(e.ren);
  SDL_DestroyWindow(e.win);
  SDL_Quit();
  return 0;
}
