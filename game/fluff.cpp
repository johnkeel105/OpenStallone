// OpenStallone — front-end "fluff" screens (FLUFF.S).
//
// The boot/title/options/continue/credits flow and the
// inter-level story screens (fluff 0-8). All of the screen-flow
// and state logic is ported here; the VDP mechanics the original
// does with raw register pokes and DMA are render/data-layer
// hooks (see enemies.h): FluffWriteCell is the final name-word
// store on a plane, FluffUploadAsset does the SWD-decompress +
// DMA tile uploads, and the text strings / picture blocks /
// palettes are data the loader supplies by id (they live in
// FLUFF.S and the ROM — see NOTES.md for addresses).
//
// The `move #$2700,sr` / `move #$2300,sr` interrupt masks and
// the VDP register writes (reg7/reg11/reg15/reg16/reg17/reg18)
// are absorbed by the shell/Sarah 2D and are not modelled.
//
// This file ships as game/fluff.cpp.

#include "game/enemies.h"
#include "game/level_groups.h"

#include <cstdint>
#include <vector>

namespace openstallone {

namespace {

// Name-word palette bases (CLIFHANG.S:3003-3005). File-local,
// as in frame.cpp.
constexpr int kCp1 = 0x0000, kCp2 = 0x2000, kCp3 = 0x4000;
// titoffset (FLUFF.S): the title font's tile base.
constexpr int kTitOffset = (9856 / 32) + 0x42;  // 374
// scrl_b_base (CLIFHANG.S:368): plane B VRAM base; frame_scrl
// is kept as a VRAM byte address exactly as in the source.
constexpr int kScrlBBase = 0xE000;
// hz5060 (CLIFHANG.S:62): frames per second, NTSC build.
constexpr int kHz5060 = 60;
// Music ids (CLIFHANG.S:78-84). The `music` macro is just a
// write to music_number; MAIN's vblank dispatch starts it.
constexpr int kTitleM = 0;   // title_m
constexpr int kCreditM = 3;  // credit_m
constexpr int kWinM = 4;     // win_m
constexpr int kFluffM = 6;   // fluff_m
// fade_depth (FLUFF.S): the frame fades' pfader span.
constexpr int kFadeDepth = 4 * 2;  // 8

constexpr int kPlaneA = 0, kPlaneB = 1;  // Sarah 2D Plane order

// conv_tab (FLUFF.S): ASCII -> message-font glyph index.
// 96 entries, $00-$5F. The message streams only ever contain
// printable ASCII in this range (plus the $80/$81 markers).
constexpr uint8_t kConvTab[96] = {
    0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
    0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
    0,  43, 44, 0,  0,  0,  0,  38, 0,  0,  44, 0,  37, 39, 36, 0,
    0,  27, 28, 29, 30, 31, 32, 33, 34, 35, 40, 41, 0,  0,  0,  42,
    0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15,
    16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 0,  0,  0,  0,  0,
};

// pix_x_copy / pix_y_copy are longs in the source; the code
// addresses their two words separately (big-endian: the word
// at +0 is the high half). MAIN's fields pack them as int32.
int16_t PixXCopyLo(const EnemyWorld& w) {
  return static_cast<int16_t>(w.pixXCopy & 0xFFFF);
}
void SetPixXCopyHi(EnemyWorld& w, int16_t v) {
  w.pixXCopy = (w.pixXCopy & 0xFFFF) |
               (static_cast<int32_t>(static_cast<uint16_t>(v)) << 16);
}
void SetPixXCopyLo(EnemyWorld& w, int16_t v) {
  w.pixXCopy = (w.pixXCopy & ~0xFFFF) | static_cast<uint16_t>(v);
}
int16_t PixYCopyHi(const EnemyWorld& w) {
  return static_cast<int16_t>(w.pixYCopy >> 16);
}
void SetPixYCopyHi(EnemyWorld& w, int16_t v) {
  w.pixYCopy = (w.pixYCopy & 0xFFFF) |
               (static_cast<int32_t>(static_cast<uint16_t>(v)) << 16);
}

// lite_fader (MAIN.S:2061): set_blackin with d1=3,
// d2=def_blkwhtin=0 and a1 = the palette to fade in to.
// Written out field by field, as set_blackin (MAIN.S:2099)
// does — it also stores a1 into fade_palette. (MAIN's own
// SetBlackin differs on pfader/faded_flg; see NOTES.md.)
void LiteFader(EnemyWorld& w, const uint16_t* palette) {
  w.fadePalette = palette;
  w.fadeDex = 3;
  w.fadeCnt = 0;
  w.blackinFlg = 0xFF;
  w.whiteinFlg = 0;
  w.fadedFlg = 0;
  w.pfader = 16;
  w.pfaderD = 0;
}

// frame_nxt (FLUFF.S): advance the frame state machine.
void FrameNxt(EnemyWorld& w) {
  w.frameChange = static_cast<uint8_t>(w.frameChange + 1);
  w.frameFlg = 0;
}

}  // namespace

// ----------------------------------------------------------------
// work_scrn_a / work_scrn_b (FLUFF.S): the VRAM byte address of
// cell (row, col) on plane A / B. The port works in cell
// offsets (64-wide planes, per set_fluff_regs' scroll size), so
// the address arithmetic base + row*128 + col*2 becomes
// row*64 + col and the plane is implied by the entry point.
// ----------------------------------------------------------------
int WorkScrnA(EnemyWorld& /*w*/, int row, int col) {
  return row * 64 + col;
}
int WorkScrnB(EnemyWorld& /*w*/, int row, int col) {
  return row * 64 + col;
}

// ----------------------------------------------------------------
// windowblock (FLUFF.S): write a (colsM1+1) x (rowsM1+1) block
// of name words from `data`, each biased by `add`, starting at
// cell offset `cellOff` on `plane`. The source re-aims the VDP
// at (row start + 128 bytes) per row, so rows are exactly 64
// cells apart regardless of the block width.
// ----------------------------------------------------------------
void WindowBlock(EnemyWorld& w, int plane, int cellOff,
                 const uint16_t* data, int colsM1, int rowsM1,
                 uint16_t add) {
  const uint16_t* p = data;
  for (int r = 0; r <= rowsM1; ++r) {
    const int rowOff = cellOff + r * 64;
    for (int c = 0; c <= colsM1; ++c)
      FluffWriteCell(w, plane, rowOff + c,
                     static_cast<uint16_t>(*p++ + add));
  }
}

// ----------------------------------------------------------------
// printer (FLUFF.S): draw a NUL-terminated string on plane A at
// (row, col), converting each byte to a font tile and adding
// nameBase (titoffset + palette base at every call site).
// The mapping, register-faithful:
//   ' '     -> name word 0, written WITHOUT the base add
//   'A'-'Z' -> 0-25
//   '0'-'9' -> 28-37
//   '+' -> 38, '*' -> 27, '.' -> 26, ',' -> 39
//   anything else passes through as its raw byte value + base
// (Compares are the source's signed byte compares; the text is
// ASCII, where signed and unsigned agree.)
// ----------------------------------------------------------------
void Printer(EnemyWorld& w, int row, int col, uint16_t nameBase,
             const char* text) {
  int cell = WorkScrnA(w, row, col);
  for (const uint8_t* p = reinterpret_cast<const uint8_t*>(text);
       *p != 0; ++p) {
    int d3 = *p;
    if (d3 == ' ') {
      FluffWriteCell(w, kPlaneA, cell++, 0);  // .spc -> .p2
      continue;
    }
    if (d3 >= 'A' && d3 <= 'Z')
      d3 -= 'A';
    else if (d3 >= '0' && d3 <= '9')
      d3 = d3 - '0' + 28;
    else if (d3 == '+')
      d3 = 38;  // copyright sign
    else if (d3 == '*')
      d3 = 27;  // trademark sign
    else if (d3 == '.')
      d3 = 26;
    else if (d3 == ',')
      d3 = 39;
    // else: raw byte, as the source's fall-through to .p.
    FluffWriteCell(w, kPlaneA, cell++,
                   static_cast<uint16_t>(nameBase + d3));
  }
}

// ----------------------------------------------------------------
// set_fluff_regs (FLUFF.S): front-end display setup. The VDP
// register writes (no window plane, 64x32 scroll size, full
// scroll) are absorbed by the shell/Sarah 2D; the RAM state and
// the clears are the logic.
// ----------------------------------------------------------------
void SetFluffRegs(EnemyWorld& w) {
  w.fluffFlag = 0xFF;
  w.fullScroll = 0xFF;
  w.pixXCopy = static_cast<int32_t>(0xFFFCFFFC);
  w.pixYCopy = 0;
  ClrScrlA(w);
  ClrScrlB(w);
  WipeObs(w);
  ClrObs(w);
  WipeSprts(w);
}

// ----------------------------------------------------------------
// dosegalogo (FLUFF.S): upload the Sega logo tiles, stamp the
// 12x4 logo block, fade in, then cycle palette colours 2..12
// through SEGALOGO_CYCLE (two frames per step, offsets $28
// down to 0), hold, fade out.
// ----------------------------------------------------------------
// Front-end hold that Start (Enter) can cut short, unlike
// frame_delay2 whose holds ignore Start. Used for the
// logo/legal loading screens so Enter skips them.
void SkippableDelay(EnemyWorld& w, int frames) {
  for (int f = 0; f <= frames; ++f) {  // dbra: frames+1 waits
    WaitFrame(w);
    if ((w.dJoy1 & (1 << kJoyStart)) != 0) return;
  }
}

void DoSegaLogo(EnemyWorld& w) {
  FluffUploadAsset(w, kFluffAssetSegaChr);
  WindowBlock(w, kPlaneA, WorkScrnA(w, 12, 10),
              FluffBlockData(w, kFluffDataSegaLogoDat), 11, 3, 0);
  SetPixXCopyHi(w, -2);  // move.w #$fffe,pix_x_copy
  w.service = 0xFF;
  LiteFader(w, FluffPaletteData(w, kFluffPalSegaLogo));
  WaitFade(w);

  const uint16_t* cycle = FluffBlockData(w, kFluffDataSegaCycle);
  for (int d7 = 0x28; d7 >= 0; d7 -= 2) {
    WaitFrame(w);
    if ((w.dJoy1 & (1 << kJoyStart)) != 0) break;
    WaitFrame(w);
    // pal1+4: colours 2..12 of the live palette.
    FluffWritePalette(w, 2, cycle + d7 / 2, 11);
  }

  SkippableDelay(w, 5 * kHz5060);
  DarkFader(w);
  WaitFade(w);
}

// ----------------------------------------------------------------
// dosonylogo (FLUFF.S): same shape as the Sega logo (28x24
// block at row 2, col 2) but with no palette cycle.
// ----------------------------------------------------------------
void DoSonyLogo(EnemyWorld& w) {
  FluffUploadAsset(w, kFluffAssetSonyChr);
  WindowBlock(w, kPlaneA, WorkScrnA(w, 2, 2),
              FluffBlockData(w, kFluffDataSonyLogoO), 27, 23, 0);
  SetPixXCopyHi(w, -2);  // move.w #$fffe,pix_x_copy
  w.service = 0xFF;
  LiteFader(w, FluffPaletteData(w, kFluffPalSonyLogo));
  WaitFade(w);

  SkippableDelay(w, 5 * kHz5060);
  DarkFader(w);
  WaitFade(w);
}

// ----------------------------------------------------------------
// dotitleab (FLUFF.S): draw the title art — picture A (32x29)
// on plane B at (0,0) with its tiles at VRAM 0, picture B
// (27x6) on plane A at row 7, col 3 with its tiles at 9856
// (name words biased by 9856/32).
// ----------------------------------------------------------------
void DoTitleAb(EnemyWorld& w) {
  FluffUploadAsset(w, kFluffAssetTitleAChr);
  WindowBlock(w, kPlaneB, WorkScrnB(w, 0, 0),
              FluffBlockData(w, kFluffDataTitleAO), 31, 28, 0);
  FluffUploadAsset(w, kFluffAssetTitleBChr);
  WindowBlock(w, kPlaneA, WorkScrnA(w, 7, 3),
              FluffBlockData(w, kFluffDataTitleBO), 26, 5,
              9856 / 32);
}

// ----------------------------------------------------------------
// prnt_legal (FLUFF.S): the legal text block. Rows/cols are
// printer's (d1=row, d2=col); the source mutates them between
// lines — unrolled here with the same values. All lines use
// titoffset+cp2.
// ----------------------------------------------------------------
void PrntLegal(EnemyWorld& w) {
  const uint16_t base = static_cast<uint16_t>(kTitOffset + kCp2);
  Printer(w, 14, 3, base, FluffText(w, kTxtLegal1));
  Printer(w, 15, 3, base, FluffText(w, kTxtLegal2));
  Printer(w, 16, 3, base, FluffText(w, kTxtLegal3));
  Printer(w, 17, 3, base, FluffText(w, kTxtLegal4));
  Printer(w, 19, 3, base, FluffText(w, kTxtSegaLegal1));
  Printer(w, 20, 3, base, FluffText(w, kTxtSegaLegal2));
  Printer(w, 22, 2, base, FluffText(w, kTxtLegalInfo0));
  Printer(w, 23, 2, base, FluffText(w, kTxtLegalInfo1));
  Printer(w, 24, 2, base, FluffText(w, kTxtLegalInfo2));
  Printer(w, 25, 2, base, FluffText(w, kTxtLegalInfo3));
  Printer(w, 26, 2, base, FluffText(w, kTxtLegalInfo4));
}

// ----------------------------------------------------------------
// dolegals (FLUFF.S): fill plane B rows 16-29 (left half) with
// name word 1 under doing_big_dma, print the legal text, fade
// in, hold for 5 seconds (frame_delay2: Start does NOT skip),
// fade out.
// ----------------------------------------------------------------
void DoLegals(EnemyWorld& w) {
  w.doingBigDma = 0xFF;
  for (int r = 0; r <= 13; ++r)
    for (int c = 0; c <= 31; ++c)
      FluffWriteCell(w, kPlaneB, (16 + r) * 64 + c, 1);
  w.doingBigDma = 0;

  PrntLegal(w);

  w.service = 0xFF;
  LiteFader(w, FluffPaletteData(w, kFluffPalLegal));
  WaitFade(w);

  SkippableDelay(w, 5 * kHz5060);
  DarkFader(w);
  WaitFade(w);
}

// ----------------------------------------------------------------
// prnt_start / prnt_opts (FLUFF.S): the two title menu lines
// (rows 14 and 16, col 9). The selected line gets palette
// cp3, the other cp2 — note prnt_start tests tit_select the
// opposite way to prnt_opts, which is what makes the palettes
// complementary. prnt_opts shows the lives count for the
// difficulty (0 -> 3, 1 -> 5, 2 -> 7). The sound_test build's
// SOUND line + hex_print_b readout is assembled out of the
// shipped configuration (sound_test equ 0) and is not ported.
// ----------------------------------------------------------------
// Menu rows (Tyler, 2026-12-04): wide mode centers
// each menu line in the view; classic keeps the
// original left-aligned block at column 9.
void MenuPrinter(EnemyWorld& w, int row, uint16_t base,
                 const char* str) {
  if (!w.widescreenOpt) {
    // Clear the full row first (sweep D11): after a
    // wide-to-classic toggle, wide-centered glyphs
    // left of column 9 otherwise persist.
    Printer(w, row, 0, static_cast<uint16_t>(kTitOffset + kCp2),
            "                                ");
    Printer(w, row, 9, base, str);
    return;
  }
  Printer(w, row, 0, static_cast<uint16_t>(kTitOffset + kCp2),
          "                                ");
  int len = 0;
  while (str[len]) ++len;
  int lo = 0;
  while (lo < len && str[lo] == ' ') ++lo;
  int hi = len;
  while (hi > lo && str[hi - 1] == ' ') --hi;
  char buf[40];
  int n = 0;
  for (int k = lo; k < hi && n < 39; ++k) buf[n++] = str[k];
  buf[n] = '\0';
  Printer(w, row, (32 - n) / 2, base, buf);
}

void PrntStart(EnemyWorld& w) {
  const uint16_t base = static_cast<uint16_t>(
      kTitOffset + (w.titSelect == 0 ? kCp3 : kCp2));
  MenuPrinter(w, 14, base, FluffText(w, kTxtStartGame));
}

// ----------------------------------------------------------------
// Port options page (no original counterpart): the title
// menu's second line opens this page instead of cycling the
// lives count in place. It is drawn with the same printer,
// tile font and highlight palettes as the title lines, so it
// reads as part of the original menu. Rows: DIFFICULTY
// (NORMAL/EASY/STORY — Gabe's health 56/112/168 on top of
// the original difficulty byte's lives 3/5/7 and continues
// 5/3/1), SOUND (port setting),
// BACK. Up/down move, left/right change, Start on BACK (or
// B anywhere) returns to the title lines.
// ----------------------------------------------------------------
void PrntLevelSelectLine(EnemyWorld& w) {
  const uint16_t base = static_cast<uint16_t>(
      kTitOffset + (w.titSelect == 1 ? kCp3 : kCp2));
  MenuPrinter(w, 16, base, "  LEVEL SELECT");
}

void PrntOptionsLine(EnemyWorld& w) {
  const uint16_t base = static_cast<uint16_t>(
      kTitOffset + (w.titSelect == 2 ? kCp3 : kCp2));
  MenuPrinter(w, 18, base, "  OPTIONS");
}

void PrntExitLine(EnemyWorld& w) {
  const uint16_t base = static_cast<uint16_t>(
      kTitOffset + (w.titSelect == 3 ? kCp3 : kCp2));
  MenuPrinter(w, 20, base, "  EXIT");
}

void ClearMenuRow(EnemyWorld& w, int row) {
  if (w.widescreenOpt) {
    Printer(w, row, 0, static_cast<uint16_t>(kTitOffset + kCp2),
            "                                ");
    return;
  }
  Printer(w, row, 9, static_cast<uint16_t>(kTitOffset + kCp2),
          "                    ");
}

void PrntOptionsPage(EnemyWorld& w, int optSelect, int optPage) {
  auto base = [&](int row) {
    return static_cast<uint16_t>(kTitOffset +
                                 (optSelect == row ? kCp3 : kCp2));
  };
  if (optPage == 1) {
    MenuPrinter(w, 14, base(0),
            w.fullscreenOpt ? "   FULLSCREEN ON    "
                            : "   FULLSCREEN OFF   ");
    MenuPrinter(w, 16, base(1),
            w.skipLogosOpt ? "   LOGOS SKIP       "
                           : "   LOGOS SHOW       ");
    MenuPrinter(w, 18, base(2),
            w.shadowBlendOpt ? "ENHANCED SHADOWS ON "
                             : "ENHANCED SHADOWS OFF");
    MenuPrinter(w, 20, base(3),
            w.cinemaDialogOpt ? "   CINEMA DIALOG ON "
                              : "   CINEMA DIALOG OFF");
    MenuPrinter(w, 22, base(4), "   BACK             ");
    return;
  }
  // Padded to the row width: Printer writes only the
  // string's length, so a shorter value would leave the
  // previous value's tail behind. Full label words
  // (Tyler, 2026-12-04); the title font has no colon or
  // dash glyph, so labels carry no punctuation.
  const char* diff = w.difficulty == 0   ? "   DIFFICULTY NORMAL"
                     : w.difficulty == 1 ? "   DIFFICULTY EASY  "
                                         : "   DIFFICULTY STORY ";
  MenuPrinter(w, 14, base(0), diff);
  MenuPrinter(w, 16, base(1),
          w.soundOn ? "   SOUND ON         " : "   SOUND OFF        ");
  MenuPrinter(w, 18, base(2),
          w.widescreenOpt ? "   WIDESCREEN ON    "
                          : "   WIDESCREEN OFF   ");
  MenuPrinter(w, 20, base(3), "   MORE             ");
}

void ClearOptionsPage(EnemyWorld& w) {
  ClearMenuRow(w, 14);
  ClearMenuRow(w, 16);
  ClearMenuRow(w, 18);
  ClearMenuRow(w, 20);
  ClearMenuRow(w, 22);
}

// Port level-select page (no original counterpart): LEVEL
// cycles the seven main levels (Tyler, 2026-12-04: main
// levels only, not the internal segments), Start on LEVEL
// begins at that main level's first segment, BACK returns.
// Same printer and palettes.
void PrntLevelSelectPage(EnemyWorld& w, int sel, int mainLevel) {
  auto base = [&](int row) {
    return static_cast<uint16_t>(kTitOffset +
                                 (sel == row ? kCp3 : kCp2));
  };
  char buf[24];
  // Manual digits: Printer maps '0'-'9' to the font digits.
  buf[0] = ' ';
  buf[1] = ' ';
  buf[2] = ' ';
  const char* word = "LEVEL ";
  int p = 3;
  while (*word) buf[p++] = *word++;
  buf[p++] = static_cast<char>('0' + mainLevel + 1);
  buf[p++] = ' ';
  buf[p++] = ' ';
  buf[p] = '\0';
  MenuPrinter(w, 14, base(0), buf);
  MenuPrinter(w, 16, base(1), "   BACK");
  char name[24];
  name[0] = ' ';
  name[1] = ' ';
  name[2] = ' ';
  const char* shortName = kMainLevelShort[mainLevel];
  int q = 3;
  while (*shortName && q < 19) name[q++] = *shortName++;
  while (q < 19) name[q++] = ' ';  // clear any stale tail
  name[q] = '\0';
  MenuPrinter(w, 18, static_cast<uint16_t>(kTitOffset + kCp2), name);
}

// ----------------------------------------------------------------
// intro + titles (FLUFF.S): the boot front-end. With logos
// enabled (logos_yn, and skip_logos clear) the Sega and Sony
// logos run, the title art is drawn and the legals shown —
// then tit1 clears and draws the title art AGAIN before the
// menu. That double draw is the source's flow, kept.
//
// The menu loop: Start on the START GAME line begins the
// game; Start on the LIVES line is ignored (the source loops
// back). Up/down toggle the selection; left/right (only with
// the LIVES line selected) cycle difficulty 0-2 with wrap.
// Any direction press resets the attract timer; 10 seconds
// of no input starts the demo (demo_lev/demo_vec are indexed
// by demo_dex, which MAIN's demo playback advances).
// ----------------------------------------------------------------
TitleExit Intro(EnemyWorld& w) {
  SetFluffRegs(w);
  if (w.skipLogos == 0 && !w.skipLogosOpt) {
    DoSegaLogo(w);
    DoSonyLogo(w);
    ClrScrlA(w);
    ClrScrlB(w);
    DoTitleAb(w);
    DoLegals(w);
  }
  // tit1:
  ClrScrlA(w);
  ClrScrlB(w);
  // Port presentation fix (Tyler, 2026-12-04): the shipped
  // -4/-4 front-end scroll shifts the 32-cell title art
  // left and leaves a black strip at the right edge; the
  // title sits at scroll 0 so the art fills the width.
  w.pixXCopy = 0;
  DoTitleAb(w);

  // titles:
  w.musicNumber = kTitleM;  // music title_m
  w.titSelect = 0;
  PrntStart(w);
  PrntLevelSelectLine(w);
  PrntOptionsLine(w);

  w.cycNum = 3;
  w.service = 0xFF;
  LiteFader(w, FluffPaletteData(w, kFluffPalTitleAb));
  WaitFade(w);

  w.segasonyFlg = 0;
  w.skipLogos = 0;
  w.joy1 = 0;  // clr.b joy1: the pad-bits byte
  w.dJoy1 = 0;
  w.demoMode = false;

  w.demoTimeout = w.forceDemo ? 1 : 10 * kHz5060;
  bool inOptions = false;
  int optSelect = 0;
  int optPage = 0;
  bool inLevelSelect = false;
  int levSel = 0;     // 0 = LEVEL, 1 = BACK
  int levChoice = 0;  // main level 0-6
  for (;;) {
    WaitFrame(w);
    if (inOptions) {
      PrntOptionsPage(w, optSelect, optPage);
    } else if (inLevelSelect) {
      PrntLevelSelectPage(w, levSel, levChoice);
    } else {
      PrntStart(w);
      PrntLevelSelectLine(w);
      PrntOptionsLine(w);
      PrntExitLine(w);
    }

    if ((w.dJoy1 & (1 << kJoyStart)) != 0) {  // .start
      if (inOptions) {
        if (optPage == 0 && optSelect == 3) {  // MORE
          optPage = 1;
          optSelect = 0;
          w.demoTimeout = 10 * kHz5060;
        } else if (optPage == 1 && optSelect == 4) {  // BACK
          inOptions = false;
          optPage = 0;
          ClearOptionsPage(w);
          w.demoTimeout = 10 * kHz5060;
        }
        continue;
      }
      if (inLevelSelect) {
        if (levSel == 1) {  // BACK
          inLevelSelect = false;
          ClearOptionsPage(w);
          w.demoTimeout = 10 * kHz5060;
          continue;
        }
        w.cheatLevnum = static_cast<int16_t>(kMainLevelStart[levChoice]);
        SetLives(w);
        DarkFader(w);
        WaitFade(w);
        w.fluffFlag = 0;
        return TitleExit::Start;
      }
      if (w.titSelect == 0) {
        w.cheatLevnum = 0;
        SetLives(w);
        DarkFader(w);
        WaitFade(w);
        w.fluffFlag = 0;
        return TitleExit::Start;
      }
      if (w.titSelect == 1) {
        inLevelSelect = true;
        levSel = 0;
        ClearOptionsPage(w);
        w.demoTimeout = 10 * kHz5060;
        continue;
      }
      if (w.titSelect == 3) {  // EXIT (Tyler, 2026-12-05)
        return TitleExit::Quit;
      }
      // Start on the OPTIONS line: open the options page.
      inOptions = true;
      optSelect = 0;
      ClearOptionsPage(w);
      w.demoTimeout = 10 * kHz5060;
      continue;
    }

    if (--w.demoTimeout == 0) {  // .demo
      static constexpr int16_t kDemoLev[4] = {0, 1, 2, 10};
      const int dex = w.demoDex & 3;
      w.cheatLevnum = kDemoLev[dex];
      w.demoData = DemoStream(w, dex);
      w.recordDex = 0;
      w.demoMode = true;
      DarkFader(w);
      WaitFade(w);
      w.fluffFlag = 0;
      return TitleExit::Demo;
    }

    if (inOptions) {
      if ((w.dJoy1 & (1 << kJoyButB)) != 0) {
        if (optPage == 1) {
          optPage = 0;
          optSelect = 2;
        } else {
          inOptions = false;
          ClearOptionsPage(w);
        }
        w.demoTimeout = 10 * kHz5060;
        continue;
      }
      const int optMax = optPage == 1 ? 4 : 3;
      if ((w.dJoy1 & (1 << kJoyUp)) != 0) {
        optSelect = optSelect == 0 ? optMax : optSelect - 1;
        w.demoTimeout = 10 * kHz5060;
        continue;
      }
      if ((w.dJoy1 & (1 << kJoyDown)) != 0) {
        optSelect = optSelect == optMax ? 0 : optSelect + 1;
        w.demoTimeout = 10 * kHz5060;
        continue;
      }
      if (optPage == 0 && optSelect == 0) {
        if ((w.dJoy1 & (1 << kJoyLeft)) != 0) {  // .left
          w.demoTimeout = 10 * kHz5060;
          w.difficulty = w.difficulty == 0
                             ? 2
                             : static_cast<uint8_t>(w.difficulty - 1);
          continue;
        }
        if ((w.dJoy1 & (1 << kJoyRight)) != 0) {  // .right (no timeout reset)
          w.difficulty = w.difficulty == 2
                             ? 0
                             : static_cast<uint8_t>(w.difficulty + 1);
          continue;
        }
      }
      if (optPage == 0 && optSelect == 1 &&
          (w.dJoy1 & ((1 << kJoyLeft) | (1 << kJoyRight))) != 0) {
        w.soundOn = !w.soundOn;
        w.demoTimeout = 10 * kHz5060;
        continue;
      }
      if (optPage == 0 && optSelect == 2 &&
          (w.dJoy1 & ((1 << kJoyLeft) | (1 << kJoyRight))) != 0) {
        w.widescreenOpt = !w.widescreenOpt;
        w.demoTimeout = 10 * kHz5060;
        continue;
      }
      if (optPage == 1 && optSelect == 0 &&
          (w.dJoy1 & ((1 << kJoyLeft) | (1 << kJoyRight))) != 0) {
        w.fullscreenOpt = !w.fullscreenOpt;
        w.demoTimeout = 10 * kHz5060;
        continue;
      }
      if (optPage == 1 && optSelect == 1 &&
          (w.dJoy1 & ((1 << kJoyLeft) | (1 << kJoyRight))) != 0) {
        w.skipLogosOpt = !w.skipLogosOpt;
        w.demoTimeout = 10 * kHz5060;
        continue;
      }
      if (optPage == 1 && optSelect == 2 &&
          (w.dJoy1 & ((1 << kJoyLeft) | (1 << kJoyRight))) != 0) {
        w.shadowBlendOpt = !w.shadowBlendOpt;
        w.demoTimeout = 10 * kHz5060;
        continue;
      }
      if (optPage == 1 && optSelect == 3 &&
          (w.dJoy1 & ((1 << kJoyLeft) | (1 << kJoyRight))) != 0) {
        w.cinemaDialogOpt = !w.cinemaDialogOpt;
        w.demoTimeout = 10 * kHz5060;
        continue;
      }
      continue;
    }

    if (inLevelSelect) {
      if ((w.dJoy1 & (1 << kJoyButB)) != 0) {
        inLevelSelect = false;
        ClearOptionsPage(w);
        w.demoTimeout = 10 * kHz5060;
        continue;
      }
      if ((w.dJoy1 & ((1 << kJoyUp) | (1 << kJoyDown))) != 0) {
        levSel ^= 1;
        w.demoTimeout = 10 * kHz5060;
        continue;
      }
      if (levSel == 0) {
        if ((w.dJoy1 & (1 << kJoyLeft)) != 0) {
          levChoice = levChoice == 0 ? 6 : levChoice - 1;
          w.demoTimeout = 10 * kHz5060;
        }
        else if ((w.dJoy1 & (1 << kJoyRight)) != 0) {
          levChoice = levChoice == 6 ? 0 : levChoice + 1;
          w.demoTimeout = 10 * kHz5060;
        }
      }
      continue;
    }

    // Up/down cycle the four title lines.
    if ((w.dJoy1 & (1 << kJoyUp)) != 0) {
      w.titSelect = static_cast<uint8_t>(w.titSelect == 0
                                             ? 3
                                             : w.titSelect - 1);
      w.demoTimeout = 10 * kHz5060;
    }
    else if ((w.dJoy1 & (1 << kJoyDown)) != 0) {
      w.titSelect = static_cast<uint8_t>(w.titSelect == 3
                                             ? 0
                                             : w.titSelect + 1);
      w.demoTimeout = 10 * kHz5060;
    }
  }
}

// ----------------------------------------------------------------
// cont_prn (FLUFF.S): the continue countdown digit (an ASCII
// byte in cont_num) at row 15, col 20.
// ----------------------------------------------------------------
void ContPrn(EnemyWorld& w) {
  const char buf[2] = {static_cast<char>(w.contNum), '\0'};
  Printer(w, 15, 20, static_cast<uint16_t>(kTitOffset + kCp2),
          buf);
}

// ----------------------------------------------------------------
// continue (FLUFF.S): the continue screen. Each digit step
// waits up to a second in frame_delay; a Start press during
// any wait accepts the continue (tas yes -> true). The count
// runs '9' down to '0' (each printed), and the wait after '0'
// timing out — cont_num reaching '0'-1 — declines (tas no).
// Both exits restore the game registers (set_game_regs).
// ----------------------------------------------------------------
bool Continue(EnemyWorld& w) {
  GemsStopAll(w);
  SetFluffRegs(w);
  ClrScrlA(w);
  ClrScrlB(w);
  DoTitleAb(w);
  Printer(w, 15, 10, static_cast<uint16_t>(kTitOffset + kCp2),
          FluffText(w, kTxtContinue));
  w.contNum = '9';
  ContPrn(w);
  w.musicNumber = kFluffM;  // music fluff_m
  w.service = 0xFF;
  LiteFader(w, FluffPaletteData(w, kFluffPalTitleAb));
  WaitFade(w);

  for (;;) {
    if (FrameDelay(w, 1 * kHz5060)) {  // .fin (bmi = Start)
      DarkFader(w);
      WaitFade(w);
      SetGameRegs(w);
      return true;  // tas yes
    }
    w.contNum = static_cast<uint8_t>(w.contNum - 1);
    if (w.contNum == '0' - 1) {  // .1: timed out
      DarkFader(w);
      WaitFade(w);
      SetGameRegs(w);
      return false;  // tas no
    }
    ContPrn(w);
  }
}

// MAIN slice hook: true = continue chosen (bmi).
bool ContinueScreen(EnemyWorld& w) { return Continue(w); }

// ----------------------------------------------------------------
// credits (FLUFF.S; no CSV row — it is MAIN's CreditsScreen
// hook): the scrolling credits. credit_frac accumulates $60
// per frame; on each carry the plane-Y copy steps, and every
// 8th step prints the next creditstextvect line at
// credit_line (which wraps & $1f). Start exits early; the
// nullptr entry at the end of the vector exits too. The
// source ends with jmp my_restart — MAIN's flow returns
// FullRestart after CreditsScreen, so this just returns.
// ----------------------------------------------------------------
void Credits(EnemyWorld& w) {
  GemsStopAll(w);
  SetFluffRegs(w);
  ClrScrlB(w);
  DoTitleAb(w);
  ClrScrlA(w);
  w.creditDex = 0;
  w.creditFrac = 0;
  w.creditLine = 31;
  w.musicNumber = kCreditM;  // music credit_m
  w.service = 0xFF;
  LiteFader(w, FluffPaletteData(w, kFluffPalTitleAb));
  WaitFade(w);

  for (;;) {
    WaitFrame(w);
    if ((w.dJoy1 & (1 << kJoyStart)) != 0) break;  // .fin

    const uint8_t old = w.creditFrac;
    w.creditFrac = static_cast<uint8_t>(old + 0x60);
    if (old < 0xA0) continue;  // bcc: no carry out
    SetPixYCopyHi(w, static_cast<int16_t>(PixYCopyHi(w) + 1));
    if ((PixYCopyHi(w) & 7) != 0) continue;

    const int dex = w.creditDex;
    w.creditDex = static_cast<uint8_t>(dex + 1);
    const char* text = CreditText(w, dex);
    if (text == nullptr) break;  // .fin
    Printer(w, w.creditLine, 5,
            static_cast<uint16_t>(kTitOffset + kCp2), text);
    w.creditLine = static_cast<uint8_t>((w.creditLine + 1) & 0x1F);
  }

  DarkFader(w);
  WaitFade(w);
}

void CreditsScreen(EnemyWorld& w) { Credits(w); }

// ----------------------------------------------------------------
// frame_print (FLUFF.S): stamp a picture block (first two
// words are the width and height in cells) on plane A at
// (x, y) with name words biased by palBase.
// ----------------------------------------------------------------
void FramePrint(EnemyWorld& w, const uint16_t* data, int x, int y,
                uint16_t palBase) {
  if (data == nullptr) return;
  WindowBlock(w, kPlaneA, WorkScrnA(w, y, x), data + 2, data[0] - 1,
              data[1] - 1, palBase);
}

// frame_print_old (FLUFF.S): re-stamp the previous picture in
// palette cp3 (the faded-out copy).
void FramePrintOld(EnemyWorld& w) {
  FramePrint(w, w.oFramePnt, w.oFrameX, w.oFrameY,
             static_cast<uint16_t>(kCp3));
}

// frame_print_new (FLUFF.S): stamp the current picture in
// palette cp1.
void FramePrintNew(EnemyWorld& w) {
  FramePrint(w, w.framePnt, w.frameX, w.frameY,
             static_cast<uint16_t>(kCp1));
}

// frame_fade_down (FLUFF.S): arm the fade of the frame panel
// to black. The field writes are exactly set_blackout with
// d1=3, d2=fade_depth (MAIN.S:2082).
void FrameFadeDown(EnemyWorld& w) {
  w.frameFlg = 0xFF;
  w.fadeDex = 3;
  w.fadeCnt = 0;
  w.blackoutFlg = 0xFF;
  w.whiteoutFlg = 0;
  w.fadedFlg = 0;
  w.pfader = 0;
  w.pfaderD = kFadeDepth;
  WaitFade(w);
}

// frame_palette (FLUFF.S): copy the fader's live palette
// (pal1) to pal3 — the render layer owns both; the copy is a
// hook. (The state machine's frame_nxt is the caller's.)
void FramePalette(EnemyWorld& w) { CopyPal1ToPal3(w); }

// frame_fade_up (FLUFF.S): fade the (new) frame panel back
// in. Like set_blackin with the frame palette, but pfader is
// armed at fade_depth, not lite_fader's 16 — written out as
// the source writes it.
void FrameFadeUp(EnemyWorld& w) {
  w.frameFlg = 0xFF;
  w.fadeDex = 3;
  w.fadePalette = w.framePal;
  w.fadeCnt = 0;
  w.blackinFlg = 0xFF;
  w.whiteinFlg = 0;
  w.fadedFlg = 0;
  w.pfader = kFadeDepth;
  w.pfaderD = 0;
  WaitFade(w);
}

// frame_reset (FLUFF.S): back to the message-scroll state.
// (Unlike frame_nxt, this does not clear frame_flg.)
void FrameReset(EnemyWorld& w) { w.frameChange = 0; }

// ----------------------------------------------------------------
// message_scroll (FLUFF.S): the story text scroller, state 0
// of the frame machine. Plane B scrolls 2px per frame (the
// low word of pix_x_copy); every 4th frame the next stream
// byte is consumed:
//   byte >= 0: a glyph — converted through conv_tab and
//     written as a two-cell (top/bottom) font stamp at
//     frame_scrl, which advances one cell and wraps at the
//     end of row 23. NOTE: the wrap target is the row start,
//     while the initial frame_scrl is 32 cells into the row.
//   $80: end of text — fade out and exit (returns true).
//   $81: new-picture record — a long (the picture's ROM
//     address, resolved by the data layer) and two words
//     (x, y) follow in the stream. The current picture is
//     saved as the old one, the bottom of plane B is wiped,
//     and the state machine advances (returns false).
// A Start press also fades out and exits (returns true).
// The fluff-8 -> credits fork lives in Fluff, as in the
// source (message_scroll's .fin tail).
// ----------------------------------------------------------------
bool MessageScroll(EnemyWorld& w) {
  for (;;) {
    WaitFrame(w);
    if ((w.dJoy1 & (1 << kJoyStart)) != 0) {  // .fin
      DarkFader(w);
      WaitFade(w);
      return true;
    }

    const int16_t lo = static_cast<int16_t>(PixXCopyLo(w) - 2);
    SetPixXCopyLo(w, lo);
    if ((lo & 7) != 0) continue;

    const uint8_t* a0 = w.frameTxt;
    if (a0 == nullptr) {  // no stream: treat as end of text
      DarkFader(w);
      WaitFade(w);
      return true;
    }
    const int8_t b = static_cast<int8_t>(*a0++);
    if (b >= 0) {  // .ok: a glyph
      w.frameTxt = a0;
      const int glyph = b < 96 ? kConvTab[b] : 0;
      w.frameScrl = static_cast<uint16_t>(w.frameScrl + 2);
      if (w.frameScrl >= kScrlBBase + 23 * 128 + 128)
        w.frameScrl = kScrlBBase + 23 * 128;
      const int cellOff = (w.frameScrl - kScrlBBase) / 2;
      const uint16_t add = 0x8000 + kCp1 + 0x200;
      FluffWriteCell(w, kPlaneB, cellOff,
                     static_cast<uint16_t>(
                         FluffFontTile(w, glyph, false) + add));
      FluffWriteCell(w, kPlaneB, cellOff + 64,
                     static_cast<uint16_t>(
                         FluffFontTile(w, glyph, true) + add));
      continue;
    }
    if (b == static_cast<int8_t>(0x80)) {  // .fin: end of text
      DarkFader(w);
      WaitFade(w);
      return true;
    }
    // $81: new-picture record.
    w.oFramePnt = w.framePnt;
    w.oFrameX = w.frameX;
    w.oFrameY = w.frameY;
    const uint32_t picAddr = (static_cast<uint32_t>(a0[0]) << 24) |
                             (static_cast<uint32_t>(a0[1]) << 16) |
                             (static_cast<uint32_t>(a0[2]) << 8) |
                             static_cast<uint32_t>(a0[3]);
    a0 += 4;
    w.framePnt = FluffPictureData(w, picAddr);
    w.frameX = static_cast<int16_t>((a0[0] << 8) | a0[1]);
    a0 += 2;
    w.frameY = static_cast<int16_t>((a0[0] << 8) | a0[1]);
    a0 += 2;
    w.frameTxt = a0;
    w.frameScrl = static_cast<uint16_t>(w.frameScrl + 2);
    WipeBot(w);
    return false;  // -> frame_nxt
  }
}


// Port (Tyler, 2026-12-04): Cinema Dialog replaces the
// story-screen dialogue with the film's spoken lines
// (uncensored) when the option is on. The mapping table
// is docs/CINEMA-DIALOG.md; narration segments and
// segments with no film counterpart pass through
// unchanged.
struct CinemaLine {
  int fluff;
  int seg;
  const char* text;
};
static const CinemaLine kCinemaLines[] = {
    {0, 2,
     "TRAVERS:  *TUCKER AND WALKER!  WE'RE MISSING THREE "
     "BAGS.*  GABE:  *WHAT'S IN THEM?*  TRAVERS:  *NONE "
     "OF YOUR FUCKING BUSINESS!*  QUALEN:  *SUITS, "
     "SOCKS, 100 MILLION DOLLARS... THE USUAL STUFF.*"},
    {0, 3,
     "TRAVERS:  *I WAS SMART ENOUGH TO BRING A TRACKING "
     "DEVICE.  THE RED DOTS ARE THE THREE CASES.*  "
     "QUALEN:  *YOU RECOGNIZE THESE LOCATIONS?  LET ME "
     "JAR YOUR MEMORY.*  TRAVERS:  *GET OFF MY BACK, "
     "QUALEN.*  QUALEN:  *OFF?  I HAVEN'T EVEN GOT ON "
     "IT YET.*"},
    {0, 4,
     "QUALEN:  *YOU, STAY.  YOU!  FETCH.  FETCH!*  "
     "HAL:  *FORGET ME.  IF YOU CAN, GET AWAY.*"},
    {2, 1, "HAL:  *THEY'RE GOING TO KILL YOU!  DON'T COME DOWN!*"},
    {4, 0,
     "JESSIE:  *GABE.  WHAT'S HAPPENED?  OH, MY GOD.  "
     "YOU'RE FROZEN.*"},
    {4, 3,
     "GABE:  *THEY GOT HAL.  THE DISTRESS CALL WAS A "
     "FAKE.  BEFORE THEY CRASHED, THEY DUMPED CASES OF "
     "MONEY.  THEY'RE USING HAL TO FIND IT.  WHEN THEY "
     "DO, HE'S DEAD.*"},
    {5, 0,
     "QUALEN:  *WALKER.  YOU RESILIENT BASTARD.  SO "
     "YOU'RE STILL ALIVE.  I WANT THAT MONEY, AND I "
     "WANT IT NOW.*"},
    {5, 1,
     "QUALEN:  *I'VE PICKED UP A PASSENGER YOU MIGHT "
     "BE INTERESTED IN.  IF YOU DON'T, WE'RE GOING TO "
     "FIND OUT IF THIS LITTLE ANGEL OF YOURS CAN FLY.*"},
    {5, 2,
     "JESSIE:  *TAKE HIM TO THE HIGHEST POINT NEAR "
     "BITKER LADDER.  I'LL MEET YOU THERE.*"},
    {6, 0,
     "QUALEN:  *THROW IT UP, OR I'LL KILL HER.*  GABE:  "
     "*YOU DO, AND THE CASH IS GONE.*"},
    {6, 2, "GABE:  *I WANT YOU TO PUT HER DOWN.*"},
    {6, 4,
     "GABE:  *COME ON, QUALEN.  I GOT WHAT YOU WANT.  "
     "COME AND GET IT.*  QUALEN:  *THROW IT IN.*"},
    {6, 5,
     "GABE:  *REMEMBER, SHITHEAD!  KEEP YOUR ARMS AND "
     "LEGS IN THE VEHICLE AT ALL TIMES!*"},
    {7, 0, "GABE:  *IT'S JUST US NOW, YOU PIECE OF SHIT.*"},
    {8, 1,
     "HAL:  *GABE, BUDDY, YOU THINK YOU COULD HAVE PUT "
     "A LITTLE LESS EFFORT IN THAT CLIMB?  I MEAN, I "
     "THOUGHT YOU WERE IN SHAPE.*"},
};

void ApplyCinemaDialog(EnemyWorld& w) {
  if (!w.cinemaDialogOpt || w.frameTxt == nullptr) return;
  static thread_local std::vector<uint8_t> buf;
  buf.clear();
  const uint8_t* p = w.frameTxt;
  int seg = 0;
  for (;;) {
    const char* rep = nullptr;
    for (const CinemaLine& line : kCinemaLines) {
      if (line.fluff == w.fluffNumber && line.seg == seg)
        rep = line.text;
    }
    if (rep != nullptr) {
      while (*rep != '\0') buf.push_back(static_cast<uint8_t>(*rep++));
      const char* pad = "                                 ";
      while (*pad != '\0') buf.push_back(static_cast<uint8_t>(*pad++));
      while (static_cast<int8_t>(*p) >= 0) ++p;  // skip original text
    } else {
      while (static_cast<int8_t>(*p) >= 0) buf.push_back(*p++);
    }
    if (*p == 0x80) {  // end of text
      buf.push_back(*p);
      break;
    }
    // $81 picture record: marker + 8 bytes.
    for (int i = 0; i < 9; ++i) buf.push_back(*p++);
    ++seg;
  }
  w.frameTxt = buf.data();
}

// ----------------------------------------------------------------
// fluff (FLUFF.S): one inter-level story screen. The f_*
// tables (indexed by fluff_number) are data — the loader hook
// fills the frame fields from them; frame_pal is always
// fluff0_pal, whatever the number (the source loads the
// immediate). Fluff 8 is the ending: its music is win_m, and
// when its text ends the flow tail-jumps to the credits
// instead of returning.
//
// The frame machine (frame_loop/frame_jump): one wait_frm
// per dispatch; states 1-6 run instantly and fall into
// frame_nxt, state 6 (frame_reset) just re-arms state 0.
// ----------------------------------------------------------------
void Fluff(EnemyWorld& w) {
  GemsStopAll(w);
  FluffLoadTables(w, w.fluffNumber);
  ApplyCinemaDialog(w);
  w.framePal = FluffPaletteData(w, kFluffPalFluff0);
  w.frameDex = 0;
  w.frameChange = 0;

  // fluff1:
  WaitFade(w);
  SetFluffRegs(w);
  w.pixXCopy = 0x00040004;
  w.cycNum = 0;
  w.service = 0;
  FluffUploadAsset(w, kFluffAssetFrameChr);
  FluffUploadAsset(w, kFluffAssetFontChr);
  w.musicNumber = w.fluffNumber == 8 ? kWinM : kFluffM;
  w.service = 0xFF;

  FramePrint(w, w.framePnt, w.frameX, w.frameY,
             static_cast<uint16_t>(kCp1));
  LiteFader(w, w.framePal);
  WaitFade(w);

  // Wide mode (Tyler, 2026-12-05): the story text
  // enters from the widescreen edge, so the write
  // position starts 9 cells further right (the
  // centered presentation shifts sampling by 72px).
  w.frameScrl = static_cast<uint16_t>(kScrlBBase + 23 * 128 + 64 +
                                      (w.widescreenOpt ? 18 : 0));

  for (;;) {  // frame_loop
    WaitFrame(w);
    switch (w.frameChange) {
      case 0:  // message_scroll
        if (MessageScroll(w)) {
          if (w.fluffNumber == 8) Credits(w);  // beq credits
          return;
        }
        FrameNxt(w);
        break;
      case 1:  // frame_fade_down
        FrameFadeDown(w);
        FrameNxt(w);
        break;
      case 2:  // frame_palette
        FramePalette(w);
        FrameNxt(w);
        break;
      case 3:  // frame_print_old
        FramePrintOld(w);
        FrameNxt(w);
        break;
      case 4:  // frame_print_new
        FramePrintNew(w);
        FrameNxt(w);
        break;
      case 5:  // frame_fade_up
        FrameFadeUp(w);
        FrameNxt(w);
        break;
      case 6:  // frame_reset
        FrameReset(w);
        break;
      default:
        break;  // the source's table has only the 7 entries
    }
  }
}

// MAIN slice hook: the inter-level story screens.
void FluffScreen(EnemyWorld& w, int fluffNumber) {
  w.fluffNumber = static_cast<uint8_t>(fluffNumber);
  Fluff(w);
}

}  // namespace openstallone
