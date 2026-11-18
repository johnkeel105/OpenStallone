// OpenStallone — level data: from the ROM, through SWD, into
// Blast16 planes.
//
// The game keeps per-level pointer vectors in ROM (MAIN.S:
// char_a_v, char_b_v, blk_v, b_blk_v, map_v, b_map_v), indexed
// by level number. Each entry points at a packed block in the
// ROM; decompressswd unpacks it. A level's two scroll planes
// are each: a pattern set, a block set (a block is 2x2 tiles,
// stored as four hardware name words), and a map (one big-endian
// word per block: the block's byte offset into the block set).
//
// In the hardware the two planes' pattern sets live in separate
// VRAM regions (plane A at $0000, plane B at $6000), so a name
// word's tile index is relative to its plane's pattern base.
// Blast16 has one pattern space, so the loader loads each
// plane's patterns at a base tile and biases its name words by
// that base — the rendered result is identical.
//
// Palettes live in a pool of 32-byte banks in the ROM; a level's
// four CRAM banks are consecutive pool entries (for Level 1 the
// set starts at $D1C3C). Which banks a plane's tiles actually
// use is visible in the block data: Level 1's plane A blocks
// all select bank 0, its plane B blocks bank 1.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "game/enemies.h"

#include "src/render/blast16/blast16_renderer.h"

