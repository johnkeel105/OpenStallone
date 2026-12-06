// OpenStallone — frame loop, scrolling/streaming and HUD (GAME.S).
//
// This is a NEW file, game/frame.cpp (see NOTES.md for why it is not
// appended to enemies.cpp). It ports the per-frame camera, the map
// streaming that keeps plane A populated around the camera, the
// object sort + hardware sprite build, and the window-plane panel
// (score, energy meters, lives, boss face panel).
//
// Raw VDP/DMA mechanics are NOT modelled: expanded edge strips and
// panel name words leave through the BlitEdge / PanelWrite /
// UploadFaceTiles / UploadDynTiles hooks, and the frmdat frame
// geometry tables come through PlrFrmInfo / NmeFrmInfo until that
// static data is extracted. Everything else — scroll decisions,
// camera clamps, meter state, sort order, sprite splitting — is the
// game's own logic and is ported faithfully, quirks included.

#include "enemies.h"

#include <cstdint>

namespace openstallone {
namespace {

// ---------------------------------------------------------------------
// Constants (source refs in CLIFHANG.S / GAME.S / MAIN.S)
// ---------------------------------------------------------------------

// Scroll boxes (GAME.S, by p_lft_rte): compared against plr_x/plr_y,
// which carry the +$80 object coordinate bias.
constexpr int kLftBox = 0x80 + 0x88 - 8;   // $100
constexpr int kRteBox = 0x80 + 0x88 + 8;   // $110
constexpr int kUpBox = 0x80 + 120;         // $F8
constexpr int kDnBox = 0x80 + 140;         // $108

// Panel (window plane) constants (CLIFHANG.S:364-383, 3003-3006).
constexpr int kPanDbase = 0xD000;          // pan_dbase
constexpr int kPanOff = 0x780;             // pan_off = pan_cbase/32
constexpr int kCp1 = 0x0000, kCp2 = 0x2000, kCp3 = 0x4000, kCp4 = 0x6000;
// Derived name-word bases (GAME.S:4224-4230): tile + pan_off + the
// $8000 priority bit + palette bits. These ARE Sarah 2D name words.
constexpr int kPblnk = 36 + kPanOff + 0x8000 + kCp2;      // blank
constexpr int kDigBase = 73 + kPanOff + 0x8000 + kCp3;    // score digits
constexpr int kMetBase = 28 + kPanOff + 0x8000 + kCp2;    // meter cell
constexpr int kP029Base = 63 + kPanOff + 0x8000 + kCp3;   // 0-9 (lives)
constexpr int kPa2zBase = 37 + kPanOff + 0x8000 + kCp3;   // a-z letters

constexpr int kFullSafe = 1;   // DETECT.S full_safe attribute

uint16_t Be16(const uint8_t* p, size_t off) {
  return static_cast<uint16_t>((p[off] << 8) | p[off + 1]);
}

// ---------------------------------------------------------------------
// dobbs: split a (w x d)-cell picture into hardware sprites of at most
// 4x4 cells (GAME.S:5121). Emits into w.sprtAttr at w.sprind; each
// sprite links to the next via w.linker. sdefCnt is the running tile
// offset inside the picture; attrOff is the name-word base (tile base
// + palette + priority). The original has no sprite-count check; the
// port stops at the 80-entry table rather than corrupting memory.
// ---------------------------------------------------------------------
struct FrameScratch {
  int obX = 0, obY = 0;
  int sdefCnt = 0;
  int attrOff = 0;
  bool hflip = false, vflip = false;
};

// Sprite size field tables (GAME.S size_x_tab / size_y_tab).
constexpr uint8_t kSizeX[5] = {0, 0, 4, 8, 12};
constexpr uint8_t kSizeY[5] = {0, 0, 1, 2, 3};

void EmitSprite(EnemyWorld& w, FrameScratch& s, int x, int y, int wc,
                int dc) {
  if (w.sprind >= 80) return;
  EnemyWorld::BuiltSprite& sp = w.sprtAttr[w.sprind];
  sp.y = static_cast<int16_t>(y);
  sp.size = static_cast<uint8_t>(kSizeX[wc] | kSizeY[dc]);
  sp.link = w.linker;
  sp.attr = static_cast<uint16_t>(s.sdefCnt + s.attrOff);
  sp.x = static_cast<int16_t>(x);
  ++w.sprind;
  ++w.linker;
  s.sdefCnt += wc * dc;
}

// One horizontal strip of a wide picture (the .w4l loop): 4-wide
// chunks, then a tail single. x steps mirror when hflip is set.
void DobbsWide(EnemyWorld& w, FrameScratch& s, int x, int y, int wc,
               int dc) {
  while (true) {
    if (wc < 4) {
      EmitSprite(w, s, x, y, wc, dc);
      return;
    }
    EmitSprite(w, s, x, y, 4, dc);
    wc -= 4;
    if (wc == 0) return;
    if (!s.hflip)
      x += 32;
    else if (wc >= 4)
      x -= 32;
    else
      x -= wc * 8;
  }
}

// Wide mode on maps narrower than the 400px view
// (Tyler, 2026-12-04): the map is centered instead of
// showing outside the level. Present applies the same
// shift to the plane scrolls.
int NarrowShift(EnemyWorld& w) {
  if (!w.widescreenOpt) return 0;
  if (w.levnum == 14) return 72;  // Qualen arena: classic 256 centered
  if (w.mapWideBytes <= 0) return 0;
  const int mw = (w.mapWideBytes / 2) * 16;
  if (mw >= 400) return 0;
  // +16 is the scroll bias (the view starts at mapXP+16).
  // Without it the centered window hangs 16px off the map
  // and the right edge shows the next row's tiles.
  return (400 - mw) / 2 + 16;
}

void Dobbs(EnemyWorld& w, FrameScratch& s, int wc, int dc) {
  s.obX += NarrowShift(w);
  const int x0 = s.obX, y0 = s.obY;
  if (wc <= 4 && dc <= 4) {          // .single
    EmitSprite(w, s, x0, y0, wc, dc);
    return;
  }
  if (wc <= 4) {                     // .deep4: vertical 4-deep chunks
    int y = y0, d = dc;
    while (true) {
      if (d < 4) {
        EmitSprite(w, s, x0, y, wc, d);
        return;
      }
      EmitSprite(w, s, x0, y, wc, 4);
      d -= 4;
      if (d == 0) return;
      if (!s.vflip)
        y += 32;
      else if (d >= 4)
        y -= 32;
      else
        y -= d * 8;
    }
  }
  if (dc <= 4) {                     // .w4l
    DobbsWide(w, s, x0, y0, wc, dc);
    return;
  }
  // .wd4: both over 4 — horizontal strips of depth 4, each strip run
  // through the wide logic; the final short strip drops to DobbsWide
  // with the remaining depth.
  int x = x0, y = y0, wd = wc, d = dc;
  while (true) {
    if (wd != 0) {
      if (wd >= 4) {
        EmitSprite(w, s, x, y, 4, 4);
        wd -= 4;
        if (!s.hflip)
          x += 32;
        else if (wd >= 4)
          x -= 32;
        else
          x -= wd * 8;
        continue;
      }
      EmitSprite(w, s, x, y, wd, 4);  // row tail single
    }
    // .1: advance to the next strip.
    wd = wc;
    x = x0;
    d -= 4;
    if (s.vflip) {
      if (d >= 4)
        y -= 32;
      else
        y -= d * 8;
    } else {
      y += 32;
    }
    if (d == 0) return;
    if (d < 4) {
      DobbsWide(w, s, x0, y, wc, d);
      return;
    }
  }
}

// The dynamic (Flown) frame tables built by DnldDyna.
bool DynFrmInfo(const EnemyWorld& w, int frm, int& wc, int& dc,
                int& sdef, int& pals) {
  if (frm < 0 || frm >= w.dynFrameCount || frm >= EnemyWorld::kMaxDynFrames)
    return false;
  wc = w.frmDims[frm * 2];
  dc = w.frmDims[frm * 2 + 1];
  sdef = w.frmOffs[frm];
  pals = w.frmPals[frm];
  return true;
}

// Which frmdat table a declared type draws from (frame's switch,
// GAME.S:4920-5033). Unlisted types draw nothing at all.
int NmeFrmTableFor(int declaredType) {
  switch (static_cast<ActorType>(declaredType)) {
    case ActorType::KungFu: return kFrmKfu;
    case ActorType::Rifleman: return kFrmRfl;
    case ActorType::Dynaman: return kFrmDyn;
    case ActorType::Explosion: return kFrmExp;
    case ActorType::Knifeman1: return kFrmKnf;
    case ActorType::Knifeman2: return kFrmKnf;
    case ActorType::Rockman: return kFrmRok;
    case ActorType::Rockpile: return kFrmRok;
    case ActorType::Uziman: return kFrmUzi;
    case ActorType::Enemy: return kFrmUzi;
    case ActorType::Campfire: return kFrmCmp;
    case ActorType::Strongman: return kFrmStr;
    case ActorType::Boxer: return kFrmBox;
    case ActorType::Judo: return kFrmJud;
    case ActorType::Qualen: return kFrmQua;
    case ActorType::Travers: return kFrmTra;
    case ActorType::Rifleman2: return kFrmRfl;
    case ActorType::Log: return kFrmLog;
    case ActorType::Log2: return kFrmLog;
    case ActorType::Bat: return kFrmBat;
    case ActorType::Chopper: return kFrmRot;
    case ActorType::Choprfl: return kFrmRfl;
    case ActorType::Strngboss: return kFrmStr;
    case ActorType::Kfuboss: return kFrmKfu;
    case ActorType::Boxboss: return kFrmBox;
    default: return -1;
  }
}

}  // namespace

// =====================================================================
// Scroll camera (GAME.S scrolly/scrolly2 + mv_*)
// =====================================================================

// Wide right limit. The sampler starts at mapXP+16
// (pix_x = 0x3FF0 - mapXP), so a 400px view covers
// map pixels [mapXP+16, mapXP+416). Long levels keep
// the classic right edge (rteLim - 144). Short levels
// stop at the map edge, which is mw-416 — mw-400 left
// a 16px column of the next map row on screen.
int WideRteLim(const EnemyWorld& w) {
  if (!w.WideStream()) return w.rteLim;
  const int mw = w.mapWideBytes > 0 ? (w.mapWideBytes / 2) * 16 : 0;
  const int mapLim = mw >= 416 ? mw - 416 : 0;
  int lim = w.rteLim - 144;
  if (w.rteLim < 144 && mw > 0) lim = mapLim;
  if (lim < 0) lim = 0;
  if (mw >= 416 && lim > mapLim) lim = mapLim;
  return lim;
}

void PinWideCamera(EnemyWorld& w) {
  if (!w.WideStream()) return;
  const int lim = WideRteLim(w);
  if (w.mapXP <= lim) return;
  w.mapXP = static_cast<int16_t>(lim);
  w.pixX = static_cast<int16_t>(0x3FF0 - lim);
}

// mv_rte (GAME.S:1522): ask for a right scroll, unless a scroll lock
// holds this side. At the level's right limit the camera pins and
// pix_x is recomputed from the limit instead.
void MvRte(EnemyWorld& w) {
  if (w.lockRight || w.tlockRight) return;
  // Wide mode (Tyler, 2026-12-04): the camera's right
  // limit pulls back by the extra view width so the
  // level end frames the same; scroll locks above are
  // untouched, so ambush pauses stay put.
  const int rteLim = WideRteLim(w);
  if (rteLim > w.mapXP) {
    w.rteFlg = 0xFF;
    w.movingRight = 0xFF;
    if (w.plrXSpd == 0) w.plrXSpd = 2;
  } else {
    // A pin that teleports the camera (level start
    // past the wide limit, sweep D5) re-streams the
    // plane at the new position.
    const bool teleported = rteLim < w.mapXP - 16;
    w.mapXP = static_cast<int16_t>(rteLim);
    w.pixX = static_cast<int16_t>(0x3FF0 - rteLim);
    if (teleported) UnzipScrlA(w);
  }
}

// mv_lft (GAME.S:1542).
void MvLft(EnemyWorld& w) {
  if (w.lockLeft || w.tlockLeft) return;
  if (w.lftLim < w.mapXP) {
    w.lftFlg = 0xFF;
    w.movingLeft = 0xFF;
    if (w.plrXSpd == 0) w.plrXSpd = 2;
  } else {
    w.mapXP = w.lftLim;
    w.pixX = -0x10;
  }
}

// mv_dn (GAME.S:1559).
void MvDn(EnemyWorld& w) {
  if (w.lockDown || w.tlockDown) return;
  if (w.botLim > w.mapYP) {
    w.dnFlg = 0xFF;
    w.movingDown = 0xFF;
    if (w.plrYSpd == 0) w.plrYSpd = 2;
  } else {
    w.mapYP = w.botLim;
    w.pixY = static_cast<int16_t>(w.botLim + 0x18);
  }
}

// mv_up (GAME.S:1578; no row in the function map).
void MvUp(EnemyWorld& w) {
  if (w.lockUp || w.tlockUp) return;
  if (w.topLim < w.mapYP) {
    w.upFlg = 0xFF;
    w.movingUp = 0xFF;
    if (w.plrYSpd == 0) w.plrYSpd = 2;
  } else {
    w.mapYP = w.topLim;
    w.pixY = 0x18;
  }
}

// scrolly2 (GAME.S:643): the camera decision. Three threshold sets:
// avalanche levels chase harder, ladder climbing looks further down,
// and the normal set skips the up test entirely on level 10.
void Scrolly2(EnemyWorld& w) {
  if (w.disabScroll) return;
  int dnThresh, upThresh;
  bool skipUp = false;
  if (w.avaFlg) {
    dnThresh = kDnBox + 0x18;
    upThresh = kUpBox + 0x18;
  } else if (w.onLaddFlg) {
    dnThresh = kDnBox + 0x40;
    upThresh = kUpBox + 0x50;
  } else {
    dnThresh = kDnBox + 0x10;
    upThresh = kUpBox + 0x10;
    skipUp = (w.levnum == 10);
  }
  if (w.plrX > kRteBox)
    MvRte(w);
  else if (w.plrX < kLftBox)
    MvLft(w);
  if (w.plrY > dnThresh)
    MvDn(w);
  else if (!skipUp && w.plrY < upThresh)
    MvUp(w);
}

// Consumes control()'s tail selector: 0 = scrolly (feet update, then
// the camera), 2 = scrolly2 (camera only). GAME.S:641-643.
void ScrollTail(EnemyWorld& w, int tail) {
  if (tail == 3) return;  // branched-in make_jump: no scroll decision
  if (tail == 0 && w.plr >= 0) ModFeet(w, w.plr);
  Scrolly2(w);
}

// =====================================================================
// service_scroll + the per-pixel movers (GAME.S:5975-6020, 6195-6235)
// =====================================================================

// The move loops run a 16-bit count of steps; each step shifts the
// pixel scroll and the map position by one and re-tests whether a
// fresh map edge needs streaming.
void MoveLeft(EnemyWorld& w) {
  for (uint16_t n = static_cast<uint16_t>(w.xSpeed); n != 0; --n) {
    ++w.pixX;
    if (--w.mapXP < 0) w.mapXP = 0;
    TstUnzipLft(w);
  }
}

void MoveRight(EnemyWorld& w) {
  for (uint16_t n = static_cast<uint16_t>(w.xSpeed); n != 0; --n) {
    --w.pixX;
    ++w.avaAx;  // ava_a_x tracks plane A's rightward anchor
    ++w.mapXP;
    TstUnzipRte(w);
  }
}

void MoveUp(EnemyWorld& w) {
  for (uint16_t n = static_cast<uint16_t>(w.ySpeed); n != 0; --n) {
    --w.pixY;
    if (--w.mapYP < 0) w.mapYP = 0;
    TstUnzipTop(w);
  }
}

void MoveDown(EnemyWorld& w) {
  for (uint16_t n = static_cast<uint16_t>(w.ySpeed); n != 0; --n) {
    ++w.pixY;
    // The original's clamp here is dead code for any sane map_y_p
    // (adding 1 to a word only goes "negative" past $7FFF, where it
    // would reset map_y_p to 0 — kept for fidelity).
    uint16_t v = static_cast<uint16_t>(w.mapYP) + 1;
    w.mapYP = static_cast<int16_t>(v);
    if (w.mapYP < 0) w.mapYP = 0;
    TstUnzipBot(w);
  }
}

// The *2 movers scroll by the player-carry nudges only (used while
// riding lifts; called from MAIN.S, not from service_scroll).
void MoveLeft2(EnemyWorld& w) {
  const int16_t save = w.xSpeed;
  w.xSpeed = w.pixXModL;
  MoveLeft(w);
  w.xSpeed = save;
}

void MoveRight2(EnemyWorld& w) {
  const int16_t save = w.xSpeed;
  w.xSpeed = w.pixXModR;
  MoveRight(w);
  w.xSpeed = save;
}

void MoveUp2(EnemyWorld& w) {
  const int16_t save = w.ySpeed;
  w.ySpeed = w.pixYModU;
  MoveUp(w);
  w.ySpeed = save;
}

void MoveDown2(EnemyWorld& w) {
  const int16_t save = w.ySpeed;
  w.ySpeed = w.pixYModD;
  MoveDown(w);
  w.ySpeed = save;
}

// service_scroll (GAME.S:5975): called from ob_control right after
// control() for the player object. Left beats right, up beats down;
// the request flags are cleared with one longword write at the end.
void ServiceScroll(EnemyWorld& w) {
  w.movedRte = w.movedLft = w.movedUp = w.movedDn = 0;  // clr.l moved_rte
  w.ySpeed = static_cast<int16_t>(w.plrYSpd + w.pixYModU + w.pixYModD);
  w.xSpeed = static_cast<int16_t>(w.plrXSpd + w.pixXModL + w.pixXModR);
  if (w.lftFlg)
    MoveLeft(w);
  else if (w.rteFlg)
    MoveRight(w);
  if (w.upFlg)
    MoveUp(w);
  else if (w.dnFlg)
    MoveDown(w);
  w.upFlg = w.dnFlg = w.lftFlg = w.rteFlg = 0;  // clr.l up_flg
}

// =====================================================================
// Map streaming (GAME.S:6022-6445)
// =====================================================================

// work_map_pos (GAME.S:6354): pixel map position -> block position.
// Returns the byte offset of that block in the map buffer (the
// original walks mapline_tab row pointers; the port's map is uniform
// rows of mapWideBytes, which is the same address).
int WorkMapPos(EnemyWorld& w) {
  w.mapXB = static_cast<int16_t>(w.mapXP >> 4);
  w.mapYB = static_cast<int16_t>(w.mapYP >> 4);
  return w.mapYB * w.mapWideBytes + w.mapXB * 2;
}

// unzip_lr_edge (GAME.S:6131): expand one block column (16 blocks)
// into a 64-word strip. Column-major: block k's four name words land
// at [2k], [2k+32], [2k+1], [2k+33] — the two cell columns of the
// strip, 32 words apart, matching the DMA's row-step upload.
void UnzipLrEdge(EnemyWorld& w, int mapOff, uint16_t* edge) {
  // Wide mode streams columns past narrow maps; a
  // column beyond the map row reads as blank instead
  // of wrapping into the next row (Tyler, 2026-12-04).
  // Negative offsets read as blank (sweep D9,
  // 2026-12-05): the row test alone passes them when
  // mapYB is 0, reading before the map buffer.
  if (w.mapBuff == nullptr || w.blockBuffA == nullptr || mapOff < 0 ||
      (w.mapWideBytes > 0 && mapOff / w.mapWideBytes != w.mapYB)) {
    for (int k = 0; k < 64; ++k) edge[k] = kEmptyName;
    return;
  }
  for (int k = 0; k < 16; ++k) {
    const uint8_t* blk = w.blockBuffA + Be16(w.mapBuff, mapOff);
    edge[2 * k] = Be16(blk, 0);       // top-left
    edge[2 * k + 32] = Be16(blk, 2);  // top-right
    edge[2 * k + 1] = Be16(blk, 4);   // bottom-left
    edge[2 * k + 33] = Be16(blk, 6);  // bottom-right
    mapOff += w.mapWideBytes;
  }
}

// unzip_tb_edge (GAME.S:6145): expand one block row (22 blocks) into
// an 88-word strip: top cell row in words [0..43], bottom row in
// [44..87].
void UnzipTbEdge(EnemyWorld& w, int mapOff, uint16_t* edge) {
  // Wide mode (Tyler, 2026-12-04): the top/bottom strips
  // span 31 blocks so the wide view's right edge is
  // streamed, not stale.
  const int blocks = w.WideStream() ? 31 : 22;
  if (w.mapBuff == nullptr || w.blockBuffA == nullptr || mapOff < 0) {
    for (int k = 0; k < 4 * blocks; ++k) edge[k] = kEmptyName;
    return;
  }
  const int row = w.mapWideBytes > 0 ? mapOff / w.mapWideBytes : 0;
  const int colByte = mapOff - row * w.mapWideBytes;
  for (int k = 0; k < blocks; ++k) {
    if (w.mapWideBytes > 0 && colByte + 2 * k >= w.mapWideBytes) {
      edge[2 * k] = edge[2 * k + 1] = kEmptyName;
      edge[2 * blocks + 2 * k] = edge[2 * blocks + 2 * k + 1] = kEmptyName;
      mapOff += 2;
      continue;
    }
    const uint8_t* blk = w.blockBuffA + Be16(w.mapBuff, mapOff);
    edge[2 * k] = Be16(blk, 0);
    edge[2 * k + 1] = Be16(blk, 2);
    edge[2 * blocks + 2 * k] = Be16(blk, 4);
    edge[2 * blocks + 2 * k + 1] = Be16(blk, 6);
    mapOff += 2;
  }
}

// ybase (GAME.S, by mod_lr_addrs): plane A nametable row addresses
// for the 16 block rows of the 64x32-cell plane. Note the rotation:
// rows 14/15 wrap to $C000/$C100.
constexpr uint16_t kYBase[16] = {0xC200, 0xC300, 0xC400, 0xC500,
                                 0xC600, 0xC700, 0xC800, 0xC900,
                                 0xCA00, 0xCB00, 0xCC00, 0xCD00,
                                 0xCE00, 0xCF00, 0xC000, 0xC100};

// tst_unzip_lft / unzip_left (GAME.S:6022/6025): a new left edge is
// needed each time the map crosses a block boundary.
void TstUnzipLft(EnemyWorld& w) {
  if ((w.mapXP & 0xF) == 0) UnzipLeft(w);
}

void UnzipLeft(EnemyWorld& w) {
  const int off = WorkMapPos(w);
  UnzipLrEdge(w, off, w.lEdge);
  ModLrAddrs(w);
  w.blitLft = 0xFF;
  w.blitRte = 0;
  w.movedLft = 0xFF;
  w.movedRte = 0;
}

// tst_unzip_rte / unzip_right (GAME.S:6051/6054): the right edge is
// expanded from 21 blocks right of the map position.
void TstUnzipRte(EnemyWorld& w) {
  if ((w.mapXP & 0xF) == 0) UnzipRight(w);
}

void UnzipRight(EnemyWorld& w) {
  // Wide mode: the right edge streams from 30 blocks
  // out so the 400px view never shows stale columns.
  const int off = WorkMapPos(w) + (w.WideStream() ? 30 : 21) * 2;
  UnzipLrEdge(w, off, w.rEdge);
  ModLrAddrs(w);
  w.blitRte = 0xFF;
  w.blitLft = 0;
  w.movedRte = 0xFF;
  w.movedLft = 0;
}

// tst_unzip_top / unzip_top (GAME.S:6082/6085).
void TstUnzipTop(EnemyWorld& w) {
  if ((w.mapYP & 0xF) == 0) UnzipTop(w);
}

void UnzipTop(EnemyWorld& w) {
  const int off = WorkMapPos(w);
  UnzipTbEdge(w, off, w.tEdge);
  ModTbAddrs(w);
  w.blitTop = 0xFF;
  w.blitBot = 0;
  w.movedUp = 0xFF;
  w.movedDn = 0;
}

// tst_unzip_bot / unzip_bottom (GAME.S:6112): the bottom edge is
// expanded from 15 block rows down.
void TstUnzipBot(EnemyWorld& w) {
  if ((w.mapYP & 0xF) == 0) UnzipBottom(w);
}

void UnzipBottom(EnemyWorld& w) {
  const int off = WorkMapPos(w) + w.mapWideBytes * 15;
  UnzipTbEdge(w, off, w.bEdge);
  ModTbAddrs(w);
  w.blitBot = 0xFF;
  w.blitTop = 0;
  w.movedDn = 0xFF;
  w.movedUp = 0;
}

// dml (GAME.S:6242): the unflagged left-strip upload; unzip_scrl_a
// calls it directly per column. dma_lft (GAME.S:6240) is dml behind
// the blit flag. The upload itself is the BlitEdge hook.
void Dml(EnemyWorld& w) {
  BlitEdge(w, w.lEdge, true, w.lEdgeAddr1, w.lEdgeAddr2);
}

void DmaLft(EnemyWorld& w) {
  if (!w.blitLft) return;
  Dml(w);
  w.blitLft = 0;
}

// dma_rte (GAME.S:6258).
void DmaRte(EnemyWorld& w) {
  if (!w.blitRte) return;
  BlitEdge(w, w.rEdge, true, w.rEdgeAddr1, w.rEdgeAddr2);
  w.blitRte = 0;
}

// dma_top (GAME.S:6276).
void DmaTop(EnemyWorld& w) {
  if (!w.blitTop) return;
  BlitEdge(w, w.tEdge, false, w.tEdgeAddr1, w.tEdgeAddr2);
  w.blitTop = 0;
}

// dma_bot (GAME.S:6298).
void DmaBot(EnemyWorld& w) {
  if (!w.blitBot) return;
  BlitEdge(w, w.bEdge, false, w.bEdgeAddr1, w.bEdgeAddr2);
  w.blitBot = 0;
}

// unzip_scrl_a (GAME.S:6376): full plane A redraw at level load —
// stream 22 columns through the left-edge path, then prime all four
// edges. map_x_p is restored afterwards.
void UnzipScrlA(EnemyWorld& w) {
  const int16_t saveX = w.mapXP;  // tmapxp
  for (int k = 0; k < (w.WideStream() ? 31 : 22); ++k) {
    const int off = WorkMapPos(w);
    UnzipLrEdge(w, off, w.lEdge);
    ModLrAddrs(w);
    Dml(w);
    w.mapXP = static_cast<int16_t>(w.mapXP + 0x10);
  }
  w.mapXP = saveX;
  UnzipLeft(w);
  UnzipRight(w);
  UnzipTop(w);
  UnzipBottom(w);
}

// prnt_scrl_b / unzip_scrl_b are ABSORBED by the level loader: their
// block->name expansion over plane B's 32x32 map is exactly
// level_loader's BuildPlane with tile base sb_cbase/32. See NOTES.md.


// =====================================================================
// sort_obs + sprite build (GAME.S:4740-5351)
// =====================================================================

// sort_obs (GAME.S:4740): collect the live objects and insertion-sort
// them by feet (screen depth). The sort is the original's exact
// algorithm, including its instability: the comparisons are <=, so
// equal-feet objects swap and end up reversed. While dma_delay is
// set, the Null test is bypassed and null objects join the sort.
void SortObs(EnemyWorld& w) {
  for (int k = 0; k < kMaxObjects; ++k) w.sortD[k] = -1;
  int count = 0;
  for (int i = kMaxObjects - 1; i >= 0; --i) {
    if (!HiBit(w.ob.stat[i], obstat::On)) continue;
    if (w.dmaDelay == 0 && LoBit(w.ob.stat[i], obstat_a::Null)) continue;
    w.sortD[count] = static_cast<int16_t>(i);
    w.sortY[count] = w.ob.feet[i];
    ++count;
  }
  w.displayed = count;
  // do_sort: forward pass over adjacent pairs; on a swap, bubble the
  // moved element back towards the front.
  if (count < 2) return;
  int i = 0;
  while (i != count - 1) {
    if (w.sortY[i + 1] <= w.sortY[i]) {
      const int16_t td = w.sortD[i], ty = w.sortY[i];
      w.sortD[i] = w.sortD[i + 1];
      w.sortY[i] = w.sortY[i + 1];
      w.sortD[i + 1] = td;
      w.sortY[i + 1] = ty;
      int j = i;
      while (j > 0 && w.sortY[j] <= w.sortY[j - 1]) {
        const int16_t bd = w.sortD[j], by = w.sortY[j];
        w.sortD[j] = w.sortD[j - 1];
        w.sortY[j] = w.sortY[j - 1];
        w.sortD[j - 1] = bd;
        w.sortY[j - 1] = by;
        --j;
      }
    }
    ++i;
  }
}

// animater (GAME.S, by sort_obs): draw the sorted objects back to
// front — largest feet first, so they take the lowest sprite indices
// and appear on top. Null objects are skipped here even if the sort
// included them.
void Animater(EnemyWorld& w) {
  for (int k = w.displayed - 1; k >= 0; --k) {
    const int i = w.sortD[k];
    if (i < 0) continue;
    if (LoBit(w.ob.stat[i], obstat_a::Null)) continue;
    Frame(w, i);
  }
}

// sanimater (GAME.S, by sframe): draw the shadow b-store, 15 -> 0.
void Sanimater(EnemyWorld& w) {
  for (int b = EnemyWorld::ShadowObjects::kMax - 1; b >= 0; --b) {
    if ((w.bob.stat[b] & 1) == 0) continue;     // bon
    if ((w.bob.statA[b] & 0x80) != 0) continue;  // bnull
    Sframe(w, b);
  }
}

// frame (GAME.S:4873): build one object's sprite(s). Three geometry
// paths: the player (own table), characters (per-type frmdat table,
// tile base from the object's ram slot), and dynamic objects — the
// Flown bit — whose geometry lives in the dnld_dyna tables. On
// chopper levels the chopper family is positioned in chopper space
// (pix_x_b/pix_y_b) instead of map space.
void Frame(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  int obX = ob.xpos[i];
  int obY = ob.ypos[i];
  const int type = ob.type[i];
  bool chopRel = false;
  if (w.chopFlg) {
    static constexpr int kChopFam[] = {
        static_cast<int>(ActorType::Chopper),
        static_cast<int>(ActorType::Choprfl),
        static_cast<int>(ActorType::Cdamage),
        static_cast<int>(ActorType::Cflame),
        static_cast<int>(ActorType::Chopdyn)};
    for (int t : kChopFam) chopRel = chopRel || (type == t);
  }
  if (chopRel) {
    obX += w.pixXB;
    obY -= w.pixYB;
  } else {
    obX -= w.mapXP;
    obY -= w.mapYP;
  }

  FrameScratch s;
  s.obX = obX;
  s.obY = obY;
  int wc = 0, dc = 0;
  if (type == static_cast<int>(ActorType::Player)) {
    if (!PlrFrmInfo(ob.frm[i], wc, dc)) return;
    s.sdefCnt = 0;
    s.attrOff = w.pSprtArea + kCp3;
    s.obY -= 2;
  } else if (!HiBit(ob.stat[i], obstat::Flown)) {
    const int table = NmeFrmTableFor(ob.types[i]);
    if (table < 0) return;  // unlisted declared type: no sprite
    if (!NmeFrmInfo(table, ob.frm[i], wc, dc)) return;
    s.sdefCnt = 0;
    static constexpr int kCp[4] = {kCp1, kCp2, kCp3, kCp4};
    const int pall = ob.pall[i] > 3 ? 3 : ob.pall[i];
    s.attrOff = (ob.ram[i] >> 5) + kCp[pall];
    s.obY -= 2;
  } else {
    int pals = 0;
    if (!DynFrmInfo(w, ob.frm[i], wc, dc, s.sdefCnt, pals)) return;
    s.attrOff = w.dSprtArea + pals;
  }

  // .oky: apply the object's draw offsets. Unflipped, xoff comes off
  // x; flipped, the picture's right edge anchors instead — byte
  // arithmetic in the original, kept literal.
  if (!HiBit(ob.stat[i], obstat::XFlip))
    s.obX -= ob.xoff[i];
  s.obY -= ob.yoff[i];
  if (HiBit(ob.stat[i], obstat::XFlip)) {
    const int d1 = static_cast<uint8_t>((wc << 3) - ob.xoff[i]);
    s.obX -= d1;
    if (wc > 4) s.obX += (wc - 4) * 8;
    s.hflip = true;
    s.attrOff |= 0x0800;
  }
  if (HiBit(ob.stat[i], obstat::YFlip)) {
    s.vflip = true;
    s.attrOff |= 0x1000;
  }
  if (HiBit(ob.stat[i], obstat::Prior)) s.attrOff |= 0x8000;
  Dobbs(w, s, wc, dc);
}

// sframe (GAME.S:5351): build one shadow object's sprite. Shadows
// always use the dynamic tables. Quirk: a y-flipped shadow gets the
// $1000 attr bit, but the vflip flag dobbs sees is cleared first, so
// deep/wide shadows still step downwards. The b-store's xoff/yoff
// are loaded by the original and never applied.
void Sframe(EnemyWorld& w, int b) {
  FrameScratch s;
  s.obY = w.bob.ypos[b] - w.mapYP;
  int wc = 0, dc = 0, pals = 0;
  if (!DynFrmInfo(w, w.bob.frm[b], wc, dc, s.sdefCnt, pals)) return;
  s.attrOff = w.dSprtArea + pals;
  if ((w.bob.stat[b] & 4) != 0) s.attrOff |= 0x1000;  // byflp
  if (w.shadowBlendOpt) {
    // Port (Tyler, 2026-12-04): hold one flicker
    // phase steady (x low bit 0) instead of toggling
    // it each frame. Drawing both phases opaque
    // filled the dither checkerboard into a solid
    // blob (Tyler, 2026-12-04); one steady phase
    // keeps the original dither with no 30 Hz twitch.
    s.obX = (w.bob.xpos[b] & ~1) - w.mapXP;
    Dobbs(w, s, wc, dc);
    return;
  }
  s.obX = w.bob.xpos[b] - w.mapXP;
  Dobbs(w, s, wc, dc);  // hflip/vflip flags both clear (see above)
}

// clrsprend (GAME.S, MAIN.S chain): terminate the sprite list at the
// last built sprite and park the rest off-screen. If nothing was
// built, the original writes the terminator 8 bytes BEFORE the table
// (sprind-1 = -1); the port just terminates entry 0.
void Clrsprend(EnemyWorld& w) {
  if (w.sprind > 0) w.sprtAttr[w.sprind - 1].link = 0;
  for (int k = w.sprind; k < 80; ++k) {
    w.sprtAttr[k].y = 0;
    w.sprtAttr[k].attr = 0;
    w.sprtAttr[k].x = 1;
  }
}

// tidy_ob_x (GAME.S:4836, "fix sega hardware bug"): sprite x is a
// 9-bit field; x == 0 would wrap the sprite to the far side, so it
// is nudged to 1.
void TidyObX(EnemyWorld& w) {
  for (int k = 0; k < 80; ++k) {
    // Wide mode (Tyler, 2026-12-04): sprite x runs past
    // the 9-bit hardware field (screen 400 + 128 = 528);
    // masking would wrap wide-edge sprites to the left
    // edge, so the mask only applies in classic mode.
    // Qualen (levnum 14) is not WideStream, but its
    // centered view still places sprites past the 9-bit
    // field. Mask whenever the wide view is on.
    int16_t x = w.widescreenOpt
                    ? w.sprtAttr[k].x
                    : static_cast<int16_t>(w.sprtAttr[k].x & 0x1FF);
    if (x == 0) x = 1;
    w.sprtAttr[k].x = x;
  }
}

// =====================================================================
// Panel / HUD (GAME.S:4233-4558, MAIN.S c_byte)
// =====================================================================

namespace {

// One meter's worth of cells: full cells, one partial cell, blanks
// to 7 (max_nrg 56 = 7 cells of 8).
void DrawMeter(EnemyWorld& w, int nrg, int cell) {
  int cells = 0;
  for (int full = nrg >> 3; full > 0; --full) {
    PanelWrite(w, cell + cells, static_cast<uint16_t>(kMetBase));
    ++cells;
  }
  const int rem = nrg & 7;
  if (rem != 0) {
    PanelWrite(w, cell + cells,
               static_cast<uint16_t>(kMetBase + 1 + (rem ^ 7)));
    ++cells;
  }
  while (cells < 7) {
    PanelWrite(w, cell + cells, static_cast<uint16_t>(kPblnk));
    ++cells;
  }
}

// d_score (GAME.S:4252): six digits by repeated subtraction against
// lbase (MAIN.S:2493). Each digit is two name words, top and bottom
// halves, written 32 panel cells apart; leading zeros draw blanks.
void DScore(EnemyWorld& w) {
  static constexpr int32_t kLbase[6] = {100000, 10000, 1000, 100, 10, 1};
  int32_t rest = w.score;
  bool printed = false;
  int cell = (64 + 2) / 2;  // pan_dbase+64+2 -> cell 33
  for (int k = 0; k < 6; ++k) {
    int32_t digit = 0;
    while (rest >= kLbase[k]) {
      rest -= kLbase[k];
      ++digit;
    }
    if (digit != 0 || printed) {
      const int name = static_cast<int>(digit * 2) + kDigBase;
      PanelWrite(w, cell, static_cast<uint16_t>(name));
      PanelWrite(w, cell + 32, static_cast<uint16_t>(name + 1));
      printed = true;
    } else {
      PanelWrite(w, cell, static_cast<uint16_t>(kPblnk));
      PanelWrite(w, cell + 32, static_cast<uint16_t>(kPblnk));
    }
    ++cell;
  }
}

// d_pmeter (GAME.S:4329): creep the display value, then draw. A
// negative displayed energy marks the player object Ouch + Dead
// instead of drawing (the death is registered by the panel pass).
void DPmeter(EnemyWorld& w) {
  DoPlrMeter(w);
  if (w.plrNrg < 0) {
    if (w.plr >= 0) {
      SetHiBit(w.ob.stat[w.plr], obstat::Ouch, true);
      SetHiBit(w.ob.stat[w.plr], obstat::Dead, true);
    }
    return;
  }
  // The meter is 7 cells of 8 (56). Higher difficulties
  // scale health into the same bar.
  const int maxNrg = w.difficulty == 0 ? 56 : w.difficulty == 1 ? 112 : 168;
  DrawMeter(w, w.plrNrg * 56 / maxNrg, (128 + 24) / 2);  // cell 76
}

// d_nmeter / dnmem2 (GAME.S:4380): the enemy meter is skipped on
// chopper levels unless the last metered enemy was the chopper.
void DNmeter(EnemyWorld& w) {
  if (w.chopFlg &&
      w.lastNrgType != static_cast<uint8_t>(ActorType::Chopper))
    return;
  DoNmeMeter(w);
  DrawMeter(w, w.nmeNrg, (128 + 48) / 2);  // cell 88
}

// c_byte (MAIN.S:2418): print a byte as 3 digits (p029 tiles).
// skip = how many leading positions to suppress: while skip lasts,
// positions are stepped over without writing (not even a blank);
// once it runs out, every position writes, zeros included. The
// digit extraction is byte arithmetic like the original's sub.b
// loop — values >= 128 extract differently than integer division,
// which never happens for lives/ammo in practice.
void CByte(EnemyWorld& w, int cell, int value, int skip) {
  static constexpr int kBbase[3] = {100, 10, 1};
  uint8_t rest = static_cast<uint8_t>(value);
  int d4 = skip;
  for (int k = 0; k < 3; ++k) {
    int digit = 0;
    while (true) {
      const uint8_t r = static_cast<uint8_t>(rest - kBbase[k]);
      if ((r & 0x80) != 0) break;  // bmi: subtraction went negative
      rest = r;
      ++digit;
    }
    // c_byte: .5's blank write and branch are commented out,
    // so a zero digit falls into .prn and writes once the
    // skip count (d4) is exhausted.
    if (d4 != 0) {
      --d4;  // suppressed position: no write at all
    } else {
      PanelWrite(w, cell, static_cast<uint16_t>(kP029Base + digit));
    }
    ++cell;
  }
}

// d_lives (GAME.S:4297): with a gun, the panel shows the ammo count;
// otherwise lives minus one (the life in play). Story has
// unlimited lives, so its panel shows no X<digit> readout at
// all — just GABE (Tyler, 2026-12-04): blank the layout's X
// cell (49) and the digit cell (50) with the panel interior
// tile the layout itself carries there.
void DLives(EnemyWorld& w) {
  const int cell = (64 + 32) / 2;  // pan_dbase+64+32 -> cell 48
  if (w.gunAmmo != 0)
    CByte(w, cell, w.ammoCnt, 1);
  else if (w.difficulty == 2) {
    const uint16_t blank = static_cast<uint16_t>(0x400c + kPanOff + 0x8000);
    PanelWrite(w, cell + 1, blank);
    PanelWrite(w, cell + 2, blank);
  } else
    CByte(w, cell, w.lives - 1, 2);
}

}  // namespace

// do_plr_meter (GAME.S:4345): the displayed energy creeps one point
// per panel tick towards the actual energy.
void DoPlrMeter(EnemyWorld& w) {
  if (w.plrEnergy == w.plrNrg) return;
  if (w.plrEnergy < w.plrNrg)
    --w.plrNrg;
  else
    ++w.plrNrg;
}

// do_nme_meter (GAME.S:4398): same creep for the enemy meter, except
// a fresh enemy (set_nmenrg) snaps the display to the actual value
// first.
void DoNmeMeter(EnemyWorld& w) {
  if (w.setNmeNrg != 0) {
    w.setNmeNrg = 0;
    w.nmeNrg = w.nmeEnergy;
  }
  if (w.nmeEnergy == w.nmeNrg) return;
  if (static_cast<int8_t>(w.nmeEnergy) < static_cast<int8_t>(w.nmeNrg))
    --w.nmeNrg;
  else
    ++w.nmeNrg;
}

// dmp_panel (GAME.S:4233): the panel refreshes one quarter per call —
// score, player meter, enemy meter, lives in rotation. Suppressed
// while dma_delay or blackout_flg is set.
void DmpPanel(EnemyWorld& w) {
  if (w.dmaDelay != 0 || w.blackoutFlg != 0) return;
  SetNmePan(w);
  w.panDex = static_cast<uint8_t>((w.panDex + 1) & 3);
  switch (w.panDex) {
    case 0: DScore(w); break;
    case 1: DPmeter(w); break;
    case 2: DNmeter(w); break;
    default: DLives(w); break;
  }
}

// dnld_face (GAME.S:4515): upload the current boss's face tiles.
// face_offset is a byte-offset table into face_data, by nme_number.
void DnldFace(EnemyWorld& w) {
  static constexpr int kFaceOffset[6] = {
      3 * (12 * 32) + 13 * 32,  // 0 heldon  = 1568
      2 * (12 * 32) + 13 * 32,  // 1 kynette = 1184
      1 * (12 * 32) + 13 * 32,  // 2 ryan    = 800
      13 * 32,                  // 3 travers = 416
      1 * 32,                   // 4 qualen  = 32
      4 * (12 * 32) + 13 * 32,  // 5 chopper = 1952
  };
  int idx = w.nmeNumber;
  if (idx < 0 || idx > 5) idx = 0;  // original indexes unchecked
  UploadFaceTiles(w, kFaceOffset[idx]);
}

// print_block (GAME.S:4558): write a (wide x high) block of name
// words, each biased by d5, rows stepping 32 panel cells.
void PrintBlock(EnemyWorld& w, const uint16_t* data, int wide, int high,
                int bias, int addr) {
  int cell = (addr - kPanDbase) / 2;
  const uint16_t* p = data;
  for (int r = 0; r < high; ++r) {
    for (int c = 0; c < wide; ++c)
      PanelWrite(w, cell + c, static_cast<uint16_t>(*p++ + bias));
    cell += 32;
  }
}

// ptxt (GAME.S:4541): write a zero-terminated string as panel
// letters. Byte 1 is the special "x"-ish glyph at $400C; other bytes
// index the a-z tile set from 'a' ($61).
void Ptxt(EnemyWorld& w, int addr, const char* text) {
  int cell = (addr - kPanDbase) / 2;
  for (const uint8_t* p = reinterpret_cast<const uint8_t*>(text); *p != 0;
       ++p) {
    const int name = (*p == 1) ? (0x400C + kPanOff + 0x8000)
                               : (kPa2zBase + (*p - 0x61));
    PanelWrite(w, cell++, static_cast<uint16_t>(name));
  }
}

// print_name (GAME.S:4534): the boss name strings, by nme_number.
void PrintName(EnemyWorld& w, int addr) {
  static const char* kNmeNames[6] = {"heldon", "kynette", "ryan",
                                     "travers", "qualen", "chopper"};
  int idx = w.nmeNumber;
  if (idx < 0 || idx > 5) idx = 0;  // original indexes unchecked
  Ptxt(w, addr, kNmeNames[idx]);
}

// prnt_gabex (GAME.S:1118): print "gabe" + the byte-1 glyph at the
// name position, minus 24 bytes. The original masks interrupts
// around the writes (a VDP-safe window); nothing to model here.
void PrntGabex(EnemyWorld& w) {
  static const char kGabe[] = {'g', 'a', 'b', 'e', 1, 'x', 0};
  Ptxt(w, kPanDbase + 48 + 64 - 24, kGabe);
}

// prnt_ammoc (GAME.S:1126): print the ammo string at the same
// name position while a gun is held ("shot" + glyphs, GAME.S:4450).
void PrntAmmoc(EnemyWorld& w) {
  static const char kAmmo[] = {'s', 'h', 'o', 't', 1, '|', '}', 0};
  Ptxt(w, kPanDbase + 48 + 64 - 24, kAmmo);
}

// set_nme_pan (GAME.S:4455): the boss face panel. Driven by the
// signed nmePanState byte: negative wipes the panel with the blank
// face block; positive draws face + name + meter for the new boss.
// Falls into the meter draw (dnmem2) at the end.
void SetNmePan(EnemyWorld& w) {
  if (w.nmePanState == 0) return;
  if (w.nmePanState < 0) {
    w.nmePanState = 0;
    if (w.faceBlockWipe != nullptr)
      PrintBlock(w, w.faceBlockWipe, 12, 4, kPanOff + 0x8000,
                 kPanDbase + 40);
    return;
  }
  w.nmePanState = 0;
  DnldFace(w);
  if (w.faceBlockA != nullptr)
    PrintBlock(w, w.faceBlockA, 12, 4, kPanOff + 0x8000, kPanDbase + 40);
  if (w.faceBlockB != nullptr) {
    // The small block sits in palette cp4, except qualen (cp3).
    const int bias = (kPanOff + 0x8000 - 0x4000) +
                     (w.nmeNumber == 4 ? kCp3 : kCp4);
    PrintBlock(w, w.faceBlockB, 3, 4, bias, kPanDbase + 40);
  }
  PrintName(w, kPanDbase + 48 + 64);
  // Port (Tyler, 2026-12-04): draw the boss's actual
  // energy (full red at face load). The original's
  // dnmem2 tail zeroes d0 here, leaving the bar black
  // until the first hit lands.
  DrawMeter(w, w.nmeEnergy, (128 + 48) / 2);
}

// =====================================================================
// Restart points (GAME.S:4177-4213)
// =====================================================================

// save_rest (GAME.S:4188): snapshot the scroll/player state block
// (savesafe) and the player object's position.
void SaveRest(EnemyWorld& w) {
  EnemyWorld::RestartSave& s = w.csave;
  s.pixX = w.pixX;
  s.pixY = w.pixY;
  s.pixXB = w.pixXB;
  s.pixYB = w.pixYB;
  s.plrX = w.plrX;
  s.plrY = w.plrY;
  s.plrXP = w.plrXP;
  s.plrYP = w.plrYP;
  s.mapXP = w.mapXP;
  s.mapYP = w.mapYP;
  s.feetXP1 = w.feetXP1;
  s.feetXP2 = w.feetXP2;
  s.feetYP1 = w.feetYP1;
  s.feetYP1T = w.feetYP1T;
  s.feetYP2 = w.feetYP2;
  if (w.plr >= 0) {
    s.saveX = w.ob.xpos[w.plr];
    s.saveY = w.ob.ypos[w.plr];
  }
}

// save_restart (GAME.S:4177): offer a restart point when the player
// stands on fully safe ground (the three middle bottom attributes),
// except past the level-10 trigger point.
void SaveRestart(EnemyWorld& w) {
  if (w.levnum == 0xA && w.pixX > 0x34A0) return;
  if (w.undPlr[21] != kFullSafe || w.undPlr[22] != kFullSafe ||
      w.undPlr[23] != kFullSafe)
    return;
  SaveRest(w);
}

// rest_restart (GAME.S:4199): restore the snapshot. Original bug,
// preserved: csavesafe is one word shorter than the 15-word block,
// so the word restored into feet_y_p2 is savexypos[0] — the saved
// player x position (see NOTES.md).
void RestRestart(EnemyWorld& w) {
  const EnemyWorld::RestartSave& s = w.csave;
  w.pixX = s.pixX;
  w.pixY = s.pixY;
  w.pixXB = s.pixXB;
  w.pixYB = s.pixYB;
  w.plrX = s.plrX;
  w.plrY = s.plrY;
  w.plrXP = s.plrXP;
  w.plrYP = s.plrYP;
  w.mapXP = s.mapXP;
  w.mapYP = s.mapYP;
  w.feetXP1 = s.feetXP1;
  w.feetXP2 = s.feetXP2;
  w.feetYP1 = s.feetYP1;
  w.feetYP1T = s.feetYP1T;
  w.feetYP2 = s.saveX;  // overflow word, see above
  if (w.plr >= 0) {
    w.ob.xpos[w.plr] = s.saveX;
    w.ob.ypos[w.plr] = s.saveY;
  }
}

// =====================================================================
// Small helpers in this chain (GAME.S:2777-2782, 3748)
// =====================================================================

// set_block (GAME.S:3748) was on this slice's list, but the control
// batch already ported it — and block itself — in enemies.cpp, so it
// is deliberately not redefined here. See NOTES.md.

// =====================================================================
// dnld_dyna (GAME.S:5868): build the dynamic sprite tables
// =====================================================================

// For each of the level's sprite sets: walk its dat records, record
// each frame's (w, d) and cumulative tile offset, and upload the
// set's tiles contiguously (the original DMAs frame by frame from
// the decompressed buffer — the same bytes in the same order). Then
// append each set's per-frame palette offsets. Level 13 uses the
// smaller dynamic area.
void DnldDyna(EnemyWorld& w, std::span<const DynSpriteSet> sets) {
  w.dSprtArea = static_cast<int16_t>(
      (w.levnum == 13 ? 0xA400 : 0xA800) >> 5);
  int frame = 0;
  int running = 0;  // cumulative tiles = frm_offs values
  w.frmOffs[0] = 0;
  for (const DynSpriteSet& set : sets) {
    const int setTilesStart = running;
    size_t di = 0;
    while (frame < EnemyWorld::kMaxDynFrames && di + 3 < set.dat.size()) {
      const int16_t w0 = static_cast<int16_t>(Be16(set.dat.data(), di));
      if (w0 < 0) break;  // negative word ends the set
      const int wc = set.dat[di + 2];
      const int dc = set.dat[di + 3];
      w.frmDims[frame * 2] = static_cast<uint8_t>(wc);
      w.frmDims[frame * 2 + 1] = static_cast<uint8_t>(dc);
      running += wc * dc;
      if (frame + 1 < EnemyWorld::kMaxDynFrames)
        w.frmOffs[frame + 1] = static_cast<uint16_t>(running);
      ++frame;
      di += 4;
    }
    const int setTiles = running - setTilesStart;
    if (setTiles > 0)
      UploadDynTiles(w, w.dSprtArea + setTilesStart, set.tiles.data(),
                     static_cast<size_t>(setTiles) * 32);
  }
  w.dynFrameCount = frame;
  int pf = 0;
  for (const DynSpriteSet& set : sets) {
    for (const int16_t v : set.pals) {
      if (v < 0) break;
      if (pf < EnemyWorld::kMaxDynFrames)
        w.frmPals[pf] = static_cast<uint16_t>(v);
      ++pf;
    }
  }
}

}  // namespace openstallone
