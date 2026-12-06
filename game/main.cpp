// main.cpp — the MAIN.S core: game boot, the frame/phase machine,
// the vblank service, level setup, the pad reader, the sfx queue,
// the palette cyclers and the special background parallax routines.
//
// Clean-room per-function conversion of MAIN.S from the released
// Cliffhanger source package (reference only — no original code or
// data ships). Judgement calls per row are in NOTES.md (this slice).
// Conventions match enemies.cpp/frame.cpp: game state in EnemyWorld,
// the 68k TAS yes/no idiom is a bool return (true = yes/bmi),
// original quirks are preserved and flagged in comments.

#include "enemies.h"

#include <cstdint>

namespace openstallone {
namespace {

// ------------------------------------------------------------------
// Local constants (VDP/panel addresses are the original's RAM/VRAM
// values, kept for the hook contracts; see frame.cpp for the same
// values in the panel/printer code).

constexpr int kPanDbase = 0xD000;    // pan_dbase (CLIFHANG.S:262)
constexpr int kNPanDbase = 0xD040;   // npan_dbase (numbers printer)
constexpr int kPanOff = 0x780;       // pan_off (frame.cpp cites it)
constexpr int kCp3 = 0x4000;         // cp3 palette bank (frame.cpp)
constexpr int kHexBase = (0x10000 - 16 * 32) / 32;  // hex_base = 0x7F0
constexpr int kMaxNrgMain = 56;      // max_nrg (CLIFHANG.S:36)
constexpr int kStartLev = 0;         // start_lev (CLIFHANG.S:40)

// ------------------------------------------------------------------
// Data tables (transcribed from MAIN.S / CLIFHANG.S; see NOTES.md).

// lev_mus (MAIN.S:1236): per-level music numbers.
// action1_m=1, climb_m=2, action2_m=5, cave_m=7, boss_m=8.
constexpr int16_t kLevMus[15] = {
    1, 2, 8,   // 0-2:  action1, climb, boss
    1,         // 3:    action1
    5, 2, 1,   // 4-6:  action2, climb, action1
    5, 2, 1, 7,  // 7-10: action2, climb, action1, cave
    2,         // 11:   climb
    1, 8,      // 12-13: action1, boss
    8,         // 14:   boss
};

// set_dims tables (MAIN.S:1000-1148 area). wide_v/deep_v are stored
// DOUBLED in the source (`dc.w 2*(...)`); these are the stored words.
constexpr int16_t kWideV[15] = {400, 98, 458, 818, 372, 52, 414, 250,
                                36, 216, 636, 56, 108, 34, 34};
constexpr int16_t kDeepV[15] = {32, 128, 168, 32, 32, 128, 32, 32,
                                128, 32, 32, 480, 30, 236, 32};
// llim_v / tlim_v: every entry is `llim 0` / `tlim 0` (CLIFHANG.S:266).
constexpr int16_t kLlimV[15] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
constexpr int16_t kTlimV[15] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
// rlim_v: `rlim X` = ((X-40)*8)-16 (CLIFHANG.S:269), X = the source
// argument (NOT the wide value): {404,98,458,818,372,60,420,256,42,
// 220,640,56,116,42,42}.
constexpr int16_t kRlimV[15] = {2896, 448, 3328, 6208, 2640, 144, 3024,
                                1712, 0, 1424, 4784, 112, 592, 0, 0};
// blim_v: `blim X` = ((X-28)*8)+4 (CLIFHANG.S:272), X = {32,128,164,
// 32,32,128,32,32,128,32,32,480,30,236,32}.
constexpr int16_t kBlimV[15] = {36, 804, 1092, 36, 36, 804, 36, 36,
                                804, 36, 36, 3620, 20, 1668, 36};

// Player start tables (MAIN.S:767-822), one {x, y} per level 0-14.
// plr_xyvec -> ob_xpos/ob_ypos of the player object. Values are
// the pointer-vector targets read from the retail ROM (they
// match the source's pxy/mxy/pxxy entries exactly); an earlier
// transcription had unrelated values here, which put the player
// spawn below the off_bom_dead threshold and killed him on the
// first frame of every game (P-14).
constexpr int16_t kPlrXY[15][2] = {
    {0x00C0, 0x0150}, {0x0140, 0x0448}, {0x00D8, 0x0150},
    {0x00C0, 0x0168}, {0x00C0, 0x0140}, {0x0170, 0x0448},
    {0x00C0, 0x0148}, {0x00B0, 0x0160}, {0x0100, 0x0468},
    {0x00E0, 0x0170}, {0x1408, 0x0170}, {0x01D0, 0x0F40},
    {0x00E8, 0x0118}, {0x0100, 0x0128}, {0x00A0, 0x0148},
};
// map_xyvec -> map_x_p / map_y_p.
constexpr int16_t kMapXY[15][2] = {
    {0x0000, 0x0028}, {0x0030, 0x0324}, {0x0000, 0x0028},
    {0x0000, 0x0028}, {0x0000, 0x0028}, {0x0050, 0x0324},
    {0x0000, 0x0028}, {0x0000, 0x0028}, {0x0000, 0x0324},
    {0x0000, 0x0028}, {0x12B0, 0x0028}, {0x0070, 0x0E24},
    {0x0000, 0x0028}, {0x0000, 0x0000}, {0x0000, 0x0028},
};
// pix_xyvec -> pix_x / pix_y. QUIRK (faithful): the level 4.4
// entry (index 10) points at pxxy43 a second time; the pxxy44
// data exists in the source but is never referenced. The x
// values are the wrapped 14-bit scroll space (0x3FF0 = -16).
constexpr int16_t kPixXY[15][2] = {
    {0x3FF0, 0x0040}, {0x3FC0, 0x033C}, {0x3FF0, 0x0040},
    {0x3FF0, 0x0040}, {0x3FF0, 0x0040}, {0x3FA0, 0x033C},
    {0x3FF0, 0x0040}, {0x3FF0, 0x0040}, {0x3FF0, 0x033C},
    {0x3FF0, 0x0040}, {0x3FF0, 0x0040}, {0x3F80, 0x063C},
    {0x3FF0, 0x0040}, {0x3FF0, 0x0018}, {0x3FF0, 0x0040},
};

// Joxtab (MAIN.S:1637): correction table for the raw direction
// nibble — impossible combos collapse (up+down -> up, etc.).
constexpr uint8_t kJoxtab[16] = {0, 1, 2, 1, 4, 5, 6, 6,
                                 8, 9, 10, 10, 8, 9, 10, 10};

// Palette cycling (col_cycle tables, MAIN.S:3237-3270). Index 0 is the
// "off" entry (cyc_pal[0] = -1 in the source).
constexpr int8_t kCycPalBank[4] = {-1, 0, 0, 2};  // pal1, pal1, pal3
constexpr int8_t kCyc1st[4] = {-1, 13, 14, 1};
constexpr int8_t kCyc2nd[4] = {-1, 15, 15, 13};
constexpr int8_t kCycDir[4] = {-1, 0, 0, 0};  // all shipped cycles run backward
constexpr int8_t kCycDela[4] = {-1, 5, 9, 2};

// Character colour animation (col_anim tables, MAIN.S:3360-3373).
constexpr int16_t kCanSeq1[5] = {0, 1, 2, 3, -1};  // can1
constexpr int16_t kCanSeq2[2] = {4, -1};           // can2
constexpr int8_t kCanPalBank[5] = {2, 2, 3, 3, 3};  // pal3, pal3, pal4 x3
constexpr int8_t kCanCol[5] = {10, 11, 10, 11, 7};
constexpr int8_t kCanCnt[5] = {4, 4, 4, 4, 4};
constexpr int8_t kCanOff[5] = {0, 10, 0, 10, 20};  // word-table byte offsets
constexpr int16_t kCanTab[15] = {3, 4, 5, 4, -1,
                                 0x14, 0x15, 0x16, 0x15, -1,
                                 0x30, 0x40, 0x50, 0x40, -1};

// anim_chars channel sets (MAIN.S:3170+). can_num never enables
// these in the shipped build, but the data/routine are ported whole.
constexpr int16_t kCan31Dst[6] = {148, 149, 150, 151, 200, 172};
constexpr int16_t kCan31S0[5] = {38, 42, 46, 50, -1};
constexpr int16_t kCan31S1[5] = {39, 43, 47, 51, -1};
constexpr int16_t kCan31S2[5] = {40, 44, 48, 52, -1};
constexpr int16_t kCan31S3[5] = {41, 45, 49, 53, -1};
constexpr int16_t kCan31S4[5] = {66, 67, 68, 69, -1};
constexpr int16_t kCan31S5[5] = {70, 71, 72, 73, -1};
constexpr const int16_t* kCan31Seq[6] = {kCan31S0, kCan31S1, kCan31S2,
                                         kCan31S3, kCan31S4, kCan31S5};
constexpr int8_t kCan31Del[6] = {3, 3, 3, 3, 3, 3};

constexpr int16_t kCan32Dst[18] = {545, 546, 443, 480, 533, 534, 570,
                                   571, 535, 572, 603, 536, 517, 555,
                                   516, 554, 573, 604};
constexpr int16_t kCan32S0[4] = {542, 543, -1, 0};
constexpr int16_t kCan32S1[4] = {544, 545, -1, 0};
constexpr int16_t kCan32S2[3] = {440, -1, 0};
constexpr int16_t kCan32S3[3] = {476, -1, 0};
constexpr int16_t kCan32S4[4] = {531, 532, -1, 0};
constexpr int16_t kCan32S5[3] = {533, -1, 0};
constexpr int16_t kCan32S6[3] = {568, -1, 0};
constexpr int16_t kCan32S7[3] = {569, -1, 0};
constexpr int16_t kCan32S8[3] = {534, -1, 0};
constexpr int16_t kCan32S9[3] = {570, -1, 0};
constexpr int16_t kCan32S10[3] = {601, -1, 0};
constexpr int16_t kCan32S11[3] = {535, -1, 0};
constexpr int16_t kCan32S12[3] = {514, -1, 0};
constexpr int16_t kCan32S13[3] = {552, -1, 0};
constexpr int16_t kCan32S14[3] = {513, -1, 0};
constexpr int16_t kCan32S15[3] = {551, -1, 0};
constexpr int16_t kCan32S16[3] = {571, -1, 0};
constexpr int16_t kCan32S17[3] = {602, -1, 0};
constexpr const int16_t* kCan32Seq[18] = {
    kCan32S0, kCan32S1, kCan32S2, kCan32S3, kCan32S4, kCan32S5,
    kCan32S6, kCan32S7, kCan32S8, kCan32S9, kCan32S10, kCan32S11,
    kCan32S12, kCan32S13, kCan32S14, kCan32S15, kCan32S16, kCan32S17};
constexpr int8_t kCan32Del[18] = {3, 3, 3, 3, 3, 3, 3, 3, 3,
                                  3, 3, 3, 3, 3, 3, 3, 3, 3};

constexpr int16_t kCan41Dst[16] = {50, 51, 86, 87, 52, 53, 88, 89,
                                   54, 55, 90, 91, 56, 57, 92, 93};
constexpr int16_t kCan41S0[4] = {48, 49, 50, -1};
constexpr int16_t kCan41S1[4] = {51, 52, 53, -1};
constexpr int16_t kCan41S2[4] = {84, 85, 86, -1};
constexpr int16_t kCan41S3[4] = {87, 88, 89, -1};
constexpr int16_t kCan41S4[4] = {48, 49, 50, -1};
constexpr int16_t kCan41S5[4] = {51, 52, 53, -1};
constexpr int16_t kCan41S6[4] = {84, 85, 86, -1};
constexpr int16_t kCan41S7[4] = {87, 88, 89, -1};
constexpr int16_t kCan41S8[4] = {48, 49, 50, -1};
constexpr int16_t kCan41S9[4] = {51, 52, 53, -1};
constexpr int16_t kCan41S10[4] = {84, 85, 86, -1};
constexpr int16_t kCan41S11[4] = {87, 88, 89, -1};
constexpr int16_t kCan41S12[4] = {48, 49, 50, -1};
constexpr int16_t kCan41S13[4] = {51, 52, 53, -1};
constexpr int16_t kCan41S14[4] = {84, 85, 86, -1};
constexpr int16_t kCan41S15[4] = {87, 88, 89, -1};
constexpr const int16_t* kCan41Seq[16] = {
    kCan41S0, kCan41S1, kCan41S2, kCan41S3, kCan41S4, kCan41S5,
    kCan41S6, kCan41S7, kCan41S8, kCan41S9, kCan41S10, kCan41S11,
    kCan41S12, kCan41S13, kCan41S14, kCan41S15};
constexpr int8_t kCan41Del[16] = {7, 7, 7, 7, 7, 7, 7, 7,
                                  7, 7, 7, 7, 7, 7, 7, 7};

struct AnimSet {
  const int16_t* dests;         // can*_dst: upload tile per channel
  const int16_t* const* seqs;   // can*_seq: -1-terminated tile lists
  const int8_t* delays;         // can*_del
  int channels;
};
// Indexed by char_an_num: 0/1 = none (can0/can1 are -1 in the source).
constexpr AnimSet kAnimSets[5] = {
    {nullptr, nullptr, nullptr, 0},
    {nullptr, nullptr, nullptr, 0},
    {kCan31Dst, kCan31Seq, kCan31Del, 6},
    {kCan32Dst, kCan32Seq, kCan32Del, 18},
    {kCan41Dst, kCan41Seq, kCan41Del, 16},
};

}  // namespace

// ==================================================================
// Boot (maincode, MAIN.S:17; begin, MAIN.S:48)

// maincode's game-state defaults: pad button bit numbers and the
// difficulty. The VDP register setup around them is absorbed by the
// shell/Sarah 2D.
void BootDefaults(EnemyWorld& w) {
  w.buttonA = 6;  // but_a
  w.buttonB = 4;  // but_b
  w.buttonC = 5;  // but_c
  w.difficulty = 2;  // port default: Story (Tyler, 2026-12-04)
  // skipper (MAIN.S:36-46) + begin (MAIN.S:48-55): the
  // music dispatch starts gated off (segasony_flg raised)
  // so the logos stay silent; the title routine clears
  // the gate after its fade-in, and only then does the
  // title music dispatch (FLUFF.S:40).
  w.sfxNumber1 = -1;
  w.sfxNumber2 = -1;
  w.sfxNumber3 = -1;
  w.musicNumber = 0;
  w.lastMusic = -1;
  w.service = 0;
  w.segasonyFlg = 0xFF;
}

// The game-start sequence (begin's .d1 block, MAIN.S:107-141): full
// state reset, first player, first level, panel up, fade in. The
// logo/intro/fluff screens that precede it are the shell's; in demo
// mode the button config is saved and forced to the defaults first
// (MAIN.S:98-105), exactly as the original does before the demo runs.
void StartGame(EnemyWorld& w) {
  // The demo path never re-runs skipper/begin: the title song
  // keeps playing and the music state is left alone.
  if (!w.demoMode) {
  // skipper state (MAIN.S:36-46).
  w.sfxNumber1 = -1;
  w.sfxNumber2 = -1;
  w.sfxNumber3 = -1;
  w.musicNumber = 0;
  w.lastMusic = -1;
  w.service = 0;
  w.yesFlag = 0xFF;  // yes/no: the TAS flag bytes (CLIFHANG.S:38)
  w.noFlag = 0;
  // begin (MAIN.S:48-55) raises segasony_flg for the logo/intro,
  // but the title routine clears it again (FLUFF.S:40) before
  // Start is accepted — StartGame runs after the intro, so the
  // flag is down here and the fluff screens' music dispatch
  // (gated on it in v_blank) is live.
  w.segasonyFlg = 0;
  GemsStopAll(w);
  }
  if (w.demoMode) {
    w.sButtonA = w.buttonA;
    w.sButtonB = w.buttonB;
    w.sButtonC = w.buttonC;
    w.buttonA = 6;
    w.buttonB = 4;
    w.buttonC = 5;
  }
  // .d2 (MAIN.S:98-105): the two story screens precede the
  // first level — fluff 0, then fluff 1. Demo mode skips them
  // (.ack branches straight to .d1). Port extension (Tyler,
  // 2026-12-04): a Level Select start plays the intro of
  // the main level it lands in — the same screen the
  // campfire route shows on arrival (FluffDispatch's map),
  // with the first main level keeping its two screens.
  if (!w.demoMode) {
    const int start = w.cheatLevnum;
    const int groupStart = start <= 2    ? 0
                           : start == 3  ? 3
                           : start <= 6  ? 4
                           : start <= 10 ? 7
                           : start == 11 ? 11
                           : start <= 13 ? 12
                                         : 14;
    if (groupStart == 0) {
      FluffScreen(w, 0);
      FluffScreen(w, 1);
    } else {
      w.newLevel = static_cast<uint16_t>(groupStart);
      FluffDispatch(w);
    }
  }

  // .d1 setup.
  w.service = 0;
  SetGameRegs(w);
  w.dJoy1 = 0;
  w.joy1 = 0;
  w.nmiPhase = 0;
  TidyVars2(w);
  WipeObs(w);
  ClrObs(w);
  SetGame(w);
  SetPlr(w);
  SetLevel(w);
  DnldBits(w);
  SetPanel(w);
  SaveRest(w);
  SetLives(w);
  SetContinues(w);
  SetPlrUnd(w);
  // (The set_tect call here is `if tect_yn`; tect_yn = 0 in the
  // shipped equates, so it is compiled out — see SetTect.)
  w.rndseed = 0x12345678;
  w.rndnum = 0;
  if (!w.demoMode) SetLevMus(w);
  w.fadePalette = w.gamePalette;  // lite_fader: fade in from black
  SetBlackin(w, 3, 0);
  w.working = 0;
  w.service = 0xFF;
}

// set_game (MAIN.S:704).
void SetGame(EnemyWorld& w) {
  w.levnum = w.cheatLevnum;
  w.lives = 3;  // overwritten by SetLives right after (StartGame)
  w.score = 0;
}

// set_game_regs (MAIN.S:2400): the VDP register writes are absorbed
// by the shell/Sarah 2D; these are its RAM side effects.
void SetGameRegs(EnemyWorld& w) {
  w.fluffFlag = 0;
  w.fullScroll = 0;
  w.pixXCopy = 0;
  w.pixYCopy = 0;
}

// set_lives (MAIN.S:824): difficulty 0 (the source's ".hard") -> 3,
// 1 -> 5, anything else -> 7.
void SetLives(EnemyWorld& w) {
  w.lives = static_cast<uint8_t>(w.difficulty == 0   ? 3
                                 : w.difficulty == 1 ? 5
                                                     : 7);
}

// set_continues (MAIN.S:835): the SAME difficulty tests but the
// INVERTED scale — 0 -> 5, 1 -> 3, else -> 1. (Faithful: on the
// hardest setting you get the fewest lives but the most continues.)
void SetContinues(EnemyWorld& w) {
  w.continues = static_cast<uint8_t>(w.difficulty == 0   ? 5
                                     : w.difficulty == 1 ? 3
                                                         : 1);
}

// set_lev_mus (MAIN.S:1246): music_number = lev_mus[levnum]. The
// vblank service starts it when it differs from last_music.
void SetLevMus(EnemyWorld& w) {
  if (w.levnum < 0 || w.levnum >= 15) return;  // original indexes directly
  const int pack = PackMusicOverride(w.levnum);
  w.musicNumber = pack >= 0 ? pack : kLevMus[w.levnum];
}

// ==================================================================
// Level setup (set_level, MAIN.S:1123, and its pieces)

// set_dims (MAIN.S:1149): scroll limits and map size for levnum.
// QUIRK (faithful): map_wide/map_deep are dc.l in the source and the
// code move.l's from WORD tables, so the stored long's low half is
// the NEXT table entry — only word reads are ever made of them, so
// the port stores the plain per-level words.
void SetDims(EnemyWorld& w) {
  if (w.levnum < 0 || w.levnum >= 15) return;  // original indexes directly
  const int i = w.levnum;
  w.lftLim = kLlimV[i];
  w.rteLim = kRlimV[i];
  w.topLim = kTlimV[i];
  w.botLim = kBlimV[i];
  w.mapWideBytes = kWideV[i];
  w.mapDeep = kDeepV[i];
}

// set_maplines (MAIN.S:1228): mapline_tab[i] = i * map_wide.
// QUIRK (faithful): the loop writes 256 entries (dbra from $ff)
// into a table the source allocates as ds.w $ff (255) — the extra
// word lands on p_hit_x1, which tidy_vars clears later in the same
// setup. The port's array is 256 wide, so the write is in bounds.
void SetMaplines(EnemyWorld& w) {
  uint16_t acc = 0;
  for (int i = 0; i < 256; ++i) {
    w.maplineTab[i] = acc;
    acc = static_cast<uint16_t>(acc + w.mapWideBytes);
  }
}

// setup_palette (MAIN.S:1192, called from set_tables): pal_v[levnum]
// (64 words) -> game_palette. The pal_v data comes from the loader's
// palette span via the LevelPaletteData hook.
void SetupPalette(EnemyWorld& w) {
  const uint16_t* pal = LevelPaletteData(w);
  if (pal == nullptr) return;
  for (int i = 0; i < 64; ++i) w.gamePalette[i] = pal[i];
}

// set_tab2 (MAIN.S:1220): point the trigger/detect cursors at this
// level's spawn tables (loader's LoadSpawnTables, via the hook).
void SetTab2(EnemyWorld& w) { LoadLevelTables(w); }

// set_tables (MAIN.S:1217) = setup_palette, then falls into set_tab2.
void SetTables(EnemyWorld& w) {
  SetupPalette(w);
  SetTab2(w);
}

// set_level (MAIN.S:1123): charset uploads and the plane B build are
// render-layer hooks (the loader + Sarah 2D own them); everything
// else is game logic, in the original's order.
void SetLevel(EnemyWorld& w) {
  SetCharsetA(w);  // hook: decompressswd(char_a_v[lev]) + upload
  SetCharsetB(w);  // hook: same for the B set
  SetDims(w);
  SetScrlB(w);  // hook: set_scrl_b (BuildPlane B in frame terms)
  SetTables(w);
  SetMaplines(w);
  TidyObjects(w);
  // Widescreen: a start camera past the wide right limit
  // (the climb begins on the classic limit) would show
  // past the map. Pin before the first plane stream.
  PinWideCamera(w);
  SetScrlA(w);  // hook: block_buff_a/map_buff fill + plane A build
  ExtSetup(w);
}

// set_anims (MAIN.S:1141). QUIRK (faithful): the loop counter IS
// the stored value (moveq #$1f,d0 ... move.b d0,(a0)+ ... dbra), so
// canim_del comes out as the descending ramp 31,30,...,0 — NOT 32
// copies of 0x1f. canim_dex is zeroed alongside.
void SetAnims(EnemyWorld& w) {
  for (int i = 0; i < 32; ++i) {
    w.canimDex[i] = 0;
    w.canimDel[i] = static_cast<uint8_t>(31 - i);
  }
}

// ext_setup (MAIN.S:1134) = set_anims, then the per-level slev
// routine via set_v[levnum]. All slev routines zero cyc_num,
// can_num, b_fx_num and char_an_num and set ot_cnt = 2 (the cases
// below then overwrite b_fx_num / cyc_num where the source does).
// (slev11/12/13 have no function-map rows of their own; they are
// included here as the dispatch targets.)
void ExtSetup(EnemyWorld& w) {
  SetAnims(w);
  w.cycNum = 0;
  w.canNum = 0;
  w.bFxNum = 0;
  w.charAnNum = 0;
  w.otCnt = 2;
  switch (w.levnum) {
    case 0: break;                             // slev11
    case 1: w.bFxNum = 4; break;               // slev12: avalanche fx
    case 2: w.avaFlg = 0xFF; break;            // slev13
    case 3: w.bFxNum = 1; break;               // slev21
    case 4: break;                             // slev31
    case 5: break;                             // slev32
    case 6: break;                             // slev33
    case 7: w.cycNum = 2; break;               // slev41
    case 8: w.bFxNum = 4; break;               // slev42
    case 9: w.cycNum = 1; break;               // slev43
    case 10: break;                            // slev44
    case 11: w.bFxNum = 6; break;              // slev51
    case 12: break;                            // slev61
    case 13:                                   // slev62
      w.bFxNum = 7;
      w.pixXB = -0x20;
      w.pixYB = 0;
      break;
    case 14: w.bFxNum = 5; break;              // slev71
    default: break;  // original dispatches through set_v[15] only
  }
}

// ==================================================================
// Player creation (set_plr family, MAIN.S:849-935)

// set_p_default (MAIN.S:906): the player's default tect box, then
// falls into set_p_tect (already ported as SetPTect). This retires
// the SetPDefault hook declared in enemies.h.
void SetPDefault(EnemyWorld& w) {
  if (w.plr < 0) return;
  SetPTect(w, w.plr, 24, 0x30, 2, 4);
}

// set_plrfrmoffs (MAIN.S:920): build plr_frm_offs from plr_frmdat1
// (word records: high byte = cells wide, low byte = cells deep; a
// negative word ends the list). The port reads the same records
// through the frame slice's PlrFrmInfo hook (false = past the end
// of the table, the negative word's equivalent).
void SetPlrFrmOffs(EnemyWorld& w) {
  w.plrFrmOffs[0] = 0;
  int32_t acc = 0;
  int out = 1;
  for (int frm = 0; out < 128; ++frm) {
    int wc = 0, dc = 0;
    if (!PlrFrmInfo(frm, wc, dc)) break;
    acc += wc * dc;
    w.plrFrmOffs[out++] = static_cast<uint16_t>(acc);
  }
  w.plrFrmOffCount = out;
}

// set_plr_ob (MAIN.S:883): claim a free object for the player.
// (The original trusts get_free_ob; the port's -1 is guarded, as
// everywhere else in the port.)
void SetPlrOb(EnemyWorld& w) {
  const int s = GetFreeOb(w);
  if (s < 0) return;
  w.plr = s;
  Objects& ob = w.ob;
  ob.frm[s] = 8;
  ob.stat[s] = 0x4102;   // On | priority | Pal4 | Null_a
  ob.stat1[s] = 0;
  ob.stat2[s] = 0x0040;  // Plr_a
  if (w.levnum == 0xA) SetHiBit(ob.stat[s], obstat::XFlip, true);
  SetPTect(w, s, 24, 0x30, 2, 4);  // set_p_default fall-through
  ob.tmp8[s] = 0xF9EC;  // tmp8 byte = -7, tmp8a byte = -0x14
}

// set_plr1b (MAIN.S:867): sprite area, full energy, speeds zeroed,
// then set_plr1a (mod_xx/mod_yy). The plr_frmdat_o/plr_frmspr_o
// pointer stores belong to the frmdat layer (PlrFrmInfo hook).
void SetPlr1b(EnemyWorld& w) {
  SetPlrFrmOffs(w);
  w.pSprtArea = 0xD100 / 32;  // plr_base/32 = 0x688
  // Port difficulty health: Normal 56 (the original
  // max_nrg), Easy 112, Story 168.
  const int16_t maxNrg = w.difficulty == 0   ? kMaxNrgMain
                         : w.difficulty == 1 ? 112
                                             : 168;
  w.plrNrg = maxNrg;
  w.plrEnergy = maxNrg;
  w.plrXSpd = 0;
  w.plrYSpd = 0;
  w.xSpeed = 0;
  w.ySpeed = 0;
  if (w.plr >= 0) {
    ModXX(w);
    ModYY(w);
  }
}

// set_plr (MAIN.S:849) = set_plr_ob, the per-level start position
// from the three pointer tables, then set_plr1b.
void SetPlr(EnemyWorld& w) {
  SetPlrOb(w);
  if (w.plr < 0 || w.levnum < 0 || w.levnum >= 15) return;
  const int i = w.levnum;
  int16_t start[6];
  if (PackStartOverride(i, start)) {
    w.ob.xpos[w.plr] = start[0];
    w.ob.ypos[w.plr] = start[1];
    w.mapXP = start[2];
    w.mapYP = start[3];
    w.pixX = start[4];
    w.pixY = start[5];
  } else {
    w.ob.xpos[w.plr] = kPlrXY[i][0];
    w.ob.ypos[w.plr] = kPlrXY[i][1];
    w.mapXP = kMapXY[i][0];
    w.mapYP = kMapXY[i][1];
    w.pixX = kPixXY[i][0];
    w.pixY = kPixXY[i][1];
  }
  SetPlr1b(w);
}

// set_plr_und (MAIN.S:548): refresh the player's under-tile grid.
void SetPlrUnd(EnemyWorld& w) {
  if (w.plr < 0) return;
  ModFeet(w, w.plr);
  ModXX(w);
  ModYY(w);
  GetUndPlr(w, w.plr);
}

// set_tect (MAIN.S:3559, under `if tect_yn`): spawn the Detect
// helper object. tect_yn = 0 in the shipped equates, so nothing in
// the shipped build calls this — ported for completeness.
void SetTect(EnemyWorld& w) {
  const int s = GetFreeOb(w);
  if (s < 0) return;
  Objects& ob = w.ob;
  ob.frm[s] = 0;
  ob.stat[s] = 0x1102;   // On | Pal2 | Null_a
  ob.stat1[s] = 0x0040;  // Plr_a
  ob.stat2[s] = 0x0020;  // Nme_a
  ob.type[s] = static_cast<uint8_t>(ActorType::Detect);
  ob.feet[s] = 0x4000;
  ob.tmp1[s] = 0;
}


// ==================================================================
// State reset (tidy_vars / tidy_vars2 / tidy_objects, MAIN.S:1265)

// tidy_vars (MAIN.S:1279): zero the clear_vars block
// (CLIFHANG.S:840-1301). Only fields inside that range are touched:
// score/lives/levnum, the joy bytes, the checkpoint save (csave), the
// palette, the fade state, the lock-limit fields and the spawn-table
// pointers all sit OUTSIDE it and survive. The object store and the
// nme records are inside it and are reset whole.
void TidyVars(EnemyWorld& w) {
  // Detect/player scratch (CLIFHANG.S:840+).
  w.pHitX1 = 0; w.pHitX2 = 0; w.pHitY1 = 0; w.pHitY2 = 0;
  w.pBodX1 = 0; w.pBodX2 = 0; w.pBodY1 = 0; w.pBodY2 = 0;
  w.pFeetZ1 = 0; w.pFeetZ2 = 0;
  w.plrPunching = 0;
  w.plrKicking = 0;
  w.ouchLeft = 0;
  w.ouchRight = 0;
  w.invincible = 0;
  w.second = 0;
  w.panDex = 0;
  w.lastRcol = 0;
  w.deadFlag = 0;
  w.linker = 0;
  w.xjmpFlg = 0;
  w.jumpFlg = 0;
  w.jumpDex = 0;
  w.jumpXtra = 0;
  w.jumpLim = 0;
  w.jumpDebo = 0;
  w.fallFlg = 0;
  w.fallDex = 0;
  w.pastFeet = 0;
  w.hohFlg = 0;
  w.hohFlgr = 0;
  w.hohFlgl = 0;
  w.tectHoh = false;
  w.edgeLFlg = 0;
  w.edgeRFlg = 0;
  w.jkicked = 0;
  w.nfFlg = 0;
  w.plrXSpd = 0;
  w.plrYSpd = 0;
  w.bullSpd = 0;
  w.plrJmoved = 0;
  w.keelFlg = 0;
  w.punchkickDex = 0;
  w.punchkickCnt = 0;
  w.punchkickCmp = 0;
  w.powerKick = 0;
  w.jabCnt = 0;
  w.kickCnt = 0;
  w.punching = 0;
  w.kicking = 0;
  w.kickAgain = 0;
  w.onPickup = 0;
  w.pickupFlg = 0;
  w.pickupType = 0;
  w.pickupObx = 0;
  w.pickupOby = 0;
  w.gotGun = 0;
  w.gotKnife = 0;
  w.gunFlg = 0;
  w.knifeFlg = 0;
  w.gunReload = 0;
  w.fireGun = 0;
  w.gunDrawn = 0;
  w.fireTurn = 0;
  w.initGun = 0;
  w.walkingLft = 0;
  w.walkingRte = 0;
  w.walkingUp = 0;
  w.walkingDn = 0;
  w.walked = 0;
  w.walkDel = 0;
  w.walkDex = 0;
  w.runDex = 0;
  w.standCnt = 0;
  w.runFlg = 0;
  w.runDel = 0;
  w.blockFlg = 0;
  w.bullFlg = 0;
  w.waterDeath = 0;
  w.waterWait = 0;
  w.walkL = 0;
  w.walkR = 0;
  w.fallDistance = 0;
  w.fallFrom = 0;
  w.attackFlg = 0;
  w.onLaddFlg = false;
  w.ladderUpdn = 0;
  w.ladderDiag = 0;
  w.ladderSwing = 0;
  w.ladderFall = 0;
  w.climbDex = 0;
  w.climbDel = 0;
  w.climbSdel = 0;
  w.climbOnLadd = 0;
  w.climbOffLadd = 0;
  w.climbSpd = 0;
  w.edgeFFlg = 0;
  w.onLift = false;
  w.teeterFlg = 0;
  w.teeterSide = 0;
  w.disabLeftright = false;
  w.gunAmmo = 0;
  w.ammoCnt = 0;
  w.plrFalldeath = false;
  // Trigger cursors + area test scratch.
  w.tAreaX1 = 0; w.tAreaX1a = 0; w.tAreaX2 = 0; w.tAreaX2a = 0;
  w.tAreaY1 = 0; w.tAreaY1a = 0; w.tAreaY2 = 0; w.tAreaY2a = 0;
  w.obNumber = 0;
  w.cobNumber = 0;
  w.dmaDelay = 0;
  for (int k = 0; k < 30; ++k) w.undPlr[k] = 0;
  w.otTab = 0;
  w.otdTab = 0;
  w.cotTab = 0;
  w.cotdTab = 0;
  w.movingLeft = 0;
  w.movingRight = 0;
  w.movingUp = 0;
  w.movingDown = 0;
  w.otReset = 0;
  w.otSave = 0;
  w.otCnt = 0;
  w.cycDel = 0;
  for (int k = 0; k < 32; ++k) {
    w.canDel[k] = 0;
    w.canDex[k] = 0;
  }
  w.beenALock = 0;
  w.disabScroll = false;
  w.jumped = 0;
  w.stutter = 0;
  w.stutter2 = 0;
  w.logRockFlg = 0;
  w.slopeFlg = 0;
  w.slopeEor = 0;
  w.unlocking = 0;
  w.disabWater = 0;
  w.nmeWbail = false;
  w.lockRight = false;
  w.lockLeft = false;
  w.lockUp = false;
  w.lockDown = false;
  w.tlockRight = false;
  w.tlockLeft = false;
  w.tlockUp = false;
  w.tlockDown = false;
  w.speshLock = 0;
  // Edge blit buffers + their block addresses.
  for (int k = 0; k < 64; ++k) {
    w.lEdge[k] = 0;
    w.rEdge[k] = 0;
  }
  for (int k = 0; k < 124; ++k) {
    w.tEdge[k] = 0;
    w.bEdge[k] = 0;
  }
  w.lEdgeAddr1 = 0; w.lEdgeAddr2 = 0;
  w.rEdgeAddr1 = 0; w.rEdgeAddr2 = 0;
  w.tEdgeAddr1 = 0; w.tEdgeAddr2 = 0;
  w.bEdgeAddr1 = 0; w.bEdgeAddr2 = 0;
  w.blitLft = 0;
  w.blitRte = 0;
  w.blitTop = 0;
  w.blitBot = 0;
  w.xSpeed = 0;
  w.ySpeed = 0;
  w.mapXB = 0;
  w.mapYB = 0;
  w.movedLft = 0;
  w.movedRte = 0;
  w.movedUp = 0;
  w.movedDn = 0;
  w.upFlg = 0;
  w.dnFlg = 0;
  w.lftFlg = 0;
  w.rteFlg = 0;
  w.plrLeft = 0;
  w.plrRight = 0;
  w.plrStop = 0;
  w.liftTDelay = 0;
  // The nme records (nme1_data..nme16_data).
  for (int k = 0; k < kMaxObjects; ++k) w.nme[k] = NmeRecord{};
  w.aiTableVec = nullptr;
  w.aiWalkAnm = nullptr;
  w.aiWalkDel = nullptr;
  w.aiAnmRout = nullptr;
  w.nmeObnum = 0;
  w.nmeJoy = 0;
  w.nmePanState = 0;
  w.nmeNumber = 0;
  w.nmeNrg = 0;
  w.nmeEnergy = 0;
  w.setNmeNrg = 0;
  w.lastNrgOb = 0;
  w.lastNrgType = 0;
  w.newNmeFrm = false;
  // Avalanche + campfire + throw state.
  w.dnldAva = false;
  w.avaSpeed = 0;
  w.avaAx = 0;
  w.avaBx = 0;
  w.avaScrlB = 0;
  w.avaX = 0;
  w.avaY = 0;
  w.avaPos = 0;
  w.avaFlg = 0;
  w.avaFlg2 = 0;
  w.campfireOn = 0;
  w.campfireUpdn = 0;
  w.campfireDoneY = 0;
  w.campfireDoneX = 0;
  w.campfireLr = 0;
  w.campfireX = 0;
  w.campfireY = 0;
  w.throwX = 0;
  w.throwY = 0;
  w.throwFrm = 0;
  w.throwFlg = 0;
  w.thrownFlg = 0;
  w.plrBeenHit = 0;
  w.knivesDropped = 0;
  w.logStage = 0;
  w.batId = 0;
  w.aiNode = 0;
  w.aiNode2 = 0;
  // Chopper state.
  w.chopHd = 0;
  w.chopPhase = 0;
  w.chopNewai = 0;
  w.chopDex = 0;
  w.chopFreak = 0;
  w.chopFlg = false;
  w.chopFlash = 0;
  w.chopScratch8 = 0;
  w.chopMoveto = 0;
  w.chopFire = false;
  w.chopNrg = 0;
  w.chopThrow = 0;
  w.cchopThrow = 0;
  w.maxn61oxs = 0;
  w.minn61oxs = 0;
  w.maxn61oys = 0;
  w.minn61oys = 0;
  w.home1st = 0;
  w.homecdir = 0;
  w.homefdir = 0;
  w.batsOn = false;
  w.batsOn2 = 0;
  w.bossOn = false;
  w.bossPhase = 0;
  w.traversHit = 0;
  w.qualenDead = 0;
  w.quaSlshFlg = 0;
  w.ledgeFallFlg = 0;
  w.segasonyFlg = 0;
  w.chopHx = 0;
  w.chopHy = 0;
  w.chopHxO = 0;
  w.chopHyO = 0;
  // The whole object store + sort state.
  w.ob = Objects{};
  w.displayed = 0;
  for (int k = 0; k < kMaxObjects; ++k) {
    w.sortD[k] = 0;
    w.sortY[k] = 0;
  }
  w.bob = EnemyWorld::ShadowObjects{};
  // Dynamic-sprite tables + player frame offsets. (The source's
  // tables are 32 entries — frm_offs ds.w 32 — matching the port's
  // kMaxDynFrames; frm_dims is byte-packed w/d pairs.)
  for (int k = 0; k < EnemyWorld::kMaxDynFrames; ++k) {
    w.frmOffs[k] = 0;
    w.frmPals[k] = 0;
  }
  for (int k = 0; k < EnemyWorld::kMaxDynFrames * 2; ++k)
    w.frmDims[k] = 0;
  for (int k = 0; k < 128; ++k) w.plrFrmOffs[k] = 0;
  w.plrFrmOffCount = 0;
  for (int k = 0; k < 32; ++k) {
    w.canimDel[k] = 0;
    w.canimDex[k] = 0;
  }
  w.vblankFlg = 0;
  w.dmaScrnA = 0;
  w.doingBigDma = 0;
  w.spriteSet = 0;  // nme_handles = spr_none
}

// tidy_vars2 (MAIN.S:1273): the clear_vars2 block (CLIFHANG.S:769-
// 773) — ob_on_list, the first 128 bytes of obs_onoff and died_flag —
// then FALLS THROUGH into tidy_vars (no rts between them).
// QUIRK (faithful): obs_onoff is ds.b 128 in the source; the port's
// array is 256 wide (trigger batch) but only the first 128 bytes are
// in the clear range.
void TidyVars2(EnemyWorld& w) {
  for (int s = 0; s < kMaxObjects; ++s) w.obOnList[s] = 0;
  for (int k = 0; k < 128; ++k) w.obsOnOff[k] = 0;
  w.diedFlag = 0;
  TidyVars(w);
}

// tidy_objects (MAIN.S:1265) = dnld_dyna + clr_obs, and then — the
// `;rts` is commented out in the source — it FALLS THROUGH into
// tidy_vars2 (and so into tidy_vars). Faithful to the released
// source: level setup gets the full vars clear "for free" through
// this entry point — including the object store, which begin/nmi3b
// populated via set_plr BEFORE set_level (the plr index itself is
// outside the clear range and survives). DIVERGENCE: the shipped
// ROM's tidy_objects (at $1664) does NOT fall through — it saves
// ot_cnt, forces it to $FF, runs g_trig_area + tobs2 once, restores
// ot_cnt and returns. See NOTES.md — flagged for the integrator.
//
// RULED 2026-11-17 (P-11): the port now follows the ROM. The
// source version is not a playable variant: set_level runs it
// after set_plr in start_game, and its tidy_vars fall-through
// resets the object store, erasing the player object — no
// object of type Player exists afterwards, so RunEnemyFrame's
// player scan fails and the whole world freezes on the level's
// first frame (the v0.1.0/v0.2.0 builds shipped this). The ROM
// behaviour below is the complete hand-decode from the retail
// ROM recorded in the MAIN.S slice notes. (TrigObs here is the
// port's trig_obs entry; tobs2 differs only by skipping the
// scroll-lock checks, which are all clear at level setup.)
void TidyObjects(EnemyWorld& w) {
  DnldDynaLevel(w);  // hook: DnldDyna with this level's sprite sets
  ClrObs(w);
  const uint8_t savedOtCnt = w.otCnt;
  w.otCnt = 0xFF;
  GTrigArea(w);
  TrigObs(w);
  w.otCnt = savedOtCnt;
}

// wipe_obs (MAIN.S:2330): clear the status words and the xy offsets
// of every object. The wait_frm2 polls bracketing it are absorbed
// (frame sync). QUIRK: the lines after the final `bra wait_frm2`
// (another wait + clr_obs + wait) are unreachable dead code.
void WipeObs(EnemyWorld& w) {
  for (int s = 0; s < kMaxObjects; ++s) {
    w.ob.stat[s] = 0;
    w.ob.stat1[s] = 0;
    w.ob.stat2[s] = 0;
    w.ob.xoff[s] = 0;
    w.ob.yoff[s] = 0;
  }
}

// ==================================================================
// Sound queue (set_sfx / kill_sfx, MAIN.S:1597-1635)

// set_sfx (MAIN.S:1597). The `sfx` macro presets sfx_poll and calls
// this; the port folds the preset into the argument. The id lands in
// the FIRST negative slot of sfx_number1/2/3 (longs, -1 = empty);
// sfx_poll is not cleared afterwards, and if all three slots are
// busy the new sfx is silently DROPPED. Nothing plays here — the
// vblank service drains the slots into PlaySfx.
void SetSfx(EnemyWorld& w, int id) {
  w.sfxPoll = id;
  if (w.sfxNumber1 < 0) {
    w.sfxNumber1 = w.sfxPoll;
    return;
  }
  if (w.sfxNumber2 < 0) {
    w.sfxNumber2 = w.sfxPoll;
    return;
  }
  if (w.sfxNumber3 < 0) {
    w.sfxNumber3 = w.sfxPoll;
    return;
  }
}

// kill_sfx (MAIN.S:1611): stop this level's looping sfx, via the
// `kill` macro — which only RECORDS the id in stop_sfx1; the vblank
// service performs the stop. Levels not listed keep whatever loop
// is playing. (This retires the KillSfx hook; the signature gains
// the world — see NOTES.md for the one call site to adjust.)
void KillSfx(EnemyWorld& w) {
  if (w.levnum == 0xD) w.stopSfx1 = 36;  // hele_s
  if (w.levnum == 0xA) w.stopSfx1 = 45;  // batsleft_s
  if (w.levnum == 0x2) w.stopSfx1 = 58;  // avalanche_s
}

// ==================================================================
// Random numbers (randy, MAIN.S:2244)

// The rndseed/rndnum scrambler: a rol/eor/swap dance over the
// 32-bit seed and the 16-bit number. Ported exactly (eor.w touches
// only the low word of the seed).
void Randy(EnemyWorld& w) {
  uint32_t d7 = w.rndseed;
  uint16_t d6 = w.rndnum;
  auto rol32 = [](uint32_t v) { return (v << 1) | (v >> 31); };
  auto rol16 = [](uint16_t v) {
    return static_cast<uint16_t>((v << 1) | (v >> 15));
  };
  auto swap32 = [](uint32_t v) { return (v << 16) | (v >> 16); };
  d7 = rol32(d7);
  d7 ^= d6;  // eor.w d6,d7
  d7 = swap32(d7);
  d6 = static_cast<uint16_t>(d6 ^ (d7 & 0xFFFF));  // eor.w d7,d6
  d6 = rol16(d6);
  d7 ^= d6;  // eor.w d6,d7
  d7 = swap32(d7);
  d6 = static_cast<uint16_t>(d6 ^ (d7 & 0xFFFF));  // eor.w d7,d6
  w.rndnum = d6;
  w.rndseed = d7;
}

// ==================================================================
// Pads (joy_read / joy1_read / joy2_read, MAIN.S:1637-1845)

// joy_read (MAIN.S:1765): the two-phase Genesis pad read itself is
// the PadReadRaw hook (it returns the assembled, inverted byte in
// pre-Joxtab form: bits 0-3 raw directions, bit 4 = B, bit 5 = C,
// bit 6 = A, bit 7 = Start); this is the game-logic half — the
// Joxtab correction of the direction nibble. (MAIN.S's own JOY_A/
// JOY_B/JOY_C equates — 4/5/6 — disagree with this decode and are
// unused; the live layout is B=4, C=5, A=6, Start=7, matching the
// port's kJoyBut* constants and the button_a/b/c defaults.)
uint8_t JoyRead(EnemyWorld& w, int port) {
  const uint8_t raw = PadReadRaw(w, port);
  return static_cast<uint8_t>(kJoxtab[raw & 0xF] | (raw & 0xF0));
}

namespace {

// The shared debounce (joy1_read and joy2_read are the same code
// over different state): d_joy gets exactly the newly-pressed bits.
// A fully-released pad clears both bytes outright.
void Debounce(uint8_t now, uint8_t& oJoy, uint8_t& dJoy) {
  if (now == 0) {
    oJoy = 0;
    dJoy = 0;
    return;
  }
  uint8_t o = oJoy;
  uint8_t dj = dJoy;
  for (int bit = 0; bit < 8; ++bit) {
    const bool nw = (now >> bit) & 1;
    const bool od = (oJoy >> bit) & 1;
    if (nw == od) {
      dj = static_cast<uint8_t>(dj & ~(1 << bit));
    } else if (nw) {
      o = static_cast<uint8_t>(o | (1 << bit));
      dj = static_cast<uint8_t>(dj | (1 << bit));
    } else {
      o = static_cast<uint8_t>(o & ~(1 << bit));
      dj = static_cast<uint8_t>(dj & ~(1 << bit));
    }
  }
  oJoy = o;
  dJoy = dj;
}

}  // namespace

// joy1_read (MAIN.S:1711).
void Joy1Read(EnemyWorld& w) {
  const uint8_t now = JoyRead(w, 0);
  w.joy1 = now;
  Debounce(now, w.oJoy1, w.dJoy1);
}

// joy2_read (MAIN.S:1669).
void Joy2Read(EnemyWorld& w) {
  const uint8_t now = JoyRead(w, 1);
  w.joy2 = now;
  Debounce(now, w.oJoy2, w.dJoy2);
}

// ==================================================================
// Pause + the two kludges (MAIN.S:379, 285, 296)

// pause (MAIN.S:379): the Start edge toggles dma_delay (the pause
// flag — its sense is inverted vs the name: nonzero = paused). No
// toggling while any fade is running. Entering pause stamps
// "paused" on the panel, strips the Null bit from the listed enemy
// types' stat_a and pauses GEMS; leaving resumes GEMS and redraws
// the panel readout (level 13 always the gabe cross; otherwise the
// ammo counter if the gun is out, else the gabe cross).
void Pause(EnemyWorld& w) {
  if (w.blackoutFlg || w.whiteoutFlg || w.blackinFlg || w.whiteinFlg)
    return;
  if ((w.dJoy1 & (1 << kJoyStart)) == 0) return;
  w.dmaDelay = static_cast<uint8_t>(w.dmaDelay ^ 1);
  if (w.dmaDelay != 0) {
    static const char kPaused[] = {'p', 'a', 'u', 's', 'e', 'd', 1, 0};
    Ptxt(w, kPanDbase + 48 + 64 - 24, kPaused);  // paus_txt: trailing glyph cell
    for (int s = kMaxObjects - 1; s >= 0; --s) {
      if (!HiBit(w.ob.stat[s], obstat::On)) continue;
      switch (static_cast<ActorType>(w.ob.type[s])) {
        case ActorType::KungFu:
        case ActorType::Rifleman:
        case ActorType::Dynaman:
        case ActorType::Knifeman1:
        case ActorType::Rockman:
        case ActorType::Uziman:
        case ActorType::Enemy:
        case ActorType::Knifeman2:
        case ActorType::Strongman:
        case ActorType::Boxer:
        case ActorType::Judo:
        case ActorType::Qualen:
        case ActorType::Travers:
        case ActorType::Rifleman2:
        case ActorType::Strngboss:
        case ActorType::Kfuboss:
        case ActorType::Boxboss:
          SetLoBit(w.ob.stat[s], obstat_a::Null, false);
          break;
        default:
          break;
      }
    }
    GemsPauseAll(w);
    return;
  }
  GemsResumeAll(w);
  if (w.levnum == 0xD) {
    PrntGabex(w);
    return;
  }
  if (w.gotGun) {
    PrntAmmoc(w);
    return;
  }
  PrntGabex(w);
}

// kluge1 (MAIN.S:285): if any scroll lock is set but no ScrollLock
// object exists, clear all four locks. (The original tests
// lock_right as a longword spanning the four lock bytes.)
void Kluge1(EnemyWorld& w) {
  if (!(w.lockRight || w.lockLeft || w.lockUp || w.lockDown)) return;
  for (int s = kMaxObjects - 1; s >= 0; --s)
    if (w.ob.type[s] == static_cast<uint8_t>(ActorType::ScrollLock))
      return;
  w.lockRight = false;
  w.lockLeft = false;
  w.lockUp = false;
  w.lockDown = false;
}

// kluge2 (MAIN.S:296): on level 1, off a ladder, with the player at
// or above y = (0x1E*8)+0x80 = 0x170, force the special lock.
void Kluge2(EnemyWorld& w) {
  w.speshLock = 0;
  if (w.levnum != 1 || w.onLaddFlg || w.plr < 0) return;
  if (w.ob.ypos[w.plr] <= 0x170) w.speshLock = 0xFF;
}

// ==================================================================
// Demo playback (playrecord_demo, MAIN.S:310)

// In demo mode: feed joy1/d_joy1 from the recorded stream; a Start
// edge while faded ends the demo (button config restored, dark
// fade, looping sfx killed, next demo queued, back to the title
// flow). In record mode (create_demo builds only — not the shipped
// config): append the live pair to the stream. Returns DemoEnd when
// the demo ended this frame; MainStep propagates it.
// .ac (MAIN.S:337-354): shared demo exit — skip the logos,
// restore the button config, fade out, then either queue the
// next demo or, after the fourth, full-restart with logos.
// .fl/.aac (MAIN.S:326-347): wait_frm + fade_routs until
// faded. The fluff WaitFade only pumps frames and relies on
// the vblank fluff path, which never steps the fade in game
// context — demo exits would hang.
void DemoFadeWait(EnemyWorld& w) {
  while (!w.fadedFlg) {
    WaitFrame(w);
    FadeRouts(w);
  }
}

MainFlow DemoExit(EnemyWorld& w) {
  w.skipLogos = 0xFF;
  w.buttonA = w.sButtonA;
  w.buttonB = w.sButtonB;
  w.buttonC = w.sButtonC;
  DarkFader(w);
  KillSfx(w);
  DemoFadeWait(w);
  w.demoMode = false;
  if (w.demoDex == 4) {  // .ab
    w.skipLogos = 0;
    w.demoDex = 0;
    w.xtraCnt = 0;  // my_restart clears work RAM
    w.chopLanded = 0;
    w.chopNme = 0;
    w.plrHasDied = false;
    w.kynetteFlg = 0;
    w.segasonyFlg = 0xFF;
    w.musicNumber = 0;
    w.lastMusic = -1;
    GemsStopAll(w);
    return MainFlow::FullRestart;
  }
  w.demoDex = static_cast<uint8_t>(w.demoDex & 3);
  return MainFlow::DemoEnd;
}

MainFlow PlayRecordDemo(EnemyWorld& w) {
  if (w.demoMode) {
    Joy1Read(w);
    // The Start-edge exit tests the LIVE pad's d_joy1, before
    // the stream overwrites it (MAIN.S:315-318: joy1_read,
    // then the faded/Start test, then the stream feed).
    // Testing the stream's byte ends the demo on any Start
    // edge recorded in the demo data.
    if (w.fadedFlg && (w.dJoy1 & (1 << kJoyStart)) != 0) {
      w.demoDex = 0;  // .aa
      return DemoExit(w);
    }
    if (w.recordDex < kRecordLen && w.demoData != nullptr) {
      // playrecord_demo reads the demo_data stream (ROM), not
      // record_ram — the RAM buffer is only the create_demo
      // recording target.
      w.joy1 = w.demoData[w.recordDex];
      w.dJoy1 = w.demoData[w.recordDex + 1];
      w.recordDex = static_cast<uint16_t>(w.recordDex + 2);
    }
    if (w.recordDex >= kRecordLen) {
      // Stream exhausted: black out, wait for the fade, then
      // queue the next demo (MAIN.S:324-334).
      DarkFader(w);
      DemoFadeWait(w);
      w.demoDex = static_cast<uint8_t>(w.demoDex + 1);
      return DemoExit(w);
    }
    return MainFlow::Normal;
  }
  if (w.createDemo) {
    if (w.recordDex < kRecordLen) {
      w.recordRam[w.recordDex] = static_cast<uint8_t>(w.joy1);
      w.recordRam[w.recordDex + 1] = w.dJoy1;
      w.recordDex = static_cast<uint16_t>(w.recordDex + 2);
    }
  }
  return MainFlow::Normal;
}


// ==================================================================
// The phase machine (maincode's MAIN_LOOP dispatch + nmi1..nmi5,
// MAIN.S:129-703). The loop itself (working-flag handshake with the
// vblank interrupt) is the shell's; these are the per-phase steps.
// nmi_phase: 0 = game, 1 = fade wait, 2 = level change,
// 3 = resurrect, 4 = game over.

// nmi3b (MAIN.S:515): the level-change body — also entered directly
// from nmi4's chopper case and from nmi5's continue path.
void LevelSetup(EnemyWorld& w) {
  w.levnum = w.newLevel;
  TidyVars2(w);
  WipeObs(w);
  ClrObs(w);
  SetPlr(w);
  Standard(w);
  SortObs(w);
  w.sprind = 0;
  w.linker = 1;
  Animater(w);
  w.nmePanState = -1;  // st.b new_nme_pan = wipe state (MAIN.S:529)
  SetLevel(w);
  SaveRest(w);
  PrntGabex(w);
  ClrKnifegun(w);
  w.gotGun = 0;
  w.gotKnife = 0;
  SetLevMus(w);
  SetPlrUnd(w);
  w.nmiPhase = 0;
  w.fadePalette = w.gamePalette;  // lite_fader
  SetBlackin(w, 3, 0);
  w.kynetteFlg = 0;
}

// nmi3a (MAIN.S:476): the inter-level fluff screens. new_level picks
// fluff_number 1-8; other levels skip straight through. set_game_regs
// runs again after the screen.
void FluffDispatch(EnemyWorld& w) {
  int fluff = 0;
  switch (w.newLevel) {
    case 0: fluff = 1; break;
    case 3: fluff = 2; break;
    case 4: fluff = 3; break;
    case 7: fluff = 4; break;
    case 11: fluff = 5; break;
    case 12: fluff = 6; break;
    case 14: fluff = 7; break;
    case 15: fluff = 8; break;
    default: return;
  }
  FluffScreen(w, fluff);
  SetGameRegs(w);
}

// nmi3 (MAIN.S:470): fade out first; only when faded does the
// change run (fluff, then the setup body).
MainFlow ChangeLevel(EnemyWorld& w) {
  FadeRouts(w);
  if (!w.fadedFlg) return MainFlow::Normal;  // stay in phase 2
  FluffDispatch(w);
  if (w.newLevel == 15) {
    // fluff 8 -> credits -> jmp my_restart; no level 15 setup.
    w.segasonyFlg = 0xFF;
    w.skipLogos = 0;
    w.musicNumber = 0;
    w.lastMusic = -1;
    w.demoMode = false;  // my_restart clears work RAM
    w.demoDex = 0;
    w.xtraCnt = 0;
    w.chopLanded = 0;
    w.chopNme = 0;
    w.plrHasDied = false;
    w.kynetteFlg = 0;
    GemsStopAll(w);
    return MainFlow::FullRestart;
  }
  LevelSetup(w);
  return MainFlow::Normal;
}

// nmi4 (MAIN.S:562): resurrect at the checkpoint. The lock flags are
// saved to locals first (tidy_vars would clear them; the original
// saves them to tmps7-10, outside the clear range, for the same
// reason). Level 2 gets a full level change instead of a resurrect.
MainFlow Resurrect(EnemyWorld& w) {
  FadeRouts(w);
  if (!w.fadedFlg) return MainFlow::Normal;  // stay in phase 3
  KillSfx(w);
  if (w.chopLanded != 0) {
    w.newLevel = w.levnum;
    w.chopLanded = 0;
    w.plrHasDied = false;
    w.chopNme = 0;
    LevelSetup(w);  // bra nmi3b
    return MainFlow::Normal;
  }
  const bool lockR = w.lockRight;
  const bool lockL = w.lockLeft;
  const bool lockU = w.lockUp;
  const bool lockD = w.lockDown;
  if (w.levnum == 2) {
    w.newLevel = w.levnum;
    w.nmiPhase = 2;
    return MainFlow::Normal;
  }
  TidyVars(w);
  WipeObs(w);
  RestoreLifts(w);
  SetPlrOb(w);
  SetPlr1b(w);
  RestRestart(w);
  SetCharsetA(w);
  SetCharsetB(w);
  SetDims(w);
  SetScrlB(w);
  SetTables(w);
  SetMaplines(w);
  DnldDynaLevel(w);
  ClrObs(w);
  // Restore the trigger cursors saved at death (SaveOldTp).
  w.otTab = w.tmpsOt;
  w.cotTab = w.tmpsCot;
  w.otdTab = w.tmpsOtd;
  w.cotdTab = w.tmpsCotd;
  w.obNumber = w.tmpsObNum;
  w.cobNumber = w.tmpsCobNum;
  w.lockRight = lockR;
  w.lockLeft = lockL;
  w.lockUp = lockU;
  w.lockDown = lockD;
  w.otSet = 0xFF;
  TrigAll(w);
  // .4 tail: cursors back to the checkpoint copies.
  w.otTab = w.cotTab;
  w.otdTab = w.cotdTab;
  w.obNumber = w.cobNumber;
  w.otReset = 0xFF;
  SetScrlA(w);  // hook
  ExtSetup(w);
  PrntGabex(w);
  ClrKnifegun(w);
  w.gotGun = 0;
  w.gotKnife = 0;
  SetPlrUnd(w);
  SetLevMus(w);
  w.nmiPhase = 0;
  w.fadePalette = w.gamePalette;  // lite_fader
  SetBlackin(w, 3, 0);
  return MainFlow::Normal;
}

// nmi5 (MAIN.S:652): game over. With continues left, the continue
// screen (hook) decides; accepting costs one continue, resets
// lives/score and restarts at the level group's checkpoint. With
// none left (or on decline) it's the credits screen (hook) and a
// full restart.
MainFlow GameOverPhase(EnemyWorld& w) {
  FadeRouts(w);
  if (!w.fadedFlg) return MainFlow::Normal;  // stay in phase 4
  if (w.continues != 0 && ContinueScreen(w)) {
    w.continues = static_cast<uint8_t>(w.continues - 1);
    SetLives(w);
    w.score = 0;
    w.xtraCnt = 0;
    const int ln = w.levnum;
    w.newLevel = static_cast<uint16_t>(ln <= 2    ? 0
                                       : ln == 3  ? 3
                                       : ln <= 6  ? 4
                                       : ln <= 10 ? 7
                                       : ln == 11 ? 11
                                       : ln <= 13 ? 12
                                                  : 14);
    FluffDispatch(w);  // jmp nmi3a
    LevelSetup(w);
    return MainFlow::Normal;
  }
  CreditsScreen(w);  // jmp credits
  // my_restart -> skipper + begin: dispatch gated again,
  // logos back on, music state reset.
  w.segasonyFlg = 0xFF;
  w.skipLogos = 0;
  w.musicNumber = 0;
  w.lastMusic = -1;
  w.demoMode = false;  // my_restart clears work RAM
  w.demoDex = 0;
  w.xtraCnt = 0;
  w.chopLanded = 0;
  w.chopNme = 0;
  w.plrHasDied = false;
  w.kynetteFlg = 0;
  GemsStopAll(w);
  return MainFlow::FullRestart;
}

// nmi2 (MAIN.S:460): fade only.
void WaitPhase(EnemyWorld& w) { FadeRouts(w); }

// nmi1 (MAIN.S:158): one gameplay frame. With dma_delay set (the
// pause flag) only the display pass runs. Otherwise: demo feed, the
// object walk (RunEnemyFrame runs the enemies; the player's Control
// + its scroll tail run here — in the original control is inside
// ob_control and the port's walk leaves slot 0 to the caller), the
// sprite build, the collision passes, triggers, the B-parallax and
// the fade/cycle tail.
MainFlow MainStep(EnemyWorld& w) {
  Pause(w);
  if (w.dmaDelay != 0) {
    SortObs(w);
    Shadows(w);  // hook: GAME.S shadows pass
    w.sprind = 0;
    w.linker = 1;
    Animater(w);
    Sanimater(w);
    Kluge1(w);
    Kluge2(w);
    return MainFlow::Normal;
  }
  const MainFlow flow = PlayRecordDemo(w);
  if (flow != MainFlow::Normal) return flow;
  RunEnemyFrame(w);  // nr1 control runs at the player slot inside
  SortObs(w);
  Shadows(w);
  w.sprind = 0;
  w.linker = 1;
  Animater(w);
  Sanimater(w);
  if (!w.pastFeet) {
    Plr2NmeBody(w);
    Plr2NmeHit(w);
    Nme2PlrHit(w);
    Prj2NmeHit(w);
  }
  GTrigArea(w);
  ObsOff(w);
  TrigObs(w);
  TidyObX(w);
  Clrsprend(w);
  w.pixX = static_cast<int16_t>(w.pixX & 0x3FFF);
  w.pixY = static_cast<int16_t>(w.pixY & 0x7FF);
  SpeshFx(w);
  OffBomDead(w);  // hook: GAME.S off_bom_dead (unported)
  TstSlope(w);
  FadeRouts(w);
  if (w.fadedFlg) {
    TstCycles(w);
    ColCycle(w);
    ColAnim(w);
  }
  Kluge1(w);
  Kluge2(w);
  return MainFlow::Normal;
}

// The MAIN_LOOP dispatch on nmi_phase.
MainFlow MainPhase(EnemyWorld& w) {
  // Port (Tyler, 2026-12-04): Escape during play backs out
  // to the title menu instead of closing the game — the
  // demo-exit cleanup, then a full restart into Intro.
  if (w.escapeToTitle) {
    w.escapeToTitle = false;
    w.skipLogos = 0xFF;
    DarkFader(w);
    KillSfx(w);
    DemoFadeWait(w);
    w.demoMode = false;
    w.musicNumber = 0;
    w.lastMusic = -1;
    GemsStopAll(w);
    return MainFlow::FullRestart;
  }
  switch (w.nmiPhase) {
    case 0: return MainStep(w);
    case 1: WaitPhase(w); return MainFlow::Normal;
    case 2: return ChangeLevel(w);
    case 3: return Resurrect(w);
    case 4: return GameOverPhase(w);
    default: return MainFlow::Normal;
  }
}

// ==================================================================
// Vblank service (v_blank, MAIN.S:1435)

// The interrupt handler's game-logic payload, as a callable tick
// the shell runs once per frame: the GEMS dispatch (pending stop,
// the sfx queue drain, the music change), the DMA/panel service,
// the per-second countdown, the pad read, randy, and — while a
// fluff screen is up — the fade/cycle step. The DMA uploads
// themselves are render-layer hooks.
void VBlankService(EnemyWorld& w) {
  if (!w.segasonyFlg) {
    if (w.stopSfx1 >= 0) {
      StopSfx(static_cast<int>(w.stopSfx1));
      w.stopSfx1 = -1;
    }
    // The set_sfx queue drain, slots in order.
    if (w.sfxNumber1 >= 0) {
      PlaySfx(static_cast<int>(w.sfxNumber1));
      w.sfxNumber1 = -1;
    }
    if (w.sfxNumber2 >= 0) {
      PlaySfx(static_cast<int>(w.sfxNumber2));
      w.sfxNumber2 = -1;
    }
    if (w.sfxNumber3 >= 0) {
      PlaySfx(static_cast<int>(w.sfxNumber3));
      w.sfxNumber3 = -1;
    }
    // Music change: stop the old, start the new, consume the
    // request. (At boot last_music is -1 and the original still
    // calls stop_music with it — the hook must tolerate -1.)
    if (w.musicNumber >= 0 && w.musicNumber != w.lastMusic) {
      const int32_t next = w.musicNumber;
      StopMusic(w.lastMusic);
      w.lastMusic = next;
      PlayMusic(static_cast<int>(next));
      w.musicNumber = -1;
    }
  }
  if (w.service != 0 && !w.doingBigDma) {
    BlitScrollPlanes(w);  // hook: scroll copies + pal1 + sprite attrs
    if (w.animPlrFlag) DmaPlr(w);  // hook (render layer)
    DmaNme(w);                     // hook (render layer)
    // The one-second countdown (reload = hz5060+1 = 61).
    if (w.second == 0) w.second = 61;
    w.second = static_cast<uint8_t>(w.second - 1);
    if (!w.demoMode) Joy1Read(w);  // (debug joy2_read is compiled out)
    DmaLft(w);
    DmaTop(w);
    DmaRte(w);
    DmaBot(w);
    DmpPanel(w);
    if (w.dmaScrnA != 0) {
      w.dmaScrnA = 0;
      w.doingBigDma = 0xFF;
      UnzipScrlA(w);
      w.doingBigDma = 0;
    }
    if (w.dnldAva) {
      w.dnldAva = false;
      w.doingBigDma = 0xFF;
      SetAvalanche(w);
      w.doingBigDma = 0;
    }
    Randy(w);
  }
  // CRAM blit point (MAIN.S:1492-1497): pal1 reaches the
  // display before the fluff fade/cycle below, so fluff
  // palette changes present next frame, not this one.
  for (int i = 0; i < 64; ++i) w.pal1Cram[i] = w.pal1[i];
  if (w.fluffFlag != 0) {
    FadeRouts(w);
    if (w.fadedFlg) ColCycle(w);
  }
  w.vblankFlg = 0xFF;
}

// ==================================================================
// Fade state setters (set_blackout family, MAIN.S:2082-2137).
// fade_routs itself is the fader (already handled elsewhere); these
// are the state writes that arm it. The palette pointer the fader
// works on rides in w.fadePalette (the port's model of a1).

void SetBlackout(EnemyWorld& w, int dex, int dir) {
  w.fadeDex = static_cast<int16_t>(dex);
  w.fadeCnt = 0;
  w.blackoutFlg = 0xFF;
  w.whiteoutFlg = 0;
  w.fadedFlg = 0;
  w.pfader = 0;
  w.pfaderD = static_cast<int16_t>(dir);
}

// dark_fader (MAIN.S:2057): fade to black — set_blackout
// with fade_dex 3 and the def_blackout target (16). (The
// MAIN.S slice counted the row ported via the setter but
// never emitted the wrapper; added at shell integration.)
void DarkFader(EnemyWorld& w) { SetBlackout(w, 3, 16); }

void SetWhiteout(EnemyWorld& w, int dex, int dir) {
  w.fadeDex = static_cast<int16_t>(dex);
  w.fadeCnt = 0;
  w.whiteoutFlg = 0xFF;
  w.blackoutFlg = 0;
  w.fadedFlg = 0;
  w.pfader = 0;
  w.pfaderD = static_cast<int16_t>(dir);
}

void SetWhitein(EnemyWorld& w, int dex, int dir) {
  // MAIN.S:2090: faded_flg is CLEARED and pfader starts at
  // def_whiteout (-16). (Cross-slice review fix — see
  // BUGS.md P-06; the a1 palette store is the caller's
  // fadePalette field.)
  w.fadeDex = static_cast<int16_t>(dex);
  w.fadeCnt = 0;
  w.whiteinFlg = 0xFF;
  w.blackinFlg = 0;
  w.fadedFlg = 0;
  w.pfader = -16;
  w.pfaderD = static_cast<int16_t>(dir);
}

void SetBlackin(EnemyWorld& w, int dex, int dir) {
  w.fadeDex = static_cast<int16_t>(dex);
  w.fadeCnt = 0;
  w.blackinFlg = 0xFF;
  w.whiteinFlg = 0;
  w.fadedFlg = 0;   // MAIN.S:2099 clr.b faded_flg (P-06)
  w.pfader = 16;    // def_blackout
  w.pfaderD = static_cast<int16_t>(dir);
}

// set_avalanche (MAIN.S:1412): swap in the avalanche background
// (the 1.2 tile set + a plane B rebuild of its map). The data work
// is the render/data layer's; the flag protocol around it lives in
// VBlankService (dnld_ava -> here, doing_big_dma bracketing).
void SetAvalanche(EnemyWorld& w) { UploadAvalancheBg(w); }

// ==================================================================
// Panel + debug printers (set_panel / dnld_bits / numbers family,
// MAIN.S:2263-2793)

// dnld_bits (MAIN.S:709): upload the panel tile set (pan_chr ->
// pan_cbase, 128 tiles). Data/render layer hook.
void DnldBits(EnemyWorld& w) { UploadPanelTiles(w); }

// set_panel (MAIN.S:2263): write the 128 window-plane name words of
// the panel layout (the source reads from panel+4 — two words in,
// past the $0020/$000C header — biasing each by pan_off + the
// priority bit) through the frame slice's PanelWrite hook. The
// layout's tile-0 cells are the score-box and meter interiors,
// which the original shows black; tile 0 is a transparent pattern,
// so write the opaque blank (pblnk) there instead of letting the
// backdrop show through.
void SetPanel(EnemyWorld& w) {
  const uint16_t* layout = PanelLayout(w);
  if (layout == nullptr) return;
  for (int i = 0; i < 128; ++i) {
    const uint16_t word = layout[i + 2];
    PanelWrite(w, i,
               word == 0x4000
                   ? static_cast<uint16_t>(36 + kPanOff + 0x8000 + 0x2000)
                   : static_cast<uint16_t>(word + kPanOff + 0x8000));
  }
}

// dig1 (MAIN.S:2728): one hex digit as a panel name word.
void Dig1(EnemyWorld& w, int cell, int nibble) {
  PanelWrite(w, cell,
             static_cast<uint16_t>(kHexBase + 0x8000 + kCp3 +
                                   (nibble & 0xF)));
}

// digit (MAIN.S:2720): one byte as two hex digits.
void Digit(EnemyWorld& w, int cell, int byte) {
  Dig1(w, cell, (byte >> 4) & 0xF);
  Dig1(w, cell + 1, byte & 0xF);
}

// hex_print_b (MAIN.S:2690): byte at a panel byte address.
void HexPrintB(EnemyWorld& w, int addr, int value) {
  Digit(w, (addr - kPanDbase) / 2, value & 0xFF);
}

// hex_print_w (MAIN.S:2695): word at a panel byte address.
void HexPrintW(EnemyWorld& w, int addr, int value) {
  const int cell = (addr - kPanDbase) / 2;
  Digit(w, cell, (value >> 8) & 0xFF);
  Digit(w, cell + 2, value & 0xFF);
}

// numbers (MAIN.S:2548): the debug readout (only called from
// v_blank's debug block). QUIRK: everything after the first rts —
// a second, larger readout — is unreachable dead code and is not
// ported.
void Numbers(EnemyWorld& w) {
  if (w.plr < 0) return;
  HexPrintW(w, kNPanDbase + 0, w.ob.ypos[w.plr] - 0x80);
  HexPrintW(w, kNPanDbase + 10, w.ob.feet[w.plr] - 0x80);
  HexPrintW(w, kNPanDbase + 20, w.pixY);
  HexPrintW(w, kNPanDbase + 30, w.mapYP);
  HexPrintW(w, kNPanDbase + 40, w.mapYB);
  HexPrintW(w, kNPanDbase + 50, w.plrY);
  HexPrintW(w, kNPanDbase + 64, w.pixYB);
}

// ==================================================================
// Special background parallax (spesh_fx + fx1-fx8, MAIN.S:2853-2990)

namespace {

// serv_scrl_ab_x (MAIN.S:2988): store the packed x scroll — as one
// longword when full_scroll is set, else fill the 208-entry
// per-line table.
void ServScrlAbX(EnemyWorld& w, uint32_t d0) {
  // The per-line fill starts at pix_x_copy itself, so the
  // packed copy always holds d0.
  w.pixXCopy = static_cast<int32_t>(d0);
  if (w.fullScroll != 0) return;
  for (int i = 0; i < 208; ++i) w.scrlBTabX[i] = static_cast<int32_t>(d0);
}

// serv_scrl_ab_y (MAIN.S:2998): the y variant is a plain store
// (only the x variant tests full_scroll).
void ServScrlAbY(EnemyWorld& w, uint32_t d0) {
  w.pixYCopy = static_cast<int32_t>(d0);
}

// fx1 (MAIN.S:2873): quarter parallax on both axes (the index-0
// entry; not itself a function-map row).
void Fx1(EnemyWorld& w) {
  const uint16_t py = static_cast<uint16_t>(w.pixY);
  w.pixYB = static_cast<int16_t>(py >> 2);
  ServScrlAbY(w, (static_cast<uint32_t>(py) << 16) | (py >> 2));
  const uint16_t px = static_cast<uint16_t>(w.pixX);
  w.pixXB = static_cast<int16_t>(px >> 2);
  ServScrlAbX(w, (static_cast<uint32_t>(px) << 16) | (px >> 2));
}

// fx2 (MAIN.S:2888): half parallax on both axes.
void Fx2(EnemyWorld& w) {
  const uint16_t px = static_cast<uint16_t>(w.pixX);
  w.pixXB = static_cast<int16_t>(px >> 1);
  ServScrlAbX(w, (static_cast<uint32_t>(px) << 16) | (px >> 1));
  const uint16_t py = static_cast<uint16_t>(w.pixY);
  w.pixYB = static_cast<int16_t>(py >> 1);
  ServScrlAbY(w, (static_cast<uint32_t>(py) << 16) | (py >> 1));
}

// fx3 (MAIN.S:2903): no parallax — B tracks A 1:1.
void Fx3(EnemyWorld& w) {
  const uint16_t px = static_cast<uint16_t>(w.pixX);
  w.pixXB = w.pixX;
  ServScrlAbX(w, (static_cast<uint32_t>(px) << 16) | px);
  const uint16_t py = static_cast<uint16_t>(w.pixY);
  w.pixYB = w.pixY;
  ServScrlAbY(w, (static_cast<uint32_t>(py) << 16) | py);
}

// fx4 (MAIN.S:2916, the avalanche levels): does NOT recompute
// pix_x_b/pix_y_b — the boss-driven offsets are ADDED into the
// scroll copies only.
void Fx4(EnemyWorld& w) {
  const uint16_t px = static_cast<uint16_t>(w.pixX);
  const uint16_t bx = static_cast<uint16_t>(w.pixXB);
  ServScrlAbX(w, (static_cast<uint32_t>(px) << 16) |
                     static_cast<uint16_t>(px + bx));
  const uint16_t py = static_cast<uint16_t>(w.pixY);
  const uint16_t by = static_cast<uint16_t>(w.pixYB);
  ServScrlAbY(w, (static_cast<uint32_t>(py) << 16) |
                     static_cast<uint16_t>(py + by));
}

// fx5 (MAIN.S:2928): x half parallax; y is pix_y/24 (divu — the
// quotient becomes pix_y_b and the packed copy's low word).
void Fx5(EnemyWorld& w) {
  const uint16_t px = static_cast<uint16_t>(w.pixX);
  w.pixXB = static_cast<int16_t>(px >> 1);
  ServScrlAbX(w, (static_cast<uint32_t>(px) << 16) | (px >> 1));
  const uint32_t py = static_cast<uint16_t>(w.pixY);
  const uint16_t quot = static_cast<uint16_t>(py / 24);
  w.pixYB = static_cast<int16_t>(quot);
  ServScrlAbY(w, (py << 16) | quot);
}

// fx6 (MAIN.S:2945, level 7.1): fixed offsets — B sits at
// (+0x10, -0x20) from A.
void Fx6(EnemyWorld& w) {
  const uint16_t px = static_cast<uint16_t>(w.pixX);
  const uint16_t bx = static_cast<uint16_t>(px + 0x10);
  w.pixXB = static_cast<int16_t>(bx);
  ServScrlAbX(w, (static_cast<uint32_t>(px) << 16) | bx);
  const uint16_t py = static_cast<uint16_t>(w.pixY);
  const uint16_t by = static_cast<uint16_t>(py - 0x20);
  w.pixYB = static_cast<int16_t>(by);
  ServScrlAbY(w, (static_cast<uint32_t>(py) << 16) | by);
}

// fx7 (MAIN.S:2960, the big vertical level): x half parallax;
// pix_y_b pinned at -0x10 (the packed copy keeps -0x10 in its low
// word after the swaps).
void Fx7(EnemyWorld& w) {
  const uint16_t px = static_cast<uint16_t>(w.pixX);
  w.pixXB = static_cast<int16_t>(px >> 1);
  ServScrlAbX(w, (static_cast<uint32_t>(px) << 16) | (px >> 1));
  const uint16_t py = static_cast<uint16_t>(w.pixY);
  w.pixYB = -0x10;
  ServScrlAbY(w, (static_cast<uint32_t>(py) << 16) | 0xFFF0);
}

// fx8 (MAIN.S:2975, the chopper level): the boss-driven
// pix_x_b/pix_y_b are copied through unchanged.
void Fx8(EnemyWorld& w) {
  const uint16_t px = static_cast<uint16_t>(w.pixX);
  const uint16_t bx = static_cast<uint16_t>(w.pixXB);
  ServScrlAbX(w, (static_cast<uint32_t>(px) << 16) | bx);
  const uint16_t py = static_cast<uint16_t>(w.pixY);
  const uint16_t by = static_cast<uint16_t>(w.pixYB);
  ServScrlAbY(w, (static_cast<uint32_t>(py) << 16) | by);
}

}  // namespace

// spesh_fx (MAIN.S:2862): dispatch on b_fx_num through fx_v.
// (b_fx_num is set by the slev routines and by nr22; values above 7
// would read past fx_v in the original — the port no-ops them.)
void SpeshFx(EnemyWorld& w) {
  switch (w.bFxNum) {
    case 0: Fx1(w); break;
    case 1: Fx2(w); break;
    case 2: Fx3(w); break;
    case 3: Fx4(w); break;
    case 4: Fx5(w); break;
    case 5: Fx6(w); break;
    case 6: Fx7(w); break;
    case 7: Fx8(w); break;
    default: break;
  }
}

// ==================================================================
// Palette cycling + character animation (MAIN.S:2939-3170)

// tst_cycles (MAIN.S:3246): level 3 only — pick cyc_num from the
// pix_x band, and on a band change recolour palette words 13-15
// (the rcol_lv2 write).
void TstCycles(EnemyWorld& w) {
  if (w.levnum != 3) return;
  int band = -1;  // -1: below the lowest threshold, cyc_num kept
  if (w.pixX > 0x3B60) band = 0;  // bgt: strict
  else if (w.pixX > 0x38A0) band = 1;
  else if (w.pixX > 0x3640) band = 2;
  else if (w.pixX > 0x3400) band = 3;
  else if (w.pixX > 0x2A80) band = 4;
  else if (w.pixX > 0x2800) band = 5;
  if (band < 0) return;  // QUIRK: cyc_num left stale, no recolour
  w.cycNum = static_cast<uint8_t>((band % 2 == 0) ? 2 : 1);
  if (band == w.lastRcol) return;
  w.lastRcol = static_cast<int16_t>(band);
  w.pal1[13] = 0x0A40;
  w.pal1[14] = 0x0C60;
  w.pal1[15] = 0x0E80;
}

// col_cycle (MAIN.S:3285): rotate the cyc_num palette range by one
// colour every cyc_dela frames. cyc_del counts down first; the
// shipped direction table is all "backward" (the forward path
// exists in the source but no shipped cycle uses it).
void ColCycle(EnemyWorld& w) {
  const int n = w.cycNum;
  if (n <= 0 || n > 3) return;
  if (w.cycDel != 0) {
    w.cycDel = static_cast<uint8_t>(w.cycDel - 1);
    return;
  }
  w.cycDel = static_cast<uint8_t>(kCycDela[n]);
  const int base = kCycPalBank[n] * 16;
  const int first = kCyc1st[n];
  const int last = kCyc2nd[n];
  if (kCycDir[n] == 0) {  // .backward: first -> last
    const uint16_t save = w.pal1[base + first];
    for (int i = first; i < last; ++i)
      w.pal1[base + i] = w.pal1[base + i + 1];
    w.pal1[base + last] = save;
  } else {  // .forward: last -> first
    const uint16_t save = w.pal1[base + last];
    for (int i = last; i > first; --i)
      w.pal1[base + i] = w.pal1[base + i - 1];
    w.pal1[base + first] = save;
  }
}

// col_anim (MAIN.S:3374): step the can_num character-colour
// sequence — per slot, count down can_del; on zero reload it, write
// the next can_tab colour (shifted <<1, the port keeps palette
// words in Genesis format like frame.cpp's SetPalette) and advance
// can_dex; a negative table entry wraps the slot's dex to 0.
// (can_num is never set nonzero by the shipped game — the slev
// routines all zero it — so this is dead in practice, ported whole.)
void ColAnim(EnemyWorld& w) {
  const int16_t* seq = nullptr;
  if (w.canNum == 1) seq = kCanSeq1;
  else if (w.canNum == 2) seq = kCanSeq2;
  else return;
  for (int slot = 0; seq[slot] >= 0; ++slot) {
    const int s = seq[slot];
    if (w.canDel[s] != 0) {
      w.canDel[s] = static_cast<uint8_t>(w.canDel[s] - 1);
      continue;
    }
    w.canDel[s] = static_cast<uint8_t>(kCanCnt[s]);
    const int dex = w.canDex[s];
    const int16_t value = kCanTab[kCanOff[s] + dex];
    if (value < 0) {
      w.canDex[s] = 0;
      continue;
    }
    w.pal1[kCanPalBank[s] * 16 + kCanCol[s]] =
        static_cast<uint16_t>(value << 1);
    w.canDex[s] = static_cast<uint8_t>(dex + 1);
  }
}

// anim_chars (MAIN.S:3170): the char_an_num tile-animation sets —
// per channel, count down canim_del; on zero reload it and upload
// the channel's next tile (canim_dex walks the -1-terminated list,
// wrapping to 0). Uploads go through the UploadAnimTile hook.
// (char_an_num is likewise never enabled by the shipped slev set.)
void AnimChars(EnemyWorld& w) {
  if (w.charAnNum < 0 || w.charAnNum >= 5) return;
  const AnimSet& set = kAnimSets[w.charAnNum];
  if (set.dests == nullptr) return;
  for (int ch = 0; ch < set.channels; ++ch) {
    if (w.canimDel[ch] != 0) {
      w.canimDel[ch] = static_cast<uint8_t>(w.canimDel[ch] - 1);
      continue;
    }
    w.canimDel[ch] = static_cast<uint8_t>(set.delays[ch]);
    const int16_t tile = set.seqs[ch][w.canimDex[ch]];
    if (tile < 0) {
      w.canimDex[ch] = 0;
      continue;
    }
    UploadAnimTile(w, set.dests[ch], tile);
    w.canimDex[ch] = static_cast<uint8_t>(w.canimDex[ch] + 1);
  }
}

}  // namespace openstallone
