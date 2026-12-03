// OSE - Open Stallone Editor.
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

#include "game/level_groups.h"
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
  // Pack v3: player start {plrX, plrY, mapX, mapY, pixX,
  // pixY} and level music id (-1 = ROM table).
  bool hasStart = false;
  int16_t start[6] = {0xC0, 0x150, 0, 0x28, -16, 0x40};
  int music = -1;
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
  bool ok = true;
  auto wr = [&](const void* p, size_t n) {
    if (std::fwrite(p, 1, n, f) != n) ok = false;
  };
  auto u32 = [&](uint32_t v) {
    const uint8_t b[4] = {static_cast<uint8_t>(v),
                          static_cast<uint8_t>(v >> 8),
                          static_cast<uint8_t>(v >> 16),
                          static_cast<uint8_t>(v >> 24)};
    wr(b, 4);
  };
  wr("OSLV", 4);
  u32(3);
  u32(static_cast<uint32_t>(d.level));
  u32(static_cast<uint32_t>(d.mapBlocksWide));
  u32(static_cast<uint32_t>(d.mapBlocksDeep));
  const std::vector<uint8_t>* blobs[6] = {&d.patA, &d.blkA, &d.mapA,
                                          &d.patB, &d.blkB, &d.mapB};
  for (const auto* b : blobs) u32(static_cast<uint32_t>(b->size()));
  for (const auto* b : blobs) wr(b->data(), b->size());
  wr(d.paletteBytes.data(), 128);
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
    wr(b, 8);
  }
  for (const auto& dat : d.spawn.dats) {
    uint8_t b[14];
    PutBE16(b, dat.st);
    PutBE16(b + 2, dat.st1);
    PutBE16(b + 4, dat.st2);
    PutBE16(b + 6, dat.ram);
    b[8] = dat.tmp1; b[9] = dat.tmp1a; b[10] = dat.tmp2;
    b[11] = dat.tmp2a; b[12] = dat.tmp3; b[13] = dat.tmp3a;
    wr(b, 14);
  }
  u32(static_cast<uint32_t>(d.spawn.detectTab.size()));
  wr(d.spawn.detectTab.data(), d.spawn.detectTab.size());
  // v3: start override flag + six i16, music i16.
  auto i16 = [&](int16_t v) {
    const uint8_t b[2] = {static_cast<uint8_t>(v),
                          static_cast<uint8_t>(v >> 8)};
    wr(b, 2);
  };
  u32(d.hasStart ? 1 : 0);
  for (int i = 0; i < 6; ++i) i16(d.start[i]);
  i16(static_cast<int16_t>(d.music));
  if (std::fclose(f) != 0) ok = false;
  return ok;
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
    off += detSize;
  }
  if (u32(4) >= 3 && off + 4 + 12 + 2 <= all.size()) {
    auto i16 = [&](size_t o) {
      return static_cast<int16_t>(static_cast<uint16_t>(
          all[o] | (all[o + 1] << 8)));
    };
    out.hasStart = u32(off) != 0;
    off += 4;
    for (int i = 0; i < 6; ++i) out.start[i] = i16(off + 2 * i);
    off += 12;
    out.music = i16(off);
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
  bool collisionMode = false;
  bool helpOpen = false;
  bool startMode = false;
  bool fillMode = false;
  int selAttr = 0;          // selected collision attribute
  int selPalBank = 0;       // palette swatch selection
  int selPalIdx = 1;
  int paintIdx = 1;         // pixel paint colour index
  int datField = 0;         // spawn dat field being edited
  std::string romPath;
  std::vector<LevelData> undoStack;
  std::vector<LevelData> redoStack;
  bool strokePushed = false;
  int selSpawn = -1;        // selected spawn index
  int selType = -1;         // selected enemy type to place
  bool draggingSpawn = false;

  void PushUndo() {
    undoStack.push_back(data);
    if (undoStack.size() > 64) undoStack.erase(undoStack.begin());
    redoStack.clear();
  }
  void Undo() {
    if (undoStack.empty()) return;
    redoStack.push_back(data);
    data = undoStack.back();
    undoStack.pop_back();
    selSpawn = -1;
    status = "undo";
  }
  void Redo() {
    if (redoStack.empty()) return;
    undoStack.push_back(data);
    data = redoStack.back();
    redoStack.pop_back();
    selSpawn = -1;
    status = "redo";
  }
  int selBlock = 0;
  int selTile = 0;
  int tileView = 0;  // 0 all, 1 used in map, 2 in selected block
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

  // The tile palette, organized: all tiles, only tiles the
  // current map actually uses, or just the selected block's
  // four tiles. U cycles the view in tile mode.
  std::vector<int> TileView() {
    std::vector<int> view;
    if (tileView == 2) {
      for (int q = 0; q < 4; ++q) {
        const int t = BlockName(selBlock, q) & 0x7FF;
        if (std::find(view.begin(), view.end(), t) == view.end())
          view.push_back(t);
      }
      return view;
    }
    if (tileView == 1) {
      std::vector<bool> used(TileCount(), false);
      for (int y = 0; y < MapDeep(); ++y)
        for (int x = 0; x < MapWide(); ++x) {
          const int b = MapBlockAt(x, y);
          if (b < 0) continue;
          for (int q = 0; q < 4; ++q) {
            const int t = BlockName(b, q) & 0x7FF;
            if (t < TileCount()) used[t] = true;
          }
        }
      for (int t = 0; t < TileCount(); ++t)
        if (used[t]) view.push_back(t);
      return view;
    }
    for (int t = 0; t < TileCount(); ++t) view.push_back(t);
    return view;
  }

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
    // Campfires are always placeable, even on levels whose
    // ROM data has none.
    if (std::find(types.begin(), types.end(), 25) == types.end())
      types.push_back(25);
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
    os::TriggerDef def{};
    os::TriggerDat dat{};
    if (src >= 0) {
      def = data.spawn.defs[src];
      if (src < static_cast<int>(data.spawn.dats.size()))
        dat = data.spawn.dats[src];
    } else if (selType == 25) {
      // Campfire (a_campfire = 25): synthesize the
      // t_campfire dat (TRIGEQUS.S) — varia 0 = burning.
      def.typ = 25;
      dat.st = 0x0102;   // s_on+s_fly, s_shd_y
      dat.st1 = 0x084A;  // s_inv, s_ignore+s_notect+s_isproj
      dat.st2 = 0x0030;  // s_zero, s_shd2 (id cleared below)
      dat.ram = 0x80;    // cmp_len
      dat.tmp1 = 1; dat.tmp1a = 0xF0;  // tmp 1,-$10,0,0,0
      dat.tmp3a = 2;     // palette3
    } else {
      return;
    }
    def.x = static_cast<int16_t>(bx * 16);
    def.y = static_cast<int16_t>(by * 16);
    // Clear the unique-id gate (dat.st2 low nibble): a clone
    // sharing the source's id would never spawn while the
    // source is alive.
    dat.st2 = static_cast<uint16_t>(dat.st2 & ~0xF);
    size_t at = data.spawn.defs.size();
    for (size_t i = 0; i < data.spawn.defs.size(); ++i)
      if (data.spawn.defs[i].x > def.x) { at = i; break; }
    data.spawn.defs.insert(data.spawn.defs.begin() + at, def);
    data.spawn.dats.insert(data.spawn.dats.begin() + at, dat);
    selSpawn = static_cast<int>(at);
    data.dirty = true;
  }

  // After a drag, move the spawn to its x-order position:
  // list order relative to scroll-lock entries decides
  // which arena segment a spawn belongs to.
  void ReinsertSpawn(int i) {
    if (i < 0 || i >= static_cast<int>(data.spawn.defs.size()))
      return;
    const os::TriggerDef def = data.spawn.defs[i];
    const os::TriggerDat dat =
        i < static_cast<int>(data.spawn.dats.size())
            ? data.spawn.dats[i]
            : os::TriggerDat{};
    data.spawn.defs.erase(data.spawn.defs.begin() + i);
    if (i < static_cast<int>(data.spawn.dats.size()))
      data.spawn.dats.erase(data.spawn.dats.begin() + i);
    size_t at = data.spawn.defs.size();
    for (size_t k = 0; k < data.spawn.defs.size(); ++k)
      if (data.spawn.defs[k].x > def.x) {
        at = k;
        break;
      }
    data.spawn.defs.insert(data.spawn.defs.begin() + at, def);
    data.spawn.dats.insert(data.spawn.dats.begin() + at, dat);
    selSpawn = static_cast<int>(at);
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

  // Collision attribute of a block (detect_tab[block]).
  int AttrOf(int block) {
    if (block < 0 ||
        block >= static_cast<int>(data.spawn.detectTab.size()))
      return 0;
    return data.spawn.detectTab[block];
  }
  void SetAttrOf(int block, int attr) {
    if (block < 0) return;
    if (block >= static_cast<int>(data.spawn.detectTab.size()))
      data.spawn.detectTab.resize(block + 1, 0);
    data.spawn.detectTab[block] = static_cast<uint8_t>(attr);
    data.dirty = true;
  }
  std::vector<int> DistinctAttrs() {
    std::vector<int> vals;
    for (uint8_t v : data.spawn.detectTab)
      if (std::find(vals.begin(), vals.end(), v) == vals.end())
        vals.push_back(v);
    std::sort(vals.begin(), vals.end());
    return vals;
  }

  void FloodFill(int bx, int by) {
    const int target = MapBlockAt(bx, by);
    if (target < 0 || target == selBlock) return;
    std::vector<std::pair<int, int>> stack{{bx, by}};
    while (!stack.empty()) {
      const auto [x, y] = stack.back();
      stack.pop_back();
      if (MapBlockAt(x, y) != target) continue;
      PaintAt(x, y);
      stack.emplace_back(x + 1, y);
      stack.emplace_back(x - 1, y);
      stack.emplace_back(x, y + 1);
      stack.emplace_back(x, y - 1);
    }
  }

  void ResizeMap(int dw, int dd) {
    const int nw = std::clamp(data.mapBlocksWide + dw, 16, 512);
    const int nd = std::clamp(data.mapBlocksDeep + dd, 8, 128);
    if (nw == data.mapBlocksWide && nd == data.mapBlocksDeep)
      return;
    std::vector<uint8_t> nm(static_cast<size_t>(nw) * nd * 2, 0);
    for (int y = 0; y < std::min(nd, data.mapBlocksDeep); ++y)
      for (int x = 0; x < std::min(nw, data.mapBlocksWide); ++x) {
        const size_t so =
            (static_cast<size_t>(y) * data.mapBlocksWide + x) * 2;
        const size_t doff = (static_cast<size_t>(y) * nw + x) * 2;
        if (so + 1 < data.mapA.size()) {
          nm[doff] = data.mapA[so];
          nm[doff + 1] = data.mapA[so + 1];
        }
      }
    data.mapA = nm;
    data.mapBlocksWide = nw;
    data.mapBlocksDeep = nd;
    data.dirty = true;
    status = "resized";
  }

  void AddTile() {
    Pat().insert(Pat().end(), 32, 0);
    selTile = TileCount() - 1;
    data.dirty = true;
  }
  void AddBlock() {
    Blk().insert(Blk().end(), 8, 0);
    selBlock = BlockCount() - 1;
    data.dirty = true;
  }

  void PaintPixel(int px, int py) {
    auto& pat = Pat();
    if (selTile < 0 || selTile >= TileCount()) return;
    uint8_t& byte = pat[selTile * 32 + py * 4 + px / 2];
    if (px % 2 == 0)
      byte = static_cast<uint8_t>((byte & 0x0F) | (paintIdx << 4));
    else
      byte = static_cast<uint8_t>((byte & 0xF0) | paintIdx);
    data.dirty = true;
  }

  void SetStartAt(int bx, int by) {
    const int plrX = bx * 16 + 8;
    const int plrY = by * 16 + 16;
    const int mapX = std::max(0, plrX - 0xC0);
    const int mapY = std::max(0, plrY - 0x128);
    data.start[0] = static_cast<int16_t>(plrX);
    data.start[1] = static_cast<int16_t>(plrY);
    data.start[2] = static_cast<int16_t>(mapX);
    data.start[3] = static_cast<int16_t>(mapY);
    data.start[4] = static_cast<int16_t>(-mapX - 16);
    data.start[5] = static_cast<int16_t>(mapY + 0x18);
    data.hasStart = true;
    data.dirty = true;
  }

  // Spawn dat fields by index: st st1 st2 ram tmp1 tmp1a
  // tmp2 tmp2a tmp3 tmp3a.
  void AdjustDat(int delta) {
    if (selSpawn < 0 ||
        selSpawn >= static_cast<int>(data.spawn.dats.size()))
      return;
    auto& d = data.spawn.dats[selSpawn];
    uint16_t* words[4] = {&d.st, &d.st1, &d.st2, &d.ram};
    uint8_t* bytes[6] = {&d.tmp1, &d.tmp1a, &d.tmp2,
                         &d.tmp2a, &d.tmp3, &d.tmp3a};
    if (datField < 4)
      *words[datField] =
          static_cast<uint16_t>(*words[datField] + delta);
    else
      *bytes[datField - 4] =
          static_cast<uint8_t>(*bytes[datField - 4] + delta);
    data.dirty = true;
  }
};