namespace openstallone {

// The ROM pointer vectors (addresses from the extracted symbol
// table, docs/openstallone_symbols.csv) and the level count:
// each vector holds 13 entries before the next table begins.
inline constexpr size_t kCharAVector = 0x105a;
inline constexpr size_t kCharBVector = 0x10b4;
inline constexpr size_t kBlockAVector = 0x114a;
inline constexpr size_t kBlockBVector = 0x11c2;
inline constexpr size_t kMapAVector = 0x110e;
inline constexpr size_t kMapBVector = 0x1186;
inline constexpr int kLevelCount = 15;

// One level's six packed-asset ROM offsets.
struct LevelVectors {
  uint32_t patternsA, patternsB, blocksA, blocksB, mapA, mapB;
};
LevelVectors ReadLevelVectors(const class RomImage& rom, int level);

// One packed asset: where it sits in the ROM and the size it
// unpacks to. Level 1's assets, kept as named test vectors.
struct PackedAsset {
  size_t romOffset;
  size_t packedSize;
  size_t unpackedSize;
};
inline constexpr PackedAsset kLevel1PatternsA{0x40000, 0x30b8, 14592};
inline constexpr PackedAsset kLevel1BlocksA{0xc0000, 0x1064, 1912};
inline constexpr PackedAsset kLevel1MapA{0xc06b8, 0x932, 6400};
inline constexpr PackedAsset kLevel1BackgroundPatterns{0x41d8e, 4906, 8128};
inline constexpr PackedAsset kLevel1BackgroundBlocks{0xc0d34, 590, 640};
inline constexpr PackedAsset kLevel1BackgroundMap{0xc0f82, 226, 1024};

// Level 1's palette set: four consecutive 32-byte banks in the
// ROM palette pool. (The l11_pal_list vector, despite the name,
// lists the level's SPRITE palettes.)
inline constexpr size_t kLevel1PalettePoolOffset = 0xd1c3c;

// Level 1's plane widths, in blocks: the background map is the
// full 32x16-block plane; the foreground map is a 200x16-block
// level that the game streams a 32-block window from.
inline constexpr int kLevel1BackgroundMapBlocksWide = 32;
inline constexpr int kLevel1ForegroundMapBlocksWide = 200;

// Per-level map dimensions (MAIN.S set_dims, called from
// set_level for every level): wide_v / deep_v are big-endian
// WORD tables, 15 entries each (levnum 0-14, the same range
// as the spawn-table vectors). Each entry is the plane A
// map's size in TILES: the MAIN.S dc.w values are written
// N*2 (N = size in blocks) because a block is 2 tiles across,
// so the stored word is at once the width in tiles and the
// map's row stride in bytes (one word per block in the map).
// set_dims copies the word to map_wide / map_deep (its
// move.l also drags the NEXT entry into the longword's low
// half, but every consumer reads the word at map_wide /
// map_deep, i.e. this level's own entry); set_maplines then
// builds mapline_tab[i] = i * map_wide, and the DETECT.S
// probes index map rows by it (the port's
// EnemyWorld.mapWideBytes is this word).
//
// Plane B has no per-level dimensions: it is the fixed
// 64x32-tile VDP plane, and prnt_scrl_b streams it as 16
// rows of 32 blocks with 64-byte rows. Every level's bg map
// decompresses to exactly 1024 bytes (32x16 blocks x 2).
inline constexpr size_t kWideVector = 0x123a;
inline constexpr size_t kDeepVector = 0x1258;
inline constexpr int kLevelDimsCount = 15;
inline constexpr int kBackgroundMapBlocksHigh = 16;

// One level's map dimensions, read from wide_v / deep_v.
// Valid levels are 0..kLevelDimsCount-1.
struct LevelDims {
  int mapBlocksWide;  // plane A map width, in blocks
  int mapBlocksDeep;  // plane A map depth, in blocks
  int mapRowBytes;    // map_wide: bytes per plane A map row
};
LevelDims ReadLevelDims(const RomImage& rom, int level);

// A level plane's unpacked parts.
struct LevelArt {
  std::span<const uint8_t> patterns;  // 32 bytes per tile
  std::span<const uint8_t> blocks;    // 8 bytes per block
  std::span<const uint8_t> map;       // 2 bytes per block
  std::span<const uint8_t> palettes;  // 4 banks x 32 bytes CRAM
};

// Builds one window of a plane: loads the patterns at tileBase,
// expands the map window at (windowBlockX, windowBlockY) sized
// planeBlocksWide x planeBlocksHigh into the plane, biasing
// name words by tileBase, and loads the palettes (shared by
// both planes; call for either plane, it is idempotent).
void BuildPlane(daybreak::render::blast16::Blast16Renderer& renderer,
                daybreak::render::blast16::Plane plane,
                const LevelArt& art, int mapBlocksWide, int tileBase,
                int windowBlockX = 0, int windowBlockY = 0,
                int planeBlocksWide = 32, int planeBlocksHigh = 16);

// The Level 1 background as originally verified (plane B only,
// patterns at base 0). Kept as the regression anchor; the
// composite path is BuildPlane for both planes.
void BuildLevelBackground(daybreak::render::blast16::Blast16Renderer& renderer,
                          const LevelArt& art);

// The level spawn/collision tables (MAIN.S set_tables):
// detect_v / trig_v / trig_dat_v are three more ROM pointer
// vectors, 15 entries each (levels 0-14; the graphics vectors
// above only cover 13). detect_tab is the per-block collision
// attribute table the DETECT.S probes index by (block word
// >> 3); trigger_tab / trigger_tab_dat are the level's spawn
// list and its parallel data list (TRIGEQUS.S layouts).
inline constexpr size_t kDetectVector = 0x132a;
inline constexpr size_t kTrigVector = 0x1366;
inline constexpr size_t kTrigDatVector = 0x13a2;
inline constexpr int kTableLevelCount = 15;

// One level's spawn tables, copied out of the ROM. The spawn
// list runs to its pal/typ == 0xFF/0xFF terminator; the data
// list is parsed for the same count. detectTab holds the
// first detectBytes bytes of the attribute table (callers
// size it from the level's block sets: index max is the
// largest block byte offset >> 3).
struct SpawnTables {
  std::vector<uint8_t> detectTab;
  std::vector<TriggerDef> defs;
  std::vector<TriggerDat> dats;
};
SpawnTables LoadSpawnTables(const RomImage& rom, int level,
                            size_t detectBytes);

}  // namespace openstallone
