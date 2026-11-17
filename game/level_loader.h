// OpenStallone — level data -> Blast16 wiring.
//
// The formats were read out of the original source (GAME.S
// prnt_scrl_b / set_scrl_b, MAIN.S set_charsetb):
//  - patterns: raw Genesis 4bpp tiles, loaded verbatim;
//  - a plane's map is a grid of 16-bit BLOCK BYTE-OFFSETS
//    (32x16 blocks for a level background);
//  - a block is 4 name-table words in TL TR BL BR order;
//  - palettes are 4 banks of 16 big-endian CRAM words.
//
// This file is the data plumbing only. Where the bytes come
// from (the ROM, via DecompressSwd) is the loader's business;
// keeping the wiring separate means it can be verified against
// known-good unpacked data today.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "src/render/blast16/blast16_renderer.h"

namespace openstallone {

// One plane's worth of unpacked level art.
struct LevelArt {
  std::span<const uint8_t> patterns;  // Genesis 4bpp tiles
  std::span<const uint8_t> blocks;    // 8-byte blocks of name words
  std::span<const uint8_t> map;       // big-endian block offsets
  std::span<const uint8_t> palettes;  // 128 bytes: 4 banks x 16 words
  int mapBlocksWide = 32;
  int mapBlocksHigh = 16;
};

// Builds the level background on plane B and clears plane A to
// a transparent empty tile (the game's own tables are cleared
// the same way - a zeroed nametable would draw tile 0, which is
// solid in these pattern sets).
void BuildLevelBackground(daybreak::render::blast16::Blast16Renderer& renderer,
                          const LevelArt& art);

// Packed-asset locations inside the known US retail ROM.
// These are facts about that dump (the packed files sit in the
// ROM verbatim; the game's pointer vectors - char_b_v, b_blk_v,
// b_map_v in MAIN.S - resolve to the same places). They get
// replaced by live vector reads as the level-load conversion
// proceeds.
struct PackedAsset {
  size_t romOffset;
  size_t packedSize;
  size_t unpackedSize;
};
inline constexpr PackedAsset kLevel1BackgroundPatterns{0x41d8e, 4906, 8128};
inline constexpr PackedAsset kLevel1BackgroundBlocks{0xc0d34, 590, 640};
inline constexpr PackedAsset kLevel1BackgroundMap{0xc0f82, 226, 1024};
// Level 1's background palette bank sits unpacked in the ROM
// here. It is the only bank the background uses: all 320 name
// words in the Level 1 block set select palette 1 (checked
// against the data), so a background render needs this bank
// plus three empty ones. The l11_pal_list vector, despite the
// name, lists the level's SPRITE palettes.
inline constexpr size_t kLevel1PaletteBank1Offset = 0xd1c5c;
inline constexpr int kLevel1BackgroundPaletteBank = 1;

}  // namespace openstallone