constexpr int kWinW = 1280;
constexpr int kWinH = 800;
constexpr int kPalX = 0;
constexpr int kPalW = 272;
constexpr int kMapX = kPalW + 8;
constexpr int kTopY = 96;

void DrawText(Editor& e, int x, int y, const std::string& s) {
  SDL_SetRenderDrawColor(e.ren, 230, 230, 230, 255);
  SDL_RenderDebugText(e.ren, static_cast<float>(x), static_cast<float>(y),
                      s.c_str());
}

const char* TypeName(int t) {
  switch (t) {
    case 2: return "KungFu"; case 3: return "Scroll lock";
    case 5: return "Gun pickup"; case 6: return "Knife pickup";
    case 8: return "Rifleman"; case 11: return "Dynaman";
    case 14: return "Knifeman"; case 16: return "Rockman";
    case 19: return "Uziman"; case 21: return "Enemy";
    case 22: return "Knifeman 2"; case 23: return "Avalanche";
    case 24: return "Avalanche head"; case 25: return "Campfire";
    case 26: return "Strongman"; case 27: return "Boxer";
    case 28: return "Judo"; case 29: return "Qualen (boss)";
    case 30: return "Travers"; case 31: return "Rifleman 2";
    case 41: return "Chopper (boss)"; case 48: return "Strong boss";
    case 49: return "KungFu boss"; case 50: return "Boxer boss";
    case 51: return "Level change";
    default: return "Other";
  }
}

void Render(Editor& e) {
  SDL_SetRenderDrawColor(e.ren, 16, 16, 22, 255);
  SDL_RenderClear(e.ren);

  char title[256];
  std::snprintf(title, sizeof(title),
                "Main %d-%d %s (level %d)  Plane %s  %s  Block %d/%d  "
                "Tile %d/%d  %s%s",
                os::MainLevelOf(e.data.level),
                os::SubLevelOf(e.data.level),
                os::kMainLevelName[os::MainLevelOf(e.data.level) - 1],
                e.data.level + 1, e.plane == 0 ? "A" : "B",
                e.collisionMode
                    ? "COLLISION MODE"
                    : e.startMode
                          ? "START MODE"
                          : e.enemyMode
                                ? "ENEMY MODE"
                                : (e.tileMode ? "TILE MODE" : "PAINT MODE"),
                e.selBlock,
                e.BlockCount() - 1, e.selTile, e.TileCount() - 1,
                e.status.c_str(), e.data.dirty ? "  *unsaved*" : "");
  DrawText(e, 8, 8, title);
  DrawText(e, 8, 24,
           "Click=select/paint  Right-click=pick  1/2 plane  T tile  "
           "E enemy  C collision  P start  F fill  Ctrl+S save  F5 play");
  DrawText(e, 8, 40,
           "Ctrl+Z/Y undo/redo  Shift+arrows resize  N new tile  M new "
           "block  [ ] level  G grid  +/- zoom  7/8/9 palette R/G/B");
  // Clickable mode tabs.
  {
    const char* tabs[6] = {"PAINT", "TILES", "ENEMIES",
                           "COLLISION", "START", "HELP (H)"};
    const bool active[6] = {
        !e.tileMode && !e.enemyMode && !e.collisionMode && !e.startMode,
        e.tileMode, e.enemyMode, e.collisionMode, e.startMode, e.helpOpen};
    for (int i = 0; i < 6; ++i) {
      const int x = 8 + i * 110;
      if (active[i]) {
        SDL_SetRenderDrawColor(e.ren, 60, 70, 110, 255);
        SDL_FRect bg{static_cast<float>(x - 4), 54, 104, 16};
        SDL_RenderFillRect(e.ren, &bg);
      }
      DrawText(e, x, 56, tabs[i]);
    }
    const char* hint =
        e.collisionMode
            ? "Collision: pick a solidity number, click a block to set it. 0=air 1=solid"
            : e.startMode
                  ? "Start: click the map to place Gabe's start. ,/. changes the level song"
                  : e.enemyMode
                        ? "Enemies: pick a type, click the map to place. Drag to move, Del deletes"
                        : e.tileMode
                              ? "Tiles: pick a tile, click a corner of the block preview to use it"
                              : "Paint: pick a block on the left, click or drag on the map to paint";
    DrawText(e, 8, 72, hint);
  }
  if (e.helpOpen) {
    SDL_SetRenderDrawColor(e.ren, 10, 10, 16, 255);
    SDL_FRect bg{60, 60, 900, 560};
    SDL_RenderFillRect(e.ren, &bg);
    SDL_SetRenderDrawColor(e.ren, 255, 220, 80, 255);
    SDL_RenderRect(e.ren, &bg);
    const char* lines[] = {
        "OSE - Open Stallone Editor",
        "",
        "What you are editing: one sublevel. The game has 7 main",
        "levels (the manual's story levels) made of 15 sublevels;",
        "[ ] steps through sublevels. A sublevel is a grid of blocks;",
        "each block is four 8x8 tiles. Plane A is the foreground,",
        "plane B the background mountains.",
        "",
        "PAINT      pick a block, paint it on the map",
        "TILES      change what a block is made of; paint tile pixels",
        "ENEMIES    place enemies, bosses and scroll locks (arenas)",
        "COLLISION  set which blocks are solid, slippery, deadly...",
        "START      where Gabe starts, and the level's song",
        "",
        "Save with Ctrl+S. The game loads levelNN.oslevel automatically",
        "when it sits next to the game. F5 saves and playtests.",
        "",
        "Keys: [ ] change level   1/2 plane   G grid   +/- zoom",
        "Ctrl+Z undo   Ctrl+Y redo   Shift+arrows resize the map",
        "F flood fill   N new tile   M new block   right-click picks",
        "",
        "Press H or click to close this help.",
    };
    int y = 84;
    for (const char* line : lines) {
      DrawText(e, 84, y, line);
      y += 22;
    }
    SDL_RenderPresent(e.ren);
    return;
  }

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
                       : (e.tileMode
                              ? (e.tileView == 1
                                     ? "Palette: TILES USED IN MAP (U)"
                                     : e.tileView == 2
                                           ? "Palette: BLOCK'S TILES (U)"
                                           : "Palette: ALL TILES (U)")
                              : "Palette: BLOCKS"));
  if (e.enemyMode) {
    char eb[200];
    if (e.selSpawn >= 0 &&
        e.selSpawn < static_cast<int>(e.data.spawn.defs.size())) {
      const auto& d = e.data.spawn.defs[e.selSpawn];
      const auto& t = e.data.spawn.dats[e.selSpawn];
      std::snprintf(eb, sizeof(eb),
                    "spawn %d typ %d pal %d nrg %d varia %d at %d,%d",
                    e.selSpawn, d.typ, d.pal, d.nrg, d.varia, d.x, d.y);
      DrawText(e, 84, kTopY + 48, eb);
      std::snprintf(eb, sizeof(eb),
                    "dat[%d] st %d st1 %d st2 %d ram %d t %d %d %d %d %d %d",
                    e.datField, t.st, t.st1, t.st2, t.ram, t.tmp1,
                    t.tmp1a, t.tmp2, t.tmp2a, t.tmp3, t.tmp3a);
      DrawText(e, 84, kTopY + 64, eb);
    } else {
      std::snprintf(eb, sizeof(eb), "%d spawns; type %d selected",
                    static_cast<int>(e.data.spawn.defs.size()),
                    e.selType);
      DrawText(e, 84, kTopY + 48, eb);
    }
  }
  if (e.collisionMode) {
    char cb[128];
    std::snprintf(cb, sizeof(cb), "attr %d block %d", e.selAttr,
                  e.selBlock);
    DrawText(e, 84, kTopY + 48, cb);
  }
  if (e.startMode) {
    char sb[128];
    const char* song = e.data.music == 1   ? "Action 1"
                       : e.data.music == 2 ? "Climb"
                       : e.data.music == 5 ? "Action 2"
                       : e.data.music == 7 ? "Cave"
                       : e.data.music == 8 ? "Boss"
                                           : "ROM default";
    std::snprintf(sb, sizeof(sb), "start %d,%d  song: %s (,/. cycle)",
                  e.data.start[0], e.data.start[1], song);
    DrawText(e, 84, kTopY + 48, sb);
  }

  // Palette swatches (4 banks x 16) and the tile pixel
  // editor preview.
  for (int b = 0; b < 4; ++b)
    for (int i = 0; i < 16; ++i) {
      const SDL_Color cc = e.PalColor(b, i);
      SDL_SetRenderDrawColor(e.ren, cc.r, cc.g, cc.b, 255);
      SDL_FRect rc{static_cast<float>(170 + i * 6),
                   static_cast<float>(kTopY + 16 + b * 8), 5, 7};
      SDL_RenderFillRect(e.ren, &rc);
      if (b == e.selPalBank && i == e.selPalIdx) {
        SDL_SetRenderDrawColor(e.ren, 255, 220, 80, 255);
        SDL_RenderRect(e.ren, &rc);
      }
    }
  DrawText(e, 170, kTopY + 50, "palette");
  if (e.tileMode) {
    DrawText(e, 84, kTopY + 80, "tile pixels:");
    e.DrawTile(e.selTile, (qn >> 13) & 3, false, false, 84,
               kTopY + 96, 4);
    SDL_SetRenderDrawColor(e.ren, 255, 220, 80, 255);
    SDL_FRect rc{84, static_cast<float>(kTopY + 96), 32, 32};
    SDL_RenderRect(e.ren, &rc);
  }

  // Palette: blocks (32px) or tiles (16px), 8 per row.
  const int palY = kTopY + 140;
  if (e.enemyMode) {
    const auto types = e.SpawnTypes();
    for (int i = 0; i < static_cast<int>(types.size()); ++i) {
      const int y = palY + i * 16;
      if (y > kWinH - 24) break;
      int count = 0;
      for (const auto& d : e.data.spawn.defs)
        if (d.typ == types[i]) count++;
      char tb[64];
      std::snprintf(tb, sizeof(tb), "%s %s (%d)  x%d",
                    types[i] == e.selType ? ">" : " ",
                    TypeName(types[i]), types[i], count);
      DrawText(e, 8, y, tb);
    }
  }
  if (e.collisionMode) {
    const auto attrs = e.DistinctAttrs();
    for (int i = 0; i < static_cast<int>(attrs.size()); ++i) {
      const int y = palY + i * 16;
      if (y > kWinH - 24) break;
      int count = 0;
      for (uint8_t v : e.data.spawn.detectTab)
        if (v == attrs[i]) count++;
      char ab[64];
      std::snprintf(ab, sizeof(ab), "%s attr %d  x%d blocks",
                    attrs[i] == e.selAttr ? ">" : " ", attrs[i], count);
      DrawText(e, 8, y, ab);
    }
  }
  const int cell = e.tileMode ? 16 : 32;
  const int perRow = e.tileMode ? 16 : 8;
  const std::vector<int> tview =
      e.tileMode ? e.TileView() : std::vector<int>{};
  const int count =
      e.tileMode ? static_cast<int>(tview.size()) : e.BlockCount();
  const int rowsVisible = (kWinH - palY - 8) / cell;
  for (int i = 0; !e.enemyMode && !e.collisionMode && i < count; ++i) {
    const int row = i / perRow - e.palScroll;
    if (row < 0 || row >= rowsVisible) continue;
    const int x = kPalX + 8 + (i % perRow) * cell;
    const int y = palY + row * cell;
    const int item = e.tileMode ? tview[i] : i;
    if (e.tileMode)
      e.DrawTile(item, (qn >> 13) & 3, false, false, x, y, 2);
    else
      e.DrawBlock(item, x, y, 2);
    const int sel = e.tileMode ? e.selTile : e.selBlock;
    if (item == sel) {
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
      // "!" = outside every camera window: never triggers.
      const int rlim = std::max(
          0, ((e.data.mapBlocksWide * 2 + 4 - 40) * 8) - 16);
      const int blim =
          std::max(0, ((e.data.mapBlocksDeep * 2 - 28) * 8) + 4);
      const bool unreach = d.x > rlim + 0x130 || d.x < -0x50 ||
                           d.y > blim + 0x120 || d.y < -0x40;
      std::snprintf(nb, sizeof(nb), "%d%s", d.typ,
                    unreach ? "!" : "");
      DrawText(e, x + 2, y + 2, nb);
    }
  }
  if (e.collisionMode && e.plane == 0) {
    for (int r = 0; r < rows; ++r)
      for (int c = 0; c < cols; ++c) {
        const int b = e.MapBlockAt(e.scrollX + c, e.scrollY + r);
        if (b < 0) continue;
        const int attr = e.AttrOf(b);
        SDL_SetRenderDrawBlendMode(e.ren, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(
            e.ren, static_cast<uint8_t>((attr * 67) % 256),
            static_cast<uint8_t>((attr * 131) % 256),
            static_cast<uint8_t>((attr * 197) % 256), 110);
        SDL_FRect rc{static_cast<float>(kMapX + c * bs),
                     static_cast<float>(kTopY + r * bs),
                     static_cast<float>(bs), static_cast<float>(bs)};
        SDL_RenderFillRect(e.ren, &rc);
        char nb[16];
        std::snprintf(nb, sizeof(nb), "%d", attr);
        DrawText(e, kMapX + c * bs + 2, kTopY + r * bs + 2, nb);
      }
    SDL_SetRenderDrawBlendMode(e.ren, SDL_BLENDMODE_NONE);
  }
  if (e.startMode && e.data.hasStart) {
    const int bx = e.data.start[0] / 16 - e.scrollX;
    const int by = e.data.start[1] / 16 - e.scrollY;
    if (bx >= 0 && by >= 0 && bx < cols && by < rows) {
      SDL_SetRenderDrawColor(e.ren, 80, 255, 120, 255);
      SDL_FRect rc{static_cast<float>(kMapX + bx * bs),
                   static_cast<float>(kTopY + by * bs),
                   static_cast<float>(bs), static_cast<float>(bs)};
      SDL_RenderRect(e.ren, &rc);
      DrawText(e, kMapX + bx * bs + 2, kTopY + by * bs + 2, "P");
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
  // Palette swatches.
  if (mx >= 170 && mx < 170 + 16 * 6 && my >= kTopY + 16 &&
      my < kTopY + 16 + 32) {
    e.selPalBank = (my - kTopY - 16) / 8;
    e.selPalIdx = (mx - 170) / 6;
    e.paintIdx = e.selPalIdx;
    return;
  }
  // Tile pixel editor preview.
  if (e.tileMode && mx >= 84 && mx < 116 && my >= kTopY + 96 &&
      my < kTopY + 128) {
    if (!e.strokePushed) {
      e.PushUndo();
      e.strokePushed = true;
    }
    e.PaintPixel((mx - 84) / 4, (my - kTopY - 96) / 4);
    e.painting = true;
    return;
  }
  // Block preview quadrants.
  if (mx >= 8 && mx < 72 && my >= kTopY + 16 && my < kTopY + 80) {
    e.selQuad = ((my - kTopY - 16) / 32) * 2 + (mx - 8) / 32;
    if (e.tileMode) {
      e.PushUndo();
      e.SetQuadTile(e.selTile);
    }
    return;
  }
  // Palette.
  const int palY = kTopY + 140;
  if (e.collisionMode && mx >= kPalX && mx < kPalX + kPalW &&
      my >= palY) {
    const auto attrs = e.DistinctAttrs();
    const int idx = (my - palY) / 16;
    if (idx >= 0 && idx < static_cast<int>(attrs.size()))
      e.selAttr = attrs[idx];
    return;
  }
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
    if (e.tileMode) {
      const std::vector<int> tview = e.TileView();
      if (idx >= 0 && idx < static_cast<int>(tview.size()))
        e.selTile = tview[idx];
    } else if (idx >= 0 && idx < e.BlockCount()) {
      e.selBlock = idx;
    }
    return;
  }
  // Map.
  int bx, by;
  if (MouseToMap(e, mx, my, bx, by)) {
    if (e.startMode) {
      if (!right) {
        e.PushUndo();
        e.SetStartAt(bx, by);
      }
      return;
    }
    if (e.collisionMode && e.plane == 0) {
      const int b = e.MapBlockAt(bx, by);
      if (b >= 0) {
        e.selBlock = b;
        if (!right) {
          e.PushUndo();
          e.SetAttrOf(b, e.selAttr);
        }
      }
      return;
    }
    if (e.enemyMode) {
      const int hit = e.SpawnAtBlock(bx, by);
      if (right) {
        if (hit >= 0) {
          e.PushUndo();
          e.DeleteSpawn(hit);
        }
      } else if (hit >= 0) {
        e.selSpawn = hit;
        e.draggingSpawn = true;
      } else {
        e.PushUndo();
        e.PlaceSpawn(bx, by);
      }
      return;
    }
    if (right) {
      const int b = e.MapBlockAt(bx, by);
      if (b >= 0) e.selBlock = b;
    } else {
      e.PushUndo();
      e.strokePushed = true;
      if (e.fillMode)
        e.FloodFill(bx, by);
      else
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
  // v3 fields: collision attr, start override, music, resize.
  if (d.spawn.detectTab.size() < 4) d.spawn.detectTab.resize(4, 0);
  d.spawn.detectTab[1] = 0x2A;
  d.hasStart = true;
  d.start[0] = 0x120;
  d.start[1] = 0x180;
  d.music = 5;
  d.mapBlocksWide += 2;
  d.mapA.resize(static_cast<size_t>(d.mapBlocksWide) *
                    d.mapBlocksDeep * 2,
                0);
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
                  back.hasStart == d.hasStart &&
                  back.start[0] == d.start[0] &&
                  back.start[1] == d.start[1] && back.music == d.music &&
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
  int startMode = 0;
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
    else if (a == "--collision")
      startMode = 1;
    else if (a == "--start")
      startMode = 2;
    else if (a == "--help")
      startMode = 3;
    else if (a.rfind("--level=", 0) == 0)
      startLevel = std::atoi(a.c_str() + 8);
    else if (!a.empty() && a[0] != '-')
      romPath = a;
  }

  Editor e;
  e.romPath = romPath;
  if (!e.rom.Load(romPath)) {
    std::fprintf(stderr, "OSE: cannot load ROM '%s'\n",
                 romPath.c_str());
    return 1;
  }
  if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
  e.win = SDL_CreateWindow("OSE - Open Stallone Editor", kWinW, kWinH, 0);
  e.ren = SDL_CreateRenderer(e.win, nullptr);
  if (!e.win || !e.ren) return 1;
  LoadLevel(e, startLevel);
  if (startEnemy) {
    e.enemyMode = true;
    const auto types = e.SpawnTypes();
    if (!types.empty()) e.selType = types[0];
  }
  if (startMode == 1) e.collisionMode = true;
  if (startMode == 2) {
    e.startMode = true;
    e.SetStartAt(4, 10);
  }
  if (startMode == 3) e.helpOpen = true;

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
        if (e.helpOpen) { e.helpOpen = false; continue; }
        if (ev.button.y >= 54 && ev.button.y < 72 &&
            ev.button.x >= 4 && ev.button.x < 4 + 6 * 110) {
          const int tab = (static_cast<int>(ev.button.x) - 4) / 110;
          e.tileMode = tab == 1;
          e.enemyMode = tab == 2;
          e.collisionMode = tab == 3;
          e.startMode = tab == 4;
          if (tab == 5) e.helpOpen = true;
          continue;
        }
        HandleClick(e, static_cast<int>(ev.button.x),
                    static_cast<int>(ev.button.y),
                    ev.button.button == SDL_BUTTON_RIGHT);
      }
      if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        e.painting = false;
        if (e.draggingSpawn) e.ReinsertSpawn(e.selSpawn);
        e.draggingSpawn = false;
        e.strokePushed = false;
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
        const int mx = static_cast<int>(ev.motion.x);
        const int my = static_cast<int>(ev.motion.y);
        if (e.tileMode && mx >= 84 && mx < 116 && my >= kTopY + 96 &&
            my < kTopY + 128) {
          e.PaintPixel((mx - 84) / 4, (my - kTopY - 96) / 4);
        } else if (!e.fillMode && !e.collisionMode && !e.startMode) {
          int bx, by;
          if (MouseToMap(e, mx, my, bx, by)) e.PaintAt(bx, by);
        }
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
        if (k == SDLK_U && e.tileMode) {
          e.tileView = (e.tileView + 1) % 3;
          e.palScroll = 0;
        }
        if (k == SDLK_C) { e.collisionMode = !e.collisionMode; if (e.collisionMode) e.plane = 0; }
        if (k == SDLK_P) e.startMode = !e.startMode;
        if (k == SDLK_F) e.fillMode = !e.fillMode;
        if (k == SDLK_E) {
          e.enemyMode = !e.enemyMode;
          if (e.enemyMode && e.selType < 0) {
            const auto types = e.SpawnTypes();
            if (!types.empty()) e.selType = types[0];
          }
        }
        if (k == SDLK_Z && ctrl) e.Undo();
        if (k == SDLK_Y && ctrl) e.Redo();
        if (k == SDLK_N) {
          e.PushUndo();
          e.AddTile();
        }
        if (k == SDLK_M) {
          e.PushUndo();
          e.AddBlock();
        }
        if (k == SDLK_F5) {
          if (SavePack(e.data)) {
            e.data.dirty = false;
            const char* base = SDL_GetBasePath();
            std::string exe = base ? base : "";
#ifdef _WIN32
            exe += "OpenStallone.exe";
#else
            exe += "OpenStallone";
#endif
            const char* args[3] = {exe.c_str(), e.romPath.c_str(),
                                   nullptr};
            if (SDL_CreateProcess(args, false))
              e.status = "playtest launched";
            else
              e.status = "playtest launch failed";
          }
        }
        // Palette channel edit: 7/8/9 = R/G/B +1 (Shift -1).
        if (k == SDLK_7 || k == SDLK_8 || k == SDLK_9) {
          e.PushUndo();
          const int shift = (k == SDLK_7) ? 0 : (k == SDLK_8) ? 4 : 8;
          const int delta = (ev.key.mod & SDL_KMOD_SHIFT) ? -1 : 1;
          uint8_t* p =
              &e.data.paletteBytes[(e.selPalBank * 16 + e.selPalIdx) * 2];
          uint16_t w = BE16(p);
          int v = std::clamp(((w >> shift) & 0xF) + delta, 0, 14);
          w = static_cast<uint16_t>((w & ~(0xF << shift)) |
                                    (v << shift));
          PutBE16(p, w);
          e.data.dirty = true;
        }
        if (e.startMode && (k == SDLK_COMMA || k == SDLK_PERIOD)) {
          // Level songs: ROM default, Action 1, Climb,
          // Action 2, Cave, Boss (lev_mus ids).
          static constexpr int kSongs[6] = {-1, 1, 2, 5, 7, 8};
          int idx = 0;
          for (int i = 0; i < 6; ++i)
            if (kSongs[i] == e.data.music) idx = i;
          idx = (idx + (k == SDLK_PERIOD ? 1 : 5)) % 6;
          e.PushUndo();
          e.data.music = kSongs[idx];
          e.data.dirty = true;
        }
        if (k == SDLK_DELETE && e.enemyMode) {
          e.PushUndo();
          e.DeleteSpawn(e.selSpawn);
        }
        if (e.enemyMode && e.selSpawn >= 0 &&
            e.selSpawn < static_cast<int>(e.data.spawn.defs.size())) {
          auto& d = e.data.spawn.defs[e.selSpawn];
          if (k == SDLK_Q) d.nrg--;
          if (k == SDLK_W) d.nrg++;
          if (k == SDLK_A) d.varia--;
          if (k == SDLK_D) d.varia++;
          if (k == SDLK_Z && !ctrl) d.pal--;
          if (k == SDLK_X) d.pal++;
          if (k == SDLK_COMMA) d.typ--;
          if (k == SDLK_PERIOD) d.typ++;
          if (k >= SDLK_F1 && k <= SDLK_F4)
            e.datField = static_cast<int>(k - SDLK_F1);
          if (k == SDLK_F6) e.datField = (e.datField + 1) % 10;
          if (k == SDLK_EQUALS && (ev.key.mod & SDL_KMOD_ALT))
            e.AdjustDat(1);
          if (k == SDLK_MINUS && (ev.key.mod & SDL_KMOD_ALT))
            e.AdjustDat(-1);
          e.data.dirty = true;
        }
        if (k == SDLK_G) e.grid = !e.grid;
        if (k == SDLK_B && e.tileMode) {
          e.PushUndo();
          e.CycleQuadBank();
        }
        if (k == SDLK_H && e.tileMode) {
          e.PushUndo();
          e.ToggleQuadFlip(true);
        }
        if (k == SDLK_V && e.tileMode) {
          e.PushUndo();
          e.ToggleQuadFlip(false);
        }
        if (k == SDLK_EQUALS && !(ev.key.mod & SDL_KMOD_ALT))
          e.zoom = std::min(4, e.zoom + 1);
        if (k == SDLK_MINUS && !(ev.key.mod & SDL_KMOD_ALT))
          e.zoom = std::max(1, e.zoom - 1);
        const bool shift = (ev.key.mod & SDL_KMOD_SHIFT) != 0;
        if (k == SDLK_LEFT && shift) {
          e.PushUndo();
          e.ResizeMap(-1, 0);
        } else if (k == SDLK_LEFT)
          e.scrollX = std::max(0, e.scrollX - 1);
        if (k == SDLK_RIGHT && shift) {
          e.PushUndo();
          e.ResizeMap(1, 0);
        } else if (k == SDLK_RIGHT)
          e.scrollX++;
        if (k == SDLK_UP && shift) {
          e.PushUndo();
          e.ResizeMap(0, -1);
        } else if (k == SDLK_UP)
          e.scrollY = std::max(0, e.scrollY - 1);
        if (k == SDLK_DOWN && shift) {
          e.PushUndo();
          e.ResizeMap(0, 1);
        } else if (k == SDLK_DOWN)
          e.scrollY++;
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
