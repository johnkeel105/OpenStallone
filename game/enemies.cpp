#include "game/enemies.h"

#include "game/anim_data.h"

namespace openstallone {
namespace {

uint16_t Rol16(uint16_t v) {
  return static_cast<uint16_t>((v << 1) | (v >> 15));
}
// nm_nxt's tail: roll both random counters and complement them.
void RollRandom(EnemyWorld& w) {
  w.nrndnum = static_cast<uint16_t>(~Rol16(w.nrndnum));
  w.nrndnum2 = static_cast<uint16_t>(~Rol16(w.nrndnum2));
}
void DecHiByte(uint16_t& w) {
  w = static_cast<uint16_t>((w & 0x00ff) | ((HiByte(w) - 1) << 8));
}
void DecLoByte(uint16_t& w) {
  w = static_cast<uint16_t>((w & 0xff00) | (LoByte(w) - 1));
}

// nme_dead: the death flicker countdown, then teardown, score,
// and the boss level-change paths. Ends at nm_nxt (no dispatch).
void NmeDead(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (HiByte(ob.tmp6[i]) != 0) {
    SetLoBit(ob.stat[i], obstat_a::Null, false);
    DecHiByte(ob.tmp6[i]);
    return;
  }
  if (LoByte(ob.tmp6[i]) != 0) {
    ob.stat[i] = static_cast<uint16_t>(ob.stat[i] ^ 0x0080);  // obnull_ao
    DecLoByte(ob.tmp6[i]);
    return;
  }
  ob.stat[i] = 0;
  ob.stat1[i] = 0;
  NmeDetEndD0(w, i);
  AddNmeScore(w, i);
  switch (static_cast<ActorType>(ob.type[i])) {
    case ActorType::Strngboss:
    case ActorType::Kfuboss:
      BossClr(w);
      break;
    case ActorType::Boxboss:
    case ActorType::Travers:
    case ActorType::Qualen:
      BossClr(w);
      ChangeLev(w);
      break;
    default:
      break;
  }
}

// nme_invul: invulnerability flicker; falls through to dispatch.
void NmeInvul(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  NmeRecord& rec = NmeDataFor(w, i);
  if (rec.Byte(nme_rec::kInv) == 0) {
    SetLoBit(ob.stat[i], obstat_a::Null, false);
    SetHiBit(ob.stat1[i], obstat1::Invul, false);
    SetHiBit(ob.stat[i], obstat::Ouch, false);
    SetHiBit(ob.stat1[i], obstat1::Hit, false);  // clr_hit
    return;
  }
  ob.stat[i] = static_cast<uint16_t>(ob.stat[i] ^ 0x0080);  // obnull_ao
  rec.SetByte(nme_rec::kInv,
              static_cast<uint8_t>(rec.Byte(nme_rec::kInv) - 1));
}

// nme_hit: hit-reaction countdown; falls through to dispatch.
void NmeHit(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  NmeRecord& rec = NmeDataFor(w, i);
  if (rec.Byte(nme_rec::kHitDn) == 0) {
    SetHiBit(ob.stat1[i], obstat1::Hit, false);  // clr_hit
    return;
  }
  rec.SetByte(nme_rec::kHitDn,
              static_cast<uint8_t>(rec.Byte(nme_rec::kHitDn) - 1));
  if (i == w.plr) return;
  if ((w.second & 3) != 0) return;
  KfuMove2A(w, i, 1);
}

}  // namespace

void RunEnemyFrame(EnemyWorld& w) {
  Objects& ob = w.ob;
  // ob_control: find the player object first; without one the
  // whole enemy pass does not run.
  int plr = -1;
  for (int j = kMaxObjects - 1; j >= 0; --j) {
    if (HiBit(ob.stat[j], obstat::On) &&
        ob.type[j] == static_cast<uint8_t>(ActorType::Player)) {
      plr = j;
      break;
    }
  }
  if (plr < 0) return;
  w.plr = static_cast<int16_t>(plr);

  w.nrndnum = w.rndseed;
  Randy(w);
  w.nrndnum2 = w.rndseed;

  for (int i = kMaxObjects - 1; i >= 0; --i) {
    if (HiBit(ob.stat[i], obstat::On)) {
      bool dispatch = true;
      if (LoBit(ob.stat[i], obstat_a::Died)) {
        NmeDead(w, i);
        dispatch = false;
      } else if (HiBit(ob.stat1[i], obstat1::Hit)) {
        NmeHit(w, i);
      } else if (HiBit(ob.stat1[i], obstat1::Invul)) {
        NmeInvul(w, i);
      }
      if (dispatch) {
        if (i == plr) {
          // nr1: control + service_scroll at the player slot,
          // before lower-slot enemies run.
          const int tail = Control(w);
          ScrollTail(w, tail);
          ServiceScroll(w);
        } else {
          const uint8_t t = ob.type[i];
          if (t < kActorTypeCount && kActorRout[t]) kActorRout[t](w, i);
        }
      }
    }
    RollRandom(w);  // nm_nxt
  }
}

void GetFrm(EnemyWorld& w, int i, int frmIdx) {
  const uint8_t t = w.ob.type[i];
  w.ob.frm[i] = kAnimVec[t][frmIdx];
  w.ob.xoff[i] = static_cast<int8_t>(kOffXVec[t][frmIdx]);
  w.ob.yoff[i] = static_cast<int8_t>(kOffYVec[t][frmIdx]);
}

void GetFrm1(EnemyWorld& w, int i, int frmIdx) {
  w.ob.frm[i] = kAnimVec[w.ob.type[i]][frmIdx];
}

int GetVaria(const EnemyWorld& w, int i) {
  return (LoByte(w.ob.stat[i]) >> 4) & 7;
}

void TurnObOff(EnemyWorld& w, int i) {
  if (w.obOnList[i] == -1) return;
  w.obOnList[i] = -1;
  w.obsOnOff[LoByte(w.ob.tmp9[i])] = 0xff;
  NmeDetEndD1(w, i);
}

void AddScore(EnemyWorld& w, int32_t value) {
  w.score += value;
  if (w.xtraCnt == 0) {
    if (w.score < 100000) return;
  } else if (w.xtraCnt == 1) {
    if (w.score < 300000) return;
  } else if (w.xtraCnt == 2) {
    if (w.score < 700000) return;
  } else {
    return;
  }
  w.lives++;
  w.xtraCnt++;
  SetSfx(w, kSfxExtraMan);
}

void AddNmeScore(EnemyWorld& w, int i) {
  AddScore(w, LevScorMul(w, kNmeScore[w.ob.type[i]]));
}

void BossClr(EnemyWorld& w) {
  w.bossOn = false;
  w.nmePanState = -1;  // st.b new_nme_pan = wipe (NMES.S boss_clr)
}

void ChangeLev(EnemyWorld& w) {
  KillSfx(w);
  w.newLevel = static_cast<int16_t>(w.levnum + 1);
  w.nmiPhase = 2;
  DarkFader(w);
}

int GetXSpd(const EnemyWorld& w, int i) {
  return (HiByte(w.ob.stat2[i]) >> 4) & 0xf;
}
int GetYSpd(const EnemyWorld& w, int i) {
  return HiByte(w.ob.stat2[i]) & 0xf;
}
void MoveObX(EnemyWorld& w, int i) {
  const int s = GetXSpd(w, i);
  w.ob.xpos[i] = static_cast<int16_t>(
      LoBit(w.ob.stat1[i], obstat1_a::XMoveDir) ? w.ob.xpos[i] - s
                                                : w.ob.xpos[i] + s);
}
void MoveObX1(EnemyWorld& w, int i) {
  const int s = GetXSpd(w, i);
  w.ob.xpos[i] = static_cast<int16_t>(
      LoBit(w.ob.stat1[i], obstat1_a::XMoveDir) ? w.ob.xpos[i] + s
                                                : w.ob.xpos[i] - s);
}
void MoveObY(EnemyWorld& w, int i) {
  const int s = GetYSpd(w, i);
  w.ob.ypos[i] = static_cast<int16_t>(
      LoBit(w.ob.stat1[i], obstat1_a::YMoveDir) ? w.ob.ypos[i] - s
                                                : w.ob.ypos[i] + s);
}
void MoveObYF(EnemyWorld& w, int i) {
  const int s = GetYSpd(w, i);
  const int d =
      LoBit(w.ob.stat1[i], obstat1_a::YMoveDir) ? -s : s;
  w.ob.ypos[i] = static_cast<int16_t>(w.ob.ypos[i] + d);
  w.ob.feet[i] = static_cast<int16_t>(w.ob.feet[i] + d);
}
void MoveObY1(EnemyWorld& w, int i) {
  const int s = GetYSpd(w, i);
  w.ob.ypos[i] = static_cast<int16_t>(
      LoBit(w.ob.stat1[i], obstat1_a::YMoveDir) ? w.ob.ypos[i] + s
                                                : w.ob.ypos[i] - s);
}
void MoveXFace(EnemyWorld& w, int i, int d7) {
  w.ob.xpos[i] = static_cast<int16_t>(
      HiBit(w.ob.stat[i], obstat::XFlip) ? w.ob.xpos[i] - d7
                                         : w.ob.xpos[i] + d7);
}
void MoveXNface(EnemyWorld& w, int i, int d7) {
  w.ob.xpos[i] = static_cast<int16_t>(
      HiBit(w.ob.stat[i], obstat::XFlip) ? w.ob.xpos[i] + d7
                                         : w.ob.xpos[i] - d7);
}
void Get1stFrm(EnemyWorld& w, int obj) { GetFrm(w, obj, 0); }

namespace {
// Shared projectile teardown: clear both status words and drop
// the detection registrations.
void ProjectileFin(EnemyWorld& w, int i) {
  w.ob.stat[i] = 0;
  w.ob.stat1[i] = 0;
  NmeDetEndD0(w, i);
}
void SetHiByte(uint16_t& w, uint8_t v) {
  w = static_cast<uint16_t>((w & 0x00ff) | (v << 8));
}
void SetLoByte(uint16_t& w, uint8_t v) {
  w = static_cast<uint16_t>((w & 0xff00) | v);
}
}  // namespace

// nr8: uzi bullets (the player's, type 7, and the uzi gunman's,
// type 20 — one routine). Lifetime is tmp1's high byte, set by
// the spawner; the opening frame comes from tmp2.
void Nr8Bullet(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    GetFrm(w, i, ob.tmp2[i]);
  }
  DecHiByte(ob.tmp1[i]);
  if (HiByte(ob.tmp1[i]) == 0) {
    ProjectileFin(w, i);
    return;
  }
  MoveObX(w, i);
  MoveObYF(w, i);
  NmeDetBase(w, i, 10, -8, -8, 0x1c, 8, -32);  // ndt_29
}

// nr11: the knife (the player's, type 10, and the thrower's,
// type 15 — one routine). Fixed 0x50-frame lifetime.
void Nr11Knife(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetHiByte(ob.tmp1[i], 0x50);
    GetFrm(w, i, 0);
  }
  DecHiByte(ob.tmp1[i]);
  if (HiByte(ob.tmp1[i]) == 0) {
    ProjectileFin(w, i);
    return;
  }
  MoveObX(w, i);
  NmeDetBase(w, i, 8, -4, -8, 0x10, 8, -31);  // ndt_28
}

// nr13: thrown dynamite. Spins as it arcs; gravity steps the
// feet anchor down on a delay counter (tmp6) until the stick
// reaches it, then it explodes. On the chopper level the
// camera-relative height decides instead.
void Nr13Dynamite(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiByte(ob.tmp6[i], 0);
    SetHiBit(ob.stat[i], obstat::Set, true);
    int d1 = 2;
    if (w.levnum == 7) d1 = 0;
    if (w.levnum == 9) d1 = 1;
    if (w.levnum == 11) d1 = 2;
    if (w.levnum == 13) d1 = 3;
    GetFrm(w, i, d1);
    return;
  }
  if (!w.chopFlg) {
    const uint8_t delay = LoByte(ob.tmp6[i]);
    bool gravity = false;
    if (delay == 0) {
      gravity = true;
    } else if (static_cast<int8_t>(delay) > 0) {
      SetHiByte(ob.tmp6[i], static_cast<uint8_t>(HiByte(ob.tmp6[i]) + 1));
      if (HiByte(ob.tmp6[i]) == delay) gravity = true;
    }
    if (gravity) {
      SetHiByte(ob.tmp6[i], 0);
      const int s = GetYSpd(w, i);
      ob.feet[i] = static_cast<int16_t>(
          LoBit(ob.stat1[i], obstat1_a::YMoveDir) ? ob.feet[i] - s
                                                  : ob.feet[i] + s);
    }
  }
  SetLoByte(ob.tmp4[i], static_cast<uint8_t>((LoByte(ob.tmp4[i]) + 1) & 3));
  if (LoByte(ob.tmp4[i]) == 0) {
    if (LoBit(ob.stat1[i], obstat1_a::XMoveDir)) {
      SetHiByte(ob.tmp5[i], static_cast<uint8_t>(HiByte(ob.tmp5[i]) + 1));
    } else {
      SetHiByte(ob.tmp5[i], static_cast<uint8_t>(HiByte(ob.tmp5[i]) - 1));
    }
    ObFlipAn1(w, i, HiByte(ob.tmp5[i]));
  }
  w.noFlag |= 0x80;  // tas no
  Arca(w, i);
  if (!w.chopFreak && w.chopFlg) {
    if (static_cast<int16_t>(ob.ypos[i] - w.mapYP) >= 0x80 + 0xe0) {
      SetExplode(w, i);
      ob.stat[i] = 0;
    }
    return;
  }
  if (ob.ypos[i] >= ob.feet[i]) {
    SetExplode(w, i);
    ob.stat[i] = 0;
  }
}

// nr4: scroll lock. While any live enemy (bar riflemen and
// ignored objects) is on screen the camera stays locked; the
// unlocking countdown releases it. Note the scan does not skip
// the lock object itself — lock objects spawn with the
// obignore flag set from their setup data, which is what the
// scan's ignore test is for (obignore is only ever tested in
// the source, never set by code: it comes from spawn data).
void Nr4ScrollLock(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (w.unlocking != 0) {
    if (--w.unlocking != 0) return;
    w.lockRight = w.lockLeft = w.lockUp = w.lockDown = false;
    w.tlockRight = w.tlockLeft = w.tlockUp = w.tlockDown = false;
    ob.stat[i] = 0;
    ob.stat1[i] = 0;
    TurnObOff(w, i);
    return;
  }
  if (!HiBit(ob.stat[i], obstat::Set)) {
    if (GetVaria(w, i) != 0) {
      w.lockUp = true;
      w.lockDown = true;
    } else {
      w.lockRight = true;
      w.lockLeft = true;
    }
    SetHiBit(ob.stat[i], obstat::Set, true);
  }
  for (int j = kMaxObjects - 1; j >= 0; --j) {
    if (j == w.plr) continue;
    const uint8_t t = ob.type[j];
    if (t == static_cast<uint8_t>(ActorType::Rifleman) ||
        t == static_cast<uint8_t>(ActorType::Rifleman2))
      continue;
    if (LoBit(ob.stat1[j], obstat1_a::Ignore)) continue;
    if (HiBit(ob.stat[j], obstat::On)) return;  // still fighting
  }
  w.unlocking = 4;
}

// nr5: detection display — compiled out in the retail build
// (tect_yn=0 makes the routine an immediate return).
void Nr5Detect(EnemyWorld&, int) {}

// nr6 / nr7: gun and knife pickups — show frame 0 and wait for
// the pickup detection (DETECT.S) to do the rest.
void Nr6GunPickup(EnemyWorld& w, int i) { GetFrm(w, i, 0); }
void Nr7KnifePickup(EnemyWorld& w, int i) { GetFrm(w, i, 0); }

// nme_rout, transcribed from the ROM-era table in NMES.S —
// note the two aliases the original ships: type 15 runs nr11,
// type 20 runs nr8. Unported entries are nullptr.
const ActorFn kActorRout[55] = {
    nullptr,        // 0 player (GAME.S)
    Nr2Lift,        // 1 nr2 lift
    Nr3KungFu,      // 2 nr3 kungfu
    Nr4ScrollLock,  // 3 nr4 scroll lock
    Nr5Detect,      // 4 nr5 debug (compiled out)
    Nr6GunPickup,   // 5 nr6 gun pickup
    Nr7KnifePickup, // 6 nr7 knife pickup
    Nr8Bullet,      // 7 nr8 uzi bullets
    Nr9Rifleman,    // 8 nr9 rifleman
    Nr10RflBullet,  // 9 nr10 rifleman bullets
    Nr11Knife,      // 10 nr11 knife
    Nr12Dynaman,    // 11 nr12 dynamite man
    Nr13Dynamite,   // 12 nr13 dynamite
    Nr14Explosion,  // 13 nr14 explosion
    Nr15Knifeman1,  // 14 nr15 knifethrower (dumb)
    Nr11Knife,      // 15 nr11 (alias) thrower's knife
    Nr16Rockman,    // 16 nr16 rockthrower
    Nr17Rock,       // 17 nr17 rock
    Nr18Rockpile,   // 18 nr18 rockpile
    Nr19Uziman,     // 19 nr19 uzi gunman
    Nr8Bullet,      // 20 nr8 (alias) uzi bullets
    Nr20Enemy,      // 21 nr20 generic enemy
    Nr21Knifeman2,  // 22 nr21 knifethrower (smart)
    Nr22Avalanche,  // 23 nr22 avalanche boss
    Nr23Avahead,    // 24 nr23 avalanche head
    Nr24Campfire,   // 25 nr24 campfire
    Nr25Strongman,  // 26 nr25 strongman
    Nr26Boxer,      // 27 nr26 boxer
    Nr27Judoman,    // 28 nr27 judo
    Nr28Qualen,     // 29 nr28 qualen boss
    Nr29Travers,    // 30 nr29 travers boss
    Nr30Rifleman2,  // 31 nr30 rifleman 2
    Nr31Log,        // 32 nr31 log
    Nr32Splash,     // 33 nr32 splash
    Nr33Log2,       // 34 nr33 log 2
    Nr34Wfall,      // 35 nr34 waterfall splash
    Nr35Batgen,     // 36 nr35 bat generator
    Nr36Bat,        // 37 nr36 bat
    Nr37Stalag,     // 38 nr37 stalagmite
    Nr38Rockgen,    // 39 nr38 rockfall generator
    Nr39Rockfall,   // 40 nr39 rockfall
    Nr40Chopper,    // 41 nr40 chopper boss
    Nr41Plank,      // 42 nr41 plank
    Nr42Ledge,      // 43 nr42 ledge
    Nr43Ice,        // 44 nr43 ice
    Nr44Case,       // 45 nr44 money case
    Nr30Rifleman2,  // 46 nr45 chopper rifleman
    Nr46Chopdyn,    // 47 nr46 chopper dynamite
    Nr47Strngboss,  // 48 nr47 strongman boss
    Nr48Kfuboss,    // 49 nr48 kungfu boss
    Nr49Boxboss,    // 50 nr49 boxer boss
    Nr50Levchange,  // 51 nr50 level change
    Nr51Cdamage,    // 52 nr51 chopper damage
    Nr52Cflame,     // 53 nr52 chopper flame
    Nr53Cshatter,   // 54 nr53 chopper glass
};

// ---- Enemy data records, animation engine, gunmen ----

int GetNmeId(const EnemyWorld& w, int i) {
  return LoByte(w.ob.stat2[i]) & 0xf;
}
NmeRecord& NmeDataFor(EnemyWorld& w, int i) {
  return w.nme[GetNmeId(w, i)];
}

void DeclareType(EnemyWorld& w, int i) {
  w.ob.types[i] = w.ob.type[i];
}
void SetType(EnemyWorld& w, int i, int type) {
  w.ob.types[i] = static_cast<uint16_t>(type);
}

// set_shadow: the spawn-time tmp1 word (shadow configuration)
// moves to tmp8; tmp1 becomes the fire-pattern state.
void SetShadow(EnemyWorld& w, int i) {
  w.ob.tmp8[i] = w.ob.tmp1[i];
  w.ob.tmp1[i] = 0;
}

void GetAiTable(EnemyWorld& w, int i, const int8_t* const* table) {
  NmeDataFor(w, i).aiPnt = table[GetVaria(w, i)];
}

// nme_det_base: compute object i's detection box from the dbox
// parameters. Facing left mirrors the x offset (and subtracts
// the d3 reach); the box origin is screen-relative (-0x80).
// The ndt value is saved as the record's hit value.
void NmeDetBase(EnemyWorld& w, int i, int d3, int dx, int dy, int bw, int bh,
                int ndt) {
  Objects& ob = w.ob;
  if (HiBit(ob.stat[i], obstat::XFlip)) {
    if (dx >= 0) dx = -dx;
    dx -= d3;
  }
  ob.tectx[i] = static_cast<int16_t>(ob.xpos[i] - 0x80 + dx);
  ob.tecty[i] = static_cast<int16_t>(ob.ypos[i] - 0x80 + dy);
  ob.tectw[i] = static_cast<uint8_t>(bw);
  ob.tecth[i] = static_cast<uint8_t>(bh);
  NmeDataFor(w, i).SetWord(nme_rec::kHitVal, static_cast<uint16_t>(ndt));
}
void NmeDetBase2(EnemyWorld& w, int i, int d3, int dx, int dy, int bw, int bh,
                 int ndt) {
  Objects& ob = w.ob;
  if (HiBit(ob.stat[i], obstat::XFlip)) {
    if (dx >= 0) dx = -dx;
    dx -= d3;
  }
  ob.tectx[i] = static_cast<int16_t>(ob.xpos[i] - 0x80 + dx + w.mapXP + w.pixXB);
  ob.tecty[i] = static_cast<int16_t>(ob.ypos[i] - 0x80 + dy + w.mapYP - w.pixYB);
  ob.tectw[i] = static_cast<uint8_t>(bw);
  ob.tecth[i] = static_cast<uint8_t>(bh);
  NmeDataFor(w, i).SetWord(nme_rec::kHitVal, static_cast<uint16_t>(ndt));
}

void NmeClr(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 0);
  NmeRecord& rec = NmeDataFor(w, i);
  rec.SetByte(nme_rec::kHomeX, 0);
  rec.SetByte(nme_rec::kHomeZ, 0);
  rec.SetByte(nme_rec::kWalk, 0);
  rec.SetByte(nme_rec::kWalkS, 0);
  rec.SetByte(nme_rec::kChkJoy, 0xff);
  rec.SetByte(nme_rec::kDelay, 0);
}
void NmeClrClr(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 0);
  NmeRecord& rec = NmeDataFor(w, i);
  rec.SetByte(nme_rec::kDelay, w.bossOn ? 8 : 16);  // boss/nme hit delay
  rec.SetWord(nme_rec::kAct, 0);
  rec.SetWord(nme_rec::kSpd, 0);  // clr.l nme_act
  rec.SetWord(nme_rec::kWflg, 0);
  rec.SetByte(nme_rec::kHomeX, 0);
  rec.SetByte(nme_rec::kHomeZ, 0);
  rec.SetByte(nme_rec::kWalk, 0);
  rec.SetByte(nme_rec::kWalkS, 0);
  rec.SetByte(nme_rec::kChkJoy, 0);
  rec.SetByte(nme_rec::kAttking, 0);
}
void NmeCcc(EnemyWorld& w, int i) {
  NmeRecord& rec = NmeDataFor(w, i);
  rec.SetWord(nme_rec::kAct, 0);
  rec.SetWord(nme_rec::kSpd, 0);  // clr.l nme_act
  rec.SetWord(nme_rec::kWflg, 0);
  rec.SetByte(nme_rec::kHomeX, 0);
  rec.SetByte(nme_rec::kHomeZ, 0);
  rec.SetByte(nme_rec::kWalk, 0);
  rec.SetByte(nme_rec::kWalkS, 0);
  rec.SetByte(nme_rec::kChkJoy, 0);
  rec.SetByte(nme_rec::kAttking, 0);
}
void NmeClrBit(NmeRecord& rec) {
  rec.SetWord(nme_rec::kAct, 0);
  rec.SetWord(nme_rec::kSpd, 0);
  rec.SetWord(nme_rec::kWflg, 0);
  rec.SetByte(nme_rec::kChkJoy, 0);
  rec.SetByte(nme_rec::kDelay, 0);
  rec.SetByte(nme_rec::kAttking, 0);
}

// ---- Animation engine ----
// Sequences are (frame list, delay list) pairs. A negative
// frame word is a control code: -1 end, -2 repeat, -3 drop
// detection, -4..-37 a detection strike (the .det ladder).
void SetNmeAnim2(EnemyWorld& w, int i, const int16_t* anm, const uint8_t* del) {
  w.ob.anm[i] = anm;
  w.ob.del[i] = del;
  w.ob.tmp7[i] = 0;
}
void SetNmeAnim(EnemyWorld& w, int i, const int16_t* anm, const uint8_t* del) {
  if (static_cast<int8_t>(LoByte(w.ob.tmp7[i])) >= 0) return;  // running
  SetNmeAnim2(w, i, anm, del);
}
void Nme1Frame(EnemyWorld& w, int i, const int16_t* anm) {
  NmeAnim(w, i, anm[0]);
}

namespace {
struct DetParams {
  int dx, dy, bw, bh, d3;
};
// The animater's strike ladder, keyed by ndt value. ndt -15,
// -16, -17, -18, -19, -26 and -29..-36 have no rung: the
// sequence stalls on them (the original falls out of the
// chain and returns without advancing).
const DetParams* DetForNdt(int ndt) {
  static const DetParams kDet1{0x10, -0x20, 0x1a, 0x14, 0x1a};
  static const DetParams kDet2{0x10, -0x28, 0x18, 0x14, 0x18};
  static const DetParams kDet3{0x10, -0x10, 0x1e, 0x0c, 0x1e};
  static const DetParams kDet4{0x10, -0x30, 0x1e, 0x0c, 0x1e};
  static const DetParams kDet5{0x10, -0x3c, 0x1a, 0x10, 0x1a};
  static const DetParams kDet6{0x10, -0x40, 0x14, 0x0c, 0x14};
  static const DetParams kDet8{0x10, -0x44, 0x28, 0x12, 0x28};
  static const DetParams kDet9{0, -0x44, 0x20, 0x12, 0x20};
  static const DetParams kDet10{0, -0x34, 0x2e, 0x12, 0x2e};
  static const DetParams kDet11{0, -0x34, 0x34, 0x12, 0x34};
  static const DetParams kDet12{0, -0x40, 0x2c, 0x10, 0x2c};
  static const DetParams kDet13{0, -0x34, 0x2c, 0x18, 0x2c};
  static const DetParams kDet14{0, -0x40, 0x26, 0x20, 0x26};
  static const DetParams kDet15{0, -0x40, 0x30, 0x24, 0x2f};
  static const DetParams kDet16{0, -0x40, 0x34, 0x28, 0x33};
  static const DetParams kDet17{0, -0x38, 0x3c, 0x10, 0x3c};
  static const DetParams kDet18{0, -0x3c, 0x32, 0x10, 0x32};
  static const DetParams kDet19{0, -0x3c, 0x32, 0x12, 0x32};
  static const DetParams kDet20{-0x0c, -0x28, 0x30, 0x10, 0x18};
  switch (ndt) {
    case -4: return &kDet1;
    case -5: return &kDet2;
    case -6: return &kDet3;
    case -7: return &kDet4;
    case -8: return &kDet5;
    case -9: return &kDet6;
    case -10: return &kDet9;  // ndt_7 shares the boxer rung
    case -11: return &kDet8;
    case -12: return &kDet9;
    case -13: return &kDet10;
    case -14: return &kDet11;
    case -20: return &kDet12;
    case -21: return &kDet13;
    case -22: return &kDet14;
    case -23: return &kDet15;
    case -24: return &kDet16;
    case -25: return &kDet17;
    case -27: return &kDet18;
    case -28: return &kDet19;
    case -37: return &kDet20;
    default: return nullptr;
  }
}
}  // namespace

void NmeAnimater(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (static_cast<int8_t>(LoByte(ob.tmp7[i])) < 0 || ob.anm[i] == nullptr) {
    w.newNmeFrm = false;
    w.noFlag |= 0x80;  // tas no
    return;
  }
  if (HiByte(ob.tmp7[i]) != 0) {
    DecHiByte(ob.tmp7[i]);
    w.newNmeFrm = false;
    w.noFlag |= 0x80;  // tas no
    return;
  }
  w.newNmeFrm = true;
  // nan1: step the sequence; control codes chain within the call.
  for (;;) {
    const int idx = LoByte(ob.tmp7[i]);
    const int frame = ob.anm[i][idx];
    if (frame >= 0) {
      SetHiByte(ob.tmp7[i], ob.del[i][idx]);
      SetLoByte(ob.tmp7[i], static_cast<uint8_t>(idx + 1));
      NmeAnim(w, i, frame);
      w.yesFlag |= 0x80;  // tas yes
      return;
    }
    if (frame == -1) {  // an_nend
      SetLoByte(ob.tmp7[i], 0xff);
      w.newNmeFrm = false;  // tas no: no new frame this tick
      w.noFlag |= 0x80;  // tas no
      return;
    }
    if (frame == -2) {  // an_nrpt
      SetLoByte(ob.tmp7[i], 0);
      continue;
    }
    if (frame == -3) {  // ndt_end
      NmeDetEndD0(w, i);
      SetLoByte(ob.tmp7[i], static_cast<uint8_t>(idx + 1));
      continue;
    }
    const DetParams* det = DetForNdt(frame);
    if (det == nullptr) return;  // no rung: stall
    NmeDetBase(w, i, det->d3, det->dx, det->dy, det->bw, det->bh, frame);
    SetLoByte(ob.tmp7[i], static_cast<uint8_t>(idx + 1));
  }
}

// ---- Facing and proximity ----
void MakeFace(EnemyWorld& w, int i) {
  if (w.plr < 0) return;
  SetHiBit(w.ob.stat[i], obstat::XFlip, w.ob.xpos[w.plr] < w.ob.xpos[i]);
}
int GetObX(const EnemyWorld& w, int obj) { return w.ob.xpos[obj] - 0x80; }
int GetObY(const EnemyWorld& w, int obj) { return w.ob.ypos[obj] - 0x80; }
int GetObZ(const EnemyWorld& w, int obj) { return w.ob.feet[obj] - 0x80; }
bool GetProxX(const EnemyWorld& w, int i, int dist) {
  if (w.plr < 0) return false;
  const int e = GetObX(w, i), p = GetObX(w, w.plr);
  return p >= e - dist && p <= e + dist;
}
bool GetProxY(const EnemyWorld& w, int i, int dist) {
  if (w.plr < 0) return false;
  const int e = GetObY(w, i), p = GetObY(w, w.plr);
  return p >= e - dist && p <= e + dist;
}
bool GetProxZ(const EnemyWorld& w, int i, int dist) {
  if (w.plr < 0) return false;
  const int e = GetObZ(w, i), p = GetObZ(w, w.plr);
  return p >= e - dist && p <= e + dist;
}
bool GetAbovBelo(const EnemyWorld& w, int i) {
  if (w.plr < 0) return false;
  return GetObY(w, w.plr) >= GetObY(w, i);  // "yes" = player below
}

// ---- Riflemen ----
void RflAnim(EnemyWorld& w, int i, const int16_t* anm) {
  w.spriteSet = kSprRfl;
  w.curAnm = anm;
  Nme1Frame(w, i, anm);
}

// rfl_fire: walk the record's fire pattern (tmp1's low byte is
// the pattern index, its high byte a cooldown). A positive
// byte fires: recoil pose, recovery timer, spawn the bullet.
void RflFire(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (HiByte(ob.tmp1[i]) != 0) {
    DecHiByte(ob.tmp1[i]);
    return;
  }
  const int8_t* pattern = NmeDataFor(w, i).aiPnt;
  if (pattern == nullptr) return;
  for (;;) {
    const int idx = LoByte(ob.tmp1[i]);
    SetLoByte(ob.tmp1[i], static_cast<uint8_t>(idx + 1));
    const int8_t step = pattern[idx];
    if (step < 0) {
      SetLoByte(ob.tmp1[i], 0);
      continue;
    }
    if (step == 0) {
      SetHiByte(ob.tmp1[i], 32);  // .fin cooldown
      return;
    }
    break;
  }
  if (w.curAnm != nullptr) {
    w.spriteSet = kSprRfl;
    NmeAnim(w, i, w.curAnm[1]);  // recoil
  }
  SetHiByte(ob.tmp3[i], 6);
  const int b = GetFreeOb(w);
  if (b < 0) return;
  SetSfx(w, kSfxGunD);
  const int dir = ob.tmp2[i];
  ob.type[b] = static_cast<uint8_t>(ActorType::Bullet2);
  ob.stat[b] = 0x1140;  // On|Flown, stat_a 0x40
  SetHiByte(ob.stat1[b], 0);
  SetHiByte(ob.stat2[b], kRflSpdxy[dir]);
  SetLoByte(ob.stat1[b], kRflDirxy[dir]);
  SetLoBit(ob.stat1[b], obstat1_a::IsProj, true);
  SetLoByte(ob.stat2[b], 0x80);
  int y = ob.ypos[i] + kRflXyoffs[dir * 2 + 1];
  if (w.chopFlg) {
    SetHiBit(ob.stat[b], obstat::Prior, true);
    y += w.mapYP - w.pixYB;
  }
  ob.ypos[b] = static_cast<int16_t>(y);
  int x = ob.xpos[i];
  const bool flip = HiBit(ob.stat[i], obstat::XFlip);
  if (dir == 0) x += flip ? 0x15 : -0x15;
  if (dir == 4) x += flip ? -9 : 9;
  x += kRflXyoffs[dir * 2];
  if (w.chopFlg) x += w.mapXP + w.pixXB;
  ob.xpos[b] = static_cast<int16_t>(x);
  ob.wid[b] = 4;
  ob.hig[b] = 4;
  ob.wido[b] = 2;
  ob.higo[b] = 2;
  Get1stFrm(w, b);
}

// nr9: rifleman. Aims in eight directions by the player's
// proximity, then fires. Only acts while on_ladd_flg is set.
void Nr9Rifleman(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  DeclareType(w, i);
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetShadow(w, i);
    GetAiTable(w, i, kAiTableGunman);
    RflAnim(w, i, kAnim_rfl2_anm);  // 3/9 o'clock
    return;
  }
  if (!w.onLaddFlg) return;
  if (HiByte(ob.tmp3[i]) != 0) {
    DecHiByte(ob.tmp3[i]);
    return;
  }
  if (GetProxY(w, i, 0x20)) {
    // Level with the player: 3/9 o'clock.
    MakeFace(w, i);
    ob.tmp2[i] = HiBit(ob.stat[i], obstat::XFlip) ? 6 : 2;
    RflAnim(w, i, kAnim_rfl2_anm);
  } else if (GetProxY(w, i, 0x30) || !GetProxX(w, i, 0x20)) {
    // Diagonal band (or far in both axes): 1/11 or 5/7 o'clock.
    MakeFace(w, i);
    if (GetAbovBelo(w, i)) {
      ob.tmp2[i] = HiBit(ob.stat[i], obstat::XFlip) ? 5 : 3;
      RflAnim(w, i, kAnim_rfl1_anm);
    } else {
      ob.tmp2[i] = HiBit(ob.stat[i], obstat::XFlip) ? 7 : 1;
      RflAnim(w, i, kAnim_rfl3_anm);
    }
  } else {
    // Near in x, far in y: straight up or down.
    if (GetAbovBelo(w, i)) {
      MakeFace(w, i);
      ob.tmp2[i] = 4;
      RflAnim(w, i, kAnim_rfl5_anm);  // 6 o'clock
    } else {
      ob.tmp2[i] = 0;
      RflAnim(w, i, kAnim_rfl4_anm);  // 12 o'clock
    }
  }
  RflFire(w, i);
}

// nr30: rifleman 2 (the chopper gunner). Level aim only.
void Nr30Rifleman2(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  DeclareType(w, i);
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    if (w.chopFlg) ob.ypos[i] = static_cast<int16_t>(ob.ypos[i] - 5);
    SetShadow(w, i);
    ob.tmp3[i] = 0;
    GetAiTable(w, i, kAiTableGunman);
    return;
  }
  if (HiByte(ob.tmp3[i]) != 0) {
    DecHiByte(ob.tmp3[i]);
    return;
  }
  MakeFace(w, i);
  ob.tmp2[i] = HiBit(ob.stat[i], obstat::XFlip) ? 6 : 2;
  RflAnim(w, i, kAnim_rfl2_anm);
  if (w.chopFlg && !w.chopFire) return;
  RflFire(w, i);
}

// ---- Detection teardown, death, pickups (NMES.S) ----
// get_free_ob (TRIGGER.S): scan slots 15 down for On clear.
int GetFreeOb(EnemyWorld& w) {
  for (int j = kMaxObjects - 1; j >= 0; --j)
    if (!HiBit(w.ob.stat[j], obstat::On)) return j;
  return -1;
}
void NmeDetEndD0(EnemyWorld& w, int i) {
  w.ob.tectx[i] = -1;
  w.ob.tecty[i] = -1;
  w.ob.tectw[i] = 0;
  w.ob.tecth[i] = 0;
}
void NmeDetEndD1(EnemyWorld& w, int idx) { NmeDetEndD0(w, idx); }
void NmeDetEndD7(EnemyWorld& w, int idx) { NmeDetEndD0(w, idx); }

// make_nme_die: begin the death sequence (the Died pre-check
// in the frame loop takes over from here).
void MakeNmeDie(EnemyWorld& w, int i) {
  SetHiByte(w.ob.tmp6[i], 0x20);
  SetLoByte(w.ob.tmp6[i], 0x10);
  SetLoBit(w.ob.stat[i], obstat_a::Died, true);
  SetLoBit(w.ob.stat1[i], obstat1_a::NoTect, true);
}

// block_down: hit-reaction timer; clears the Hit bit at zero.
void BlockDown(EnemyWorld& w, int i) {
  if (LoByte(w.ob.tmp4[i]) == 0) return;
  DecLoByte(w.ob.tmp4[i]);
  if (LoByte(w.ob.tmp4[i]) == 0)
    SetHiBit(w.ob.stat1[i], obstat1::Hit, false);
}

// set_nme_inv: nme_inv_time frames of invulnerability.
void SetNmeInv(EnemyWorld& w, int i) {
  SetHiBit(w.ob.stat1[i], obstat1::Invul, true);
  NmeDataFor(w, i).SetByte(nme_rec::kInv, 32);
}

namespace {
// set_gun / set_knife shared spawn: a dropped pickup at (x, y).
// The original takes the free slot unchecked; the port guards.
void SpawnPickup(EnemyWorld& w, int x, int y, ActorType t) {
  const int b = GetFreeOb(w);
  if (b < 0) return;
  Objects& ob = w.ob;
  ob.frm[b] = 0;
  ob.stat[b] = 0x1102;   // On|Flown, stat_a Shadow|Static... (as shipped)
  ob.stat1[b] = 0x0042;
  ob.stat2[b] = 0x0020;  // varia 2
  ob.type[b] = static_cast<uint8_t>(t);
  ob.xpos[b] = static_cast<int16_t>(x);
  ob.ypos[b] = static_cast<int16_t>(y);
  ob.feet[b] = static_cast<int16_t>(y + 2);
  ob.wid[b] = 8;
  ob.hig[b] = 8;
  ob.wido[b] = 4;
  ob.higo[b] = 4;
  ob.tmp8[b] = 0xf8f8;  // shadow offsets -8, -8
}
}  // namespace
void SetGun(EnemyWorld& w, int x, int y) {
  SpawnPickup(w, x, y, ActorType::GunPickup);
}
void SetKnife(EnemyWorld& w, int x, int y) {
  SpawnPickup(w, x, y, ActorType::KnifePickup);
}
void SetKnives(EnemyWorld& w, int i) {
  if (w.knivesDropped >= 2) return;
  ++w.knivesDropped;
  SetKnife(w, w.ob.xpos[i], w.ob.ypos[i]);
}

// ---- Side and range tests ----
bool WhichSide(const EnemyWorld& w, int other) {
  if (w.plr < 0) return false;
  return GetObX(w, w.plr) > GetObX(w, other);
}
bool WhichSide2(const EnemyWorld& w, int i) {
  if (w.plr < 0) return false;
  return GetObX(w, w.plr) > GetObX(w, i);
}
bool TstSide(const EnemyWorld& w, int i) { return WhichSide2(w, i); }
bool InXLimits(const EnemyWorld& w, int i) {
  if (w.plr < 0) return false;
  const NmeRecord& rec = w.nme[GetNmeId(w, i)];
  const int px = w.ob.xpos[w.plr], sx = w.ob.xpos[i];
  const int xfrm = static_cast<int16_t>(rec.Word(nme_rec::kXfrm));
  const int xto = static_cast<int16_t>(rec.Word(nme_rec::kXto));
  if (TstSide(w, i)) return sx >= px - xto && sx <= px - xfrm;
  return sx >= px + xto && sx <= px + xfrm;
}
bool InXLimits2(const EnemyWorld& w, int i) {
  if (w.plr < 0) return false;
  const NmeRecord& rec = w.nme[GetNmeId(w, i)];
  const int px = w.ob.xpos[w.plr], sx = w.ob.xpos[i];
  const int xto = static_cast<int16_t>(rec.Word(nme_rec::kXto));
  if (TstSide(w, i)) return sx >= px - xto;
  return sx <= px + xto;
}
bool InXLimits2a(const EnemyWorld& w, int i) {
  if (w.plr < 0) return false;
  const NmeRecord& rec = w.nme[GetNmeId(w, i)];
  const int px = w.ob.xpos[w.plr], sx = w.ob.xpos[i];
  const int xto = static_cast<int16_t>(rec.Word(nme_rec::kXto));
  if (static_cast<int8_t>(rec.Byte(nme_rec::k2lr)) < 0) return sx >= px - xto;
  return sx <= px + xto;
}
bool InXLimits3(const EnemyWorld& w, int i) {
  if (w.plr < 0) return false;
  const NmeRecord& rec = w.nme[GetNmeId(w, i)];
  const int px = w.ob.xpos[w.plr], sx = w.ob.xpos[i];
  const int xfrm = static_cast<int16_t>(rec.Word(nme_rec::kXfrm));
  const int xto = static_cast<int16_t>(rec.Word(nme_rec::kXto));
  if (TstSide(w, i)) return sx >= px - xto && sx <= px - xfrm;
  return sx >= px + xfrm && sx <= px + xto;
}
bool InXLimits4(const EnemyWorld& w, int i, const AiEntry& e) {
  if (w.plr < 0) return false;
  const int px = w.ob.xpos[w.plr], sx = w.ob.xpos[i];
  if (TstSide(w, i)) return sx >= px - e.xto && sx <= px - e.xfrom;
  return sx >= px + e.xfrom && sx <= px + e.xto;
}
bool InZLimits(const EnemyWorld& w, int i) {
  if (w.levnum == 14) return true;  // level 14: always in range
  if (w.plr < 0) return false;
  const int pf = w.ob.feet[w.plr], sf = w.ob.feet[i];
  return sf >= pf - 5 && sf <= pf + 5;
}
bool PlrFacing(const EnemyWorld& w, int i) {
  if (w.plr < 0) return false;
  const bool flip = HiBit(w.ob.stat[w.plr], obstat::XFlip);
  if (GetObX(w, w.plr) < GetObX(w, i)) return !flip;
  return flip;
}

// ---- Master AI engine ----
// ai_joytable: step the record's action list; the byte is a
// button index expanded through the bits table into nme_joy.
void AiJoytable(EnemyWorld& w, int i) {
  NmeRecord& rec = NmeDataFor(w, i);
  if (rec.actTab == nullptr) {
    w.nmeJoy = 0;
    return;
  }
  const int idx = rec.Byte(nme_rec::kJoydex);
  const int8_t code = static_cast<int8_t>(rec.actTab[idx]);
  if (code < 0) {
    rec.SetWord(nme_rec::kWflg, 0);
    w.nmeJoy = 0;
    return;
  }
  if (code == kJoyBut0) rec.SetByte(nme_rec::kDelay, 12);
  static constexpr int8_t kBits[9] = {1, 2, 4, 8, 16, 32, 64, -128, -1};
  w.nmeJoy = kBits[code];
  rec.SetByte(nme_rec::kJoydex, static_cast<uint8_t>(idx + 1));
}

namespace {
bool AiEntryPasses(EnemyWorld& w, int i, const AiEntry& e) {
  if ((w.nrndnum & static_cast<uint16_t>(e.rnd)) != 0) return false;
  if (e.last >= 0 && e.last != LoByte(w.ob.tmp1[i])) return false;
  if (e.hit != 0) return false;
  if (e.gabeM != 0 && (w.gabeAction & static_cast<uint16_t>(e.gabeM)) == 0)
    return false;
  if (e.gabeA >= 0) return false;
  if (e.gabeF != 0 && !PlrFacing(w, i)) return false;
  return true;
}
// .ai_bak: commit the stored entry into the record.
bool AiBak(EnemyWorld& w, int i, const AiEntry* stored) {
  if (stored == nullptr) {
    w.nmeJoy = 0;
    return false;
  }
  NmeRecord& rec = NmeDataFor(w, i);
  rec.actTab = stored->action;
  rec.SetWord(nme_rec::kSpd, static_cast<uint16_t>(stored->speed));
  rec.SetByte(nme_rec::kWflg, 0xff);
  rec.SetByte(nme_rec::kJoydex, 0);
  rec.SetWord(nme_rec::kXfrm, static_cast<uint16_t>(stored->xfrom));
  rec.SetWord(nme_rec::kXto, static_cast<uint16_t>(stored->xto));
  rec.SetByte(nme_rec::kOside, 0);
  rec.SetByte(nme_rec::kAttking, 0xff);
  if (TstSide(w, i)) {
    rec.SetByte(nme_rec::k2lr, 0xff);
    if (!LoBit(w.ob.stat1[i], obstat1_a::OtherSide)) return true;
    if (NeOthers(w, i)) return true;
    rec.SetByte(nme_rec::kOside, 0xff);
    rec.SetByte(nme_rec::k2lr, 0);
    return true;
  }
  rec.SetByte(nme_rec::k2lr, 0);
  if (!LoBit(w.ob.stat1[i], obstat1_a::OtherSide)) return true;
  if (NeOthers(w, i)) return true;
  rec.SetByte(nme_rec::kOside, 0xff);
  rec.SetByte(nme_rec::k2lr, 0xff);
  return true;
}
// .ai_exit2: retry the commit if the current entry is in
// range after all. (At the end-of-list call site the original
// reads the terminator's fields; the port uses the stored
// entry's, via `cur` being the terminator only there.)
bool AiExit2(EnemyWorld& w, int i, const AiEntry& cur, const AiEntry* stored) {
  if (!InZLimits(w, i)) {
    w.nmeJoy = 0;
    return false;
  }
  if (!InXLimits4(w, i, cur)) {
    w.nmeJoy = 0;
    return false;
  }
  return AiBak(w, i, stored);
}
bool NmeAiTail(EnemyWorld& w, int i) {
  if (!InZLimits(w, i)) return false;
  if (!InXLimits3(w, i)) return false;
  AiJoytable(w, i);
  if (w.nmeJoy == 0) return false;
  if (w.nmeJoy == -1) {
    NmeDataFor(w, i).SetWord(nme_rec::kWflg, 0);
    return false;
  }
  return true;
}
}  // namespace

bool AiControl1(EnemyWorld& w, int i, const AiEntry* table) {
  if (table == nullptr) {
    w.nmeJoy = 0;
    return false;
  }
  NmeRecord& rec = NmeDataFor(w, i);
  const AiEntry* stored = nullptr;
  for (int k = 0;; ++k) {
    const AiEntry& e = table[k];
    if (e.rnd < 0) {  // end of list (ai_exit1)
      if (rec.Byte(nme_rec::kWalk) != 0) return AiExit2(w, i, e, stored);
      if (stored != nullptr) {
        if (!MultiAi1(w, i)) return AiExit2(w, i, e, stored);
        return AiBak(w, i, stored);
      }
      w.nmeJoy = 0;
      return false;
    }
    if (!AiEntryPasses(w, i, e)) continue;
    stored = &e;
    if (!InZLimits(w, i)) continue;
    if (!InXLimits4(w, i, e)) continue;
    if (!MultiAi1(w, i)) return AiExit2(w, i, e, stored);
    return AiBak(w, i, stored);
  }
}
bool AiControl(EnemyWorld& w, int i, const AiEntry* table) {
  if (NmeDataFor(w, i).Byte(nme_rec::kWflg) != 0) {
    w.nmeJoy = 0;
    return false;
  }
  return AiControl1(w, i, table);
}
bool NmeAiControl(EnemyWorld& w, int i, const AiEntry* table) {
  if (!AiControl(w, i, table)) return false;
  return NmeAiTail(w, i);
}
bool NmeAiControl1(EnemyWorld& w, int i, const AiEntry* table) {
  if (!AiControl1(w, i, table)) return false;
  return NmeAiTail(w, i);
}

// multi_ai_1: count live attackers; the move is allowed when
// nobody is attacking from this side, or exactly one is and
// exactly one is on the other side.
bool MultiAi1(EnemyWorld& w, int i) {
  (void)i;
  w.aiNode = 0;
  w.aiNode2 = 0;
  for (int j = kMaxObjects - 1; j >= 0; --j) {
    if (j == w.plr) continue;
    if (!HiBit(w.ob.stat[j], obstat::On)) continue;
    if (LoBit(w.ob.stat1[j], obstat1_a::Ignore)) continue;
    if (LoBit(w.ob.stat1[j], obstat1_a::OtherSide)) {
      ++w.aiNode2;
      continue;
    }
    if (w.nme[GetNmeId(w, j)].Byte(nme_rec::kAttking) != 0) ++w.aiNode;
  }
  return w.aiNode < 1 || (w.aiNode == 1 && w.aiNode2 == 1);
}

// ne_others: is another live enemy standing on the far side
// (relative to this record's expected side)?
bool NeOthers(EnemyWorld& w, int i) {
  NmeRecord& rec = NmeDataFor(w, i);
  const int px = GetObX(w, w.plr);
  int count = 0;
  for (int j = kMaxObjects - 1; j >= 0; --j) {
    if (j == w.plr || j == i) continue;
    if (!HiBit(w.ob.stat[j], obstat::On)) continue;
    if (LoBit(w.ob.stat1[j], obstat1_a::Ignore)) continue;
    const uint8_t side = px > GetObX(w, j) ? 0xff : 0;
    if (side == rec.Byte(nme_rec::k2lr)) continue;
    ++count;
  }
  return count != 0;
}

void GetAiTableEntries(EnemyWorld& w, int i, const AiEntry* const* table) {
  NmeDataFor(w, i).aiTable = table[GetVaria(w, i)];
}

// walk_to: home in on the player, running the walk animation;
// returns true when an action should be picked instead.
bool WalkTo(EnemyWorld& w, int i) {
  NmeRecord& rec = NmeDataFor(w, i);
  // .act tail: clear walk_s, run the joy table, tas yes.
  auto act = [&]() {
    rec.SetByte(nme_rec::kWalkS, 0);
    AiJoytable(w, i);
    return true;
  };
  // .1aa: home in z first (NMES.S:9057). HomeZ is tas yes
  // only when aligned with oside clear (Q2 in BUGS.md).
  if (HomeZ(w, i)) {
    if (rec.Byte(nme_rec::kHomeX) != 0) return act();
    // .skp
    rec.SetByte(nme_rec::kHomeZ, 0xff);
    w.nmeWbail = false;
  }
  // .2: a probe bail re-enters at .skp once.
  if (w.nmeWbail) {
    rec.SetByte(nme_rec::kHomeZ, 0xff);
    w.nmeWbail = false;
  }
  if (rec.Byte(nme_rec::kHomeX) == 0) {
    if (HomeX(w, i)) {
      // .1: faced, then home in x registers.
      MakeFace(w, i);
      if (rec.Byte(nme_rec::kHomeZ) != 0) return act();
      rec.SetByte(nme_rec::kHomeX, 0xff);
      rec.SetByte(nme_rec::kOside, 0);
      w.nmeWbail = false;
    }
  }
  // .walk: walk toward via ai_control1; the stuck check
  // and walk anim are the .wlk/.an_wlk back half.
  rec.SetByte(nme_rec::kWalk, 0xff);
  if (!AiControl1(w, i, w.aiTableVec)) {
    if (w.ob.xpos[i] == static_cast<int16_t>(rec.Word(nme_rec::kLastX))) {
      if (w.ob.ypos[i] == static_cast<int16_t>(rec.Word(nme_rec::kLastY))) {
        return act();
      }
      rec.SetWord(nme_rec::kLastY, static_cast<uint16_t>(w.ob.ypos[i]));
    } else {
      rec.SetWord(nme_rec::kLastX, static_cast<uint16_t>(w.ob.xpos[i]));
    }
    if (rec.Byte(nme_rec::kWalkS) == 0) {
      rec.SetByte(nme_rec::kWalkS, 0xff);
      SetNmeAnim2(w, i, w.aiWalkAnm, w.aiWalkDel);
    }
    if (w.aiAnmRout != nullptr) w.aiAnmRout(w, i);
    return false;
  }
  return act();
}

// ---- Uzi gunman (nr19) ----
void UziAnim(EnemyWorld& w, int i) {
  w.spriteSet = kSprUzi;
  NmeAnimater(w, i);
}
void UziAnim2(EnemyWorld& w, int i, const int16_t* anm) {
  w.spriteSet = kSprUzi;
  Nme1Frame(w, i, anm);
}

namespace {
// Port rule (Tyler, 2026-12-04): the machine-gun man must
// step on-screen before firing. Visibility uses the same
// sprite geometry Frame() draws with (map-relative x, the
// frame handle, and the renderer's -128 sprite bias), and
// requires the whole sprite inside the 256px playfield.
bool UziVisible(EnemyWorld& w, int i) {
  int wc = 0, dc = 0;
  if (!NmeFrmInfo(kFrmUzi, w.ob.frm[i], wc, dc)) return false;
  int left = w.ob.xpos[i] - w.mapXP;
  if (!HiBit(w.ob.stat[i], obstat::XFlip)) {
    left -= w.ob.xoff[i];
  } else {
    const int d1 = static_cast<uint8_t>((wc << 3) - w.ob.xoff[i]);
    left -= d1;
    if (wc > 4) left += (wc - 4) * 8;
  }
  left -= 0x80;
  return left >= 0 &&
         left + (wc << 3) <= (w.WideGameplay() ? 400 : 256);
}
void UziClr(EnemyWorld& w, int i) {
  NmeClr(w, i);
  SetHiBit(w.ob.stat1[i], obstat1::Hit, false);
}
void SetUziHitlo(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 2);
  SetSfx(w, kSfxLightBody);
  SetNmeAnim2(w, i, kAnim_uzi_hitlo_anm, kAnimDel_uzi_hitlo_del);
}
void SetUziHithi(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 2);
  SetSfx(w, kSfxLightHead);
  SetNmeAnim2(w, i, kAnim_uzi_hithi_anm, kAnimDel_uzi_hithi_del);
}
void SetUziKoko(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 3);
  SetHiByte(w.ob.tmp2[i], 0);
  SetSfx(w, kSfxStrongBody);
  SetNmeAnim2(w, i, kAnim_uzi_koko_anm, kAnimDel_uzi_koko_del);
}
void SetUziFire(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 1);
  SetNmeAnim2(w, i, kAnim_uzi_fire_anm, kAnimDel_uzi_fire_del);
}
void SetUziDraw(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 5);
  SetNmeAnim2(w, i, kAnim_uzi_draw_anm, kAnimDel_uzi_draw_del);
}
void SetUziAway(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 6);
  SetNmeAnim2(w, i, kAnim_uzi_away_anm, kAnimDel_uzi_away_del);
}
void SetUziDead(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 4);
  SetNmeAnim2(w, i, kAnim_uzi_dead_anm, kAnimDel_uzi_dead_del);
  SetGun(w, w.ob.xpos[i], w.ob.ypos[i]);
  SetNmeInv(w, i);
  SetSfx(w, kSfxHitGround);
}
void UziHurt(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetHiBit(ob.stat[i], obstat::Ouch, false);
  const bool dead = HiBit(ob.stat[i], obstat::Dead);
  const bool big = HiByte(ob.tmp5[i]) >= 8;
  if (dead || big) {
    SetUziKoko(w, i);
  } else if (HiByte(ob.tmp4[i]) == 0) {
    SetUziHithi(w, i);
  } else {
    SetUziHitlo(w, i);
  }
}
void UziFireC(EnemyWorld& w, int i) {
  UziAnim(w, i);
  if (HiByte(w.ob.tmp7[i]) == 0 && LoByte(w.ob.tmp7[i]) == 4 &&
      UziVisible(w, i))
    SetUziBullet(w, i);
  if (static_cast<int8_t>(LoByte(w.ob.tmp7[i])) >= 0) return;
  UziClr(w, i);
}
void UziDrawAwayC(EnemyWorld& w, int i) {
  UziAnim(w, i);
  if (static_cast<int8_t>(LoByte(w.ob.tmp7[i])) >= 0) return;
  UziClr(w, i);
}
void UziHitC(EnemyWorld& w, int i) {
  UziAnim(w, i);
  if (static_cast<int8_t>(LoByte(w.ob.tmp7[i])) >= 0) return;
  NmeClrClr(w, i);
  SetHiBit(w.ob.stat1[i], obstat1::Hit, false);
}
void UziKoC(EnemyWorld& w, int i) {
  if (KfuParaG(w, i, kKnfKotab)) {
    SetUziDead(w, i);
    return;
  }
  KfuMove2A(w, i, 1);  // ko_xspd
  UziAnim(w, i);
}
void UziGetupC(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  ob.type[i] = static_cast<uint8_t>(ActorType::Enemy);
  DeclareType(w, i);
  NmeDataFor(w, i).SetWord(nme_rec::kKfuWspd, 1);
  ob.wid[i] = 0x18;
  ob.hig[i] = 0x40;
  ob.wido[i] = 8;
  ob.higo[i] = 4;
  GetAiTableEntries(w, i, kAiCont_AI_CONTENEMY);
  NmeClrClr(w, i);
  UziClr(w, i);
}
void UziDeadC(EnemyWorld& w, int i) {
  UziAnim(w, i);
  if (static_cast<int8_t>(LoByte(w.ob.tmp7[i])) >= 0) return;
  if (!HiBit(w.ob.stat[i], obstat::Dead)) {
    UziGetupC(w, i);
    return;
  }
  MakeNmeDie(w, i);
}
void UziStand(EnemyWorld& w, int i) {
  if (w.ob.frm[i] != 25) UziAnim2(w, i, kAnim_uzi_stnd_anm);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
}
void UziStepOutC(EnemyWorld& w, int i) {
  if (UziVisible(w, i)) {
    UziClr(w, i);
    return;
  }
  NmeRecord& rec = NmeDataFor(w, i);
  if (rec.Byte(nme_rec::kWalkS) == 0) {
    rec.SetByte(nme_rec::kWalkS, 0xff);
    SetNmeAnim2(w, i, kAnim_uzi_walk_anm, kAnimDel_uzi_walk_del);
  }
  const int wspd = static_cast<int16_t>(rec.Word(nme_rec::kKfuWspd));
  if (KfuXmove(w, i, wspd > 0 ? wspd : 1)) {
    UziClr(w, i);  // blocked by terrain/screen bound: back to AI
    return;
  }
  UziAnim(w, i);
}
}  // namespace

// set_uzi_bullet: spawn the uzi's bullet (type Bullet3) with
// its facing-dependent status words; on boss levels the
// shadow direction rides in stat2 (the Travers special case
// rewrites the shooter's own stat2 high byte too).
void SetUziBullet(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  const int b = GetFreeOb(w);
  if (b < 0) return;
  int y = ob.ypos[i] - 0x2b;
  int x = ob.xpos[i];
  if (HiBit(ob.stat[i], obstat::XFlip)) {
    ob.stat[b] = 0x1302;
    ob.stat1[b] = 0x0068;
    x -= 8;
  } else {
    ob.stat[b] = 0x1102;
    ob.stat1[b] = 0x0048;
    x += 4;
  }
  ob.xpos[b] = static_cast<int16_t>(x);
  uint16_t s2 = 0x4060;
  const int t2 = HiByte(ob.tmp2[i]);
  if (w.bossOn && (t2 & 1) == 0) s2 = t2 == 0 ? 0x4000 : 0x4070;
  ob.stat2[b] = s2;
  SetHiByte(ob.tmp1[b], 0x38);
  ob.tmp2[b] = 0;
  if (ob.type[i] == static_cast<uint8_t>(ActorType::Travers)) {
    // Original bug: move.b #%00110000,ob_stat2(a0) writes
    // slot 0's stat2 hi byte, not the bullet's.
    SetHiByte(ob.stat2[0], 0x30);
  }
  if (ob.type[i] == static_cast<uint8_t>(ActorType::Travers) &&
      (t2 & 1) == 0) {
    SetHiBit(ob.stat2[b], 0, true);  // y-speed bit in hi byte
    if (t2 == 2) {
      ob.tmp2[b] = 2;
    } else {
      ob.tmp2[b] = 1;
      SetLoBit(ob.stat1[b], obstat1_a::YMoveDir, true);
      y += 4;
    }
  }
  ob.ypos[b] = static_cast<int16_t>(y);
  ob.type[b] = static_cast<uint8_t>(ActorType::Bullet3);
  ob.feet[b] = ob.feet[i];
  ob.wid[b] = 0x10;
  ob.hig[b] = 4;
  ob.wido[b] = 8;
  ob.higo[b] = 2;
  ob.tmp8[b] = ob.tmp8[i];
  SetSfx(w, kSfxMachineGun);
}

// nr19: uzi gunman. A state machine on tmp1's low byte
// (0 = AI, 1 fire, 2 hit, 3 KO, 4 dead, 5 draw, 6 away),
// driven by the master AI; when killed outright it gets up
// again as a generic enemy.
void Nr19Uziman(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetShadow(w, i);
    DeclareType(w, i);
    NmeDataFor(w, i).SetWord(nme_rec::kKfuWspd, 1);
    ob.wid[i] = 0x20;
    ob.hig[i] = 0x40;
    ob.wido[i] = 8;
    ob.higo[i] = 4;
    GetAiTableEntries(w, i, kAiCont_AI_CONTGUNAUTO);
    UziAnim2(w, i, kAnim_uzi_stnd_anm);
    return;
  }
  MakeFace(w, i);
  if (HiBit(ob.stat[i], obstat::Ouch)) {
    UziHurt(w, i);
    return;
  }
  NmeRecord& rec = NmeDataFor(w, i);
  switch (LoByte(ob.tmp1[i])) {
    case 1: UziFireC(w, i); return;
    case 2: UziHitC(w, i); return;
    case 3: UziKoC(w, i); return;
    case 4: UziDeadC(w, i); return;
    case 5:
    case 6: UziDrawAwayC(w, i); return;
    case 7: UziStepOutC(w, i); return;  // port: step on-screen
    default: break;
  }
  // s_uzi_ai
  if (w.onLaddFlg) {
    UziStand(w, i);
    return;
  }
  bool joyPath = false;
  if (rec.Byte(nme_rec::kDelay) != 0) {
    rec.SetByte(nme_rec::kDelay,
                static_cast<uint8_t>(rec.Byte(nme_rec::kDelay) - 1));
    if (rec.Byte(nme_rec::kDelay) != 0) return;
    joyPath = true;
  } else if (rec.Byte(nme_rec::kChkJoy) != 0) {
    joyPath = true;
  }
  if (joyPath) {
    AiJoytable(w, i);
    if (w.nmeJoy == -1) return;
    if (w.nmeJoy == 0) {
      NmeClrBit(rec);
      if (!NmeAiControl(w, i, rec.aiTable)) {
        UziStand(w, i);
        return;
      }
    }
  } else if (rec.Byte(nme_rec::kWflg) == 0) {
    if (!NmeAiControl(w, i, rec.aiTable)) {
      UziStand(w, i);
      return;
    }
  } else {
    rec.SetByte(nme_rec::kAttking, 0xff);
    w.aiTableVec = rec.aiTable;
    w.aiWalkAnm = kAnim_uzi_walk_anm;
    w.aiWalkDel = kAnimDel_uzi_walk_del;
    w.aiAnmRout = &UziAnim;
    if (!WalkTo(w, i)) return;
  }
  // .act: a chosen action's joy byte dispatches the setters.
  if (w.nmeJoy == -1 || w.nmeJoy == 0) {
    UziStand(w, i);
    return;
  }
  rec.SetByte(nme_rec::kAttking, 0xff);
  if ((w.nmeJoy >> kJoyButA) & 1) {
    if (!UziVisible(w, i)) {
      // Step out toward the player instead of firing from
      // off-screen; the AI range edge can sit past the
      // playfield edge, so walk-to alone would stop short.
      SetLoByte(ob.tmp1[i], 7);
      UziStepOutC(w, i);
      return;
    }
    SetUziFire(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyUp) & 1) {
    SetUziDraw(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyDown) & 1) {
    SetUziAway(w, i);
    return;
  }
  UziStand(w, i);
}

// nr10: the rifleman's bullet. Flickers its frame every other
// frame (the advance is commented out in the original, so the
// frame never actually changes); 0xa0-frame lifetime.
void Nr10RflBullet(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    ob.tmp1[i] = 0xa000;
    ob.tmp2[i] = 0;
  }
  SetLoByte(ob.tmp1[i], static_cast<uint8_t>(LoByte(ob.tmp1[i]) ^ 1));
  if (LoByte(ob.tmp1[i]) == 0) GetFrm(w, i, ob.tmp2[i]);
  DecHiByte(ob.tmp1[i]);
  if (HiByte(ob.tmp1[i]) == 0) {
    ProjectileFin(w, i);
    return;
  }
  MoveObX(w, i);
  MoveObY(w, i);
  NmeDetBase(w, i, 4, -4, -8, 8, 8, -30);  // ndt_27
}

namespace {
// ---- Generic enemy (nr20, "khk") ----
// Shares the uzi man's sprite tables and AI shape, with
// punch/kick/roundhouse attacks and no gun to drop.
void KhkSetHit(EnemyWorld& w, int i, const int16_t* anm, const uint8_t* del) {
  SetNmeAnim2(w, i, anm, del);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
}
void SetKhkHitlo(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 1);
  SetSfx(w, kSfxLightBody);
  KhkSetHit(w, i, kAnim_khk_hitlo_anm, kAnimDel_khk_hitlo_del);
}
void SetKhkHithi(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 1);
  SetSfx(w, kSfxLightHead);
  KhkSetHit(w, i, kAnim_khk_hithi_anm, kAnimDel_khk_hithi_del);
}
void SetKhkKolo(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 2);
  SetSfx(w, kSfxStrongBody);
  SetHiByte(w.ob.tmp2[i], 0);
  KhkSetHit(w, i, kAnim_khk_kolo_anm, kAnimDel_khk_kolo_del);
}
void SetKhkKohi(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 2);
  SetSfx(w, kSfxStrongHead);
  SetHiByte(w.ob.tmp2[i], 0);
  KhkSetHit(w, i, kAnim_khk_kohi_anm, kAnimDel_khk_kohi_del);
}
void SetKhkDead(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 3);
  SetNmeInv(w, i);
  SetSfx(w, kSfxHitGround);
  KhkSetHit(w, i, kAnim_uzi_dead_anm, kAnimDel_uzi_dead_del);
}
void SetKhkPnch(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 4);
  SetSfx(w, kSfxKhkPunch);
  KhkSetHit(w, i, kAnim_khk_pnch_anm, kAnimDel_khk_pnch_del);
}
void SetKhkKick(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 5);
  SetSfx(w, kSfxKhkLoKick);
  KhkSetHit(w, i, kAnim_khk_kick_anm, kAnimDel_khk_kick_del);
}
void SetKhkRndh(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 6);
  SetSfx(w, kSfxKhkHiKick);
  KhkSetHit(w, i, kAnim_khk_rndh_anm, kAnimDel_khk_rndh_del);
}
void KhkHurt(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetHiBit(ob.stat[i], obstat::Ouch, false);
  const bool dead = HiBit(ob.stat[i], obstat::Dead);
  const bool big = HiByte(ob.tmp5[i]) >= 8;
  if (HiByte(ob.tmp4[i]) == 0) {
    if (dead || big) SetKhkKohi(w, i); else SetKhkHithi(w, i);
  } else {
    if (dead || big) SetKhkKolo(w, i); else SetKhkHitlo(w, i);
  }
}
void KhkAttackC(EnemyWorld& w, int i) {  // pnch/kick/rndh share this
  UziAnim(w, i);
  if (static_cast<int8_t>(LoByte(w.ob.tmp7[i])) >= 0) return;
  UziClr(w, i);
}
void KhkHitC(EnemyWorld& w, int i) {
  UziAnim(w, i);
  if (static_cast<int8_t>(LoByte(w.ob.tmp7[i])) >= 0) return;
  NmeClrClr(w, i);
  SetHiBit(w.ob.stat1[i], obstat1::Hit, false);
}
void KhkKoC(EnemyWorld& w, int i) {
  if (KfuParaG(w, i, kKnfKotab)) {
    SetKhkDead(w, i);
    return;
  }
  KfuMove2A(w, i, 1);  // ko_xspd
  UziAnim(w, i);
}
void KhkDeadC(EnemyWorld& w, int i) {
  UziAnim(w, i);
  if (static_cast<int8_t>(LoByte(w.ob.tmp7[i])) >= 0) return;
  if (!HiBit(w.ob.stat[i], obstat::Dead)) {
    NmeClrClr(w, i);
    SetHiBit(w.ob.stat1[i], obstat1::Hit, false);
    return;
  }
  MakeNmeDie(w, i);
}
void KhkStand(EnemyWorld& w, int i) {
  if (w.ob.frm[i] != 25) {
    UziAnim2(w, i, kAnim_khk_stnd_anm);
    NmeDetEndD0(w, i);
  }
  MakeFace(w, i);
}
}  // namespace

// nr20: generic enemy ("khk"). Same AI driver shape as the
// uziman; attacks are punch (but_a), kick (but_b) and
// roundhouse (but_c).
void Nr20Enemy(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetShadow(w, i);
    DeclareType(w, i);
    NmeDataFor(w, i).SetWord(nme_rec::kKfuWspd, 1);
    ob.wid[i] = 0x18;
    ob.hig[i] = 0x40;
    ob.wido[i] = 8;
    ob.higo[i] = 4;
    GetAiTableEntries(w, i, kAiCont_AI_CONTENEMY);
    UziAnim2(w, i, kAnim_khk_stnd_anm);
    return;
  }
  if (HiBit(ob.stat[i], obstat::Ouch)) {
    KhkHurt(w, i);
    return;
  }
  NmeRecord& rec = NmeDataFor(w, i);
  switch (LoByte(ob.tmp1[i])) {
    case 1: KhkHitC(w, i); return;
    case 2: KhkKoC(w, i); return;
    case 3: KhkDeadC(w, i); return;
    case 4:
    case 5:
    case 6: KhkAttackC(w, i); return;
    default: break;
  }
  // s_khk_ai (same shape as s_uzi_ai; .act2 does not re-flag
  // attking here, and stand re-poses before facing)
  if (w.onLaddFlg) {
    KhkStand(w, i);
    return;
  }
  bool joyPath = false;
  if (rec.Byte(nme_rec::kDelay) != 0) {
    rec.SetByte(nme_rec::kDelay,
                static_cast<uint8_t>(rec.Byte(nme_rec::kDelay) - 1));
    if (rec.Byte(nme_rec::kDelay) != 0) return;
    joyPath = true;
  } else if (rec.Byte(nme_rec::kChkJoy) != 0) {
    joyPath = true;
  }
  if (joyPath) {
    AiJoytable(w, i);
    if (w.nmeJoy == -1) return;
    if (w.nmeJoy == 0) {
      NmeClrBit(rec);
      if (!NmeAiControl(w, i, rec.aiTable)) {
        KhkStand(w, i);
        return;
      }
    }
  } else if (rec.Byte(nme_rec::kWflg) == 0) {
    if (!NmeAiControl(w, i, rec.aiTable)) {
      KhkStand(w, i);
      return;
    }
  } else {
    rec.SetByte(nme_rec::kAttking, 0xff);
    w.aiTableVec = rec.aiTable;
    w.aiWalkAnm = kAnim_uzi_walk_anm;
    w.aiWalkDel = kAnimDel_uzi_walk_del;
    w.aiAnmRout = &UziAnim;
    if (!WalkTo(w, i)) return;
  }
  if (w.nmeJoy == -1 || w.nmeJoy == 0) {
    KhkStand(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyButA) & 1) {
    SetKhkPnch(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyButB) & 1) {
    SetKhkKick(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyButC) & 1) {
    SetKhkRndh(w, i);
    return;
  }
  KhkStand(w, i);
}

// ---- Kungfu movement family (NMES.S) ----
// kfu_para_g: step the parabolic flight table (tmp2's high
// byte is the index); -128 (0x80) ends the flight.
bool KfuParaG(EnemyWorld& w, int i, const int8_t* table) {
  const int idx = HiByte(w.ob.tmp2[i]);
  SetHiByte(w.ob.tmp2[i], static_cast<uint8_t>(idx + 1));
  const int v = table[idx];
  if (v == -128) return true;
  w.ob.ypos[i] = static_cast<int16_t>(w.ob.ypos[i] + v);
  return false;
}
bool KfuPara(EnemyWorld& w, int i) { return KfuParaG(w, i, kKfuJumptab); }

namespace {
bool KfuMlft(EnemyWorld& w, int i, int d7, int bound) {
  Objects& ob = w.ob;
  if (ob.xpos[i] - w.mapXP <= bound) {
    w.nmeWbail = true;
    return true;
  }
  if (OuLft(w, i, 0, 2)) {
    w.nmeWbail = true;
    return true;
  }
  ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] - d7);
  w.nmeWbail = false;
  return false;
}
bool KfuMrte(EnemyWorld& w, int i, int d7, int bound) {
  Objects& ob = w.ob;
  if (ob.xpos[i] - w.mapXP > bound) {
    w.nmeWbail = true;
    return true;
  }
  if (OuRte(w, i, 0, 6)) {
    w.nmeWbail = true;
    return true;
  }
  ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] + d7);
  w.nmeWbail = false;
  return false;
}
}  // namespace
bool KfuXmoveF(EnemyWorld& w, int i, int d7) {
  // Wide mode (sweep D3, 2026-12-05): the non-A movers
  // get the same +144 right bound as the A variants.
  const int rBound = w.WideGameplay() ? 0x198 + 144 : 0x198;
  return HiBit(w.ob.stat[i], obstat::XFlip) ? KfuMrte(w, i, d7, rBound)
                                            : KfuMlft(w, i, d7, 0x52);
}
bool KfuXmove(EnemyWorld& w, int i, int d7) {
  const int rBound = w.WideGameplay() ? 0x198 + 144 : 0x198;
  return HiBit(w.ob.stat[i], obstat::XFlip) ? KfuMlft(w, i, d7, 0x52)
                                            : KfuMrte(w, i, d7, rBound);
}
bool KfuMove2(EnemyWorld& w, int i, int d7) {
  const int rBound = w.WideGameplay() ? 0x198 + 144 : 0x198;
  return LoBit(w.ob.stat[i], obstat_a::XHit) ? KfuMrte(w, i, d7, rBound)
                                             : KfuMlft(w, i, d7, 0x52);
}
bool KfuXmoveA(EnemyWorld& w, int i, int d7) {
  // Wide mode: the enemy screen bound moves out with
  // the view (Tyler, 2026-12-04 — enemies were caught
  // on the old 256px boundary).
  const int rBound = w.WideGameplay() ? 0x168 + 144 : 0x168;
  return HiBit(w.ob.stat[i], obstat::XFlip) ? KfuMlft(w, i, d7, 0x92)
                                            : KfuMrte(w, i, d7, rBound);
}
bool KfuMove2A(EnemyWorld& w, int i, int d7) {
  const int rBound = w.WideGameplay() ? 0x168 + 144 : 0x168;
  return LoBit(w.ob.stat[i], obstat_a::XHit) ? KfuMrte(w, i, d7, rBound)
                                             : KfuMlft(w, i, d7, 0x92);
}
void KfuYmove(EnemyWorld& w, int i, int d7) {
  w.ob.ypos[i] = static_cast<int16_t>(w.ob.ypos[i] + d7);
  w.ob.feet[i] = static_cast<int16_t>(w.ob.feet[i] + d7);
}
void KfuYmove2(EnemyWorld& w, int i, int d7) {
  w.ob.ypos[i] = static_cast<int16_t>(w.ob.ypos[i] + d7);
}
void KfuAnim(EnemyWorld& w, int i) {
  w.spriteSet = kSprKfu;
  NmeAnimater(w, i);
}
void KfuAnim2(EnemyWorld& w, int i, const int16_t* anm) {
  w.spriteSet = kSprKfu;
  Nme1Frame(w, i, anm);
}

namespace {
// Kungfu state codes (NMES.S equates).
constexpr int kKfuJumpc = 1, kKfuKicklc = 2, kKfuPunchc = 3,
              kKfuCrouchc = 4, kKfuBflipc = 5, kKfuGroinc = 6,
              kKfuSweepc = 7, kKfuSomec = 8, kKfuJkickc = 9,
              kKfuKickhc = 10, kKfuHitc = 11, kKfuKoc = 12,
              kKfuDeadc = 13, kKfuGetupc = 14, kKfuFallc = 15;

void SetKfuHit(EnemyWorld& w, int i, const int16_t* anm, const uint8_t* del,
               int sfx) {
  SetSfx(w, sfx);
  SetNmeAnim2(w, i, anm, del);
  SetLoByte(w.ob.tmp1[i], kKfuHitc);
  NmeDetEndD0(w, i);
  MakeFace(w, i);
}
void SetKfuKo(EnemyWorld& w, int i, const int16_t* anm, const uint8_t* del,
              int sfx) {
  SetSfx(w, sfx);
  SetNmeAnim2(w, i, anm, del);
  SetLoByte(w.ob.tmp1[i], kKfuKoc);
  SetHiByte(w.ob.tmp2[i], 0);
  NmeDetEndD0(w, i);
  MakeFace(w, i);
}
void SetKfuFall(EnemyWorld& w, int i) {
  NmeDataFor(w, i).SetWord(nme_rec::kKfuDex, 0);
  SetLoByte(w.ob.tmp1[i], kKfuFallc);
  NmeDetEndD0(w, i);
}
void SetKfuDead(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_kfu_dead_anm, kAnimDel_kfu_dead_del);
  SetLoByte(w.ob.tmp1[i], kKfuDeadc);
  NmeDetEndD0(w, i);
  SetNmeInv(w, i);
  SetSfx(w, kSfxHitGround);
}
void SetKfuGetup(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_kfu_getu_anm, kAnimDel_kfu_getu_del);
  SetLoByte(w.ob.tmp1[i], kKfuGetupc);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
}
void SetKfuJump(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_kfu_jump_anm, kAnimDel_kfu_jump_del);
  SetLoByte(w.ob.tmp1[i], kKfuJumpc);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
  SetSfx(w, kSfxKfuJump);
}
void SetKfuKickl(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_kfu_kckl_anm, kAnimDel_kfu_kckl_del);
  SetLoByte(w.ob.tmp1[i], kKfuKicklc);
  MakeFace(w, i);
  SetSfx(w, kSfxKfuLoKick);
}
void SetKfuKickh(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_kfu_kckh_anm, kAnimDel_kfu_kckh_del);
  SetLoByte(w.ob.tmp1[i], kKfuKickhc);
  MakeFace(w, i);
  SetSfx(w, kSfxKfuHiKick);
}
void SetKfuPunch(EnemyWorld& w, int i) {
  // Alternates right/left punch animations on tmp1's high byte.
  SetHiByte(w.ob.tmp1[i], static_cast<uint8_t>(HiByte(w.ob.tmp1[i]) ^ 1));
  if (HiByte(w.ob.tmp1[i]) != 0)
    SetNmeAnim2(w, i, kAnim_kfu_plft_anm, kAnimDel_kfu_plft_del);
  else
    SetNmeAnim2(w, i, kAnim_kfu_prte_anm, kAnimDel_kfu_prte_del);
  SetLoByte(w.ob.tmp1[i], kKfuPunchc);
  MakeFace(w, i);
  SetSfx(w, kSfxKfuPunch);
}
void SetKfuCrouch(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_kfu_crch_anm, kAnimDel_kfu_crch_del);
  SetLoByte(w.ob.tmp1[i], kKfuCrouchc);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
}
void SetKfuBckflip(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_kfu_back_anm, kAnimDel_kfu_back_del);
  SetLoByte(w.ob.tmp1[i], kKfuBflipc);
  NmeDetEndD0(w, i);
  SetSfx(w, kSfxKfuBackf);
  SetSfx(w, kSfxKfuBackf);  // the source plays it twice:
                          // `sfx backflip_s` + `sfx
                          // kfu_backf_sfx`, both = 37
                          // (BUGS.md P-07)
}
void SetKfuGroin(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_kfu_cpch_anm, kAnimDel_kfu_cpch_del);
  SetLoByte(w.ob.tmp1[i], kKfuGroinc);
  MakeFace(w, i);
  SetSfx(w, kSfxKfuGroin);
}
void SetKfuSweep(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_kfu_swep_anm, kAnimDel_kfu_swep_del);
  SetLoByte(w.ob.tmp1[i], kKfuSweepc);
  MakeFace(w, i);
  SetSfx(w, kSfxKfuSweep);
}
void SetKfuSommer(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_kfu_some_anm, kAnimDel_kfu_some_del);
  SetLoByte(w.ob.tmp1[i], kKfuSomec);
  SetHiByte(w.ob.tmp2[i], 0);
  NmeDetEndD0(w, i);
}
void SetKfuJkick(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_kfu_jkck_anm, kAnimDel_kfu_jkck_del);
  SetLoByte(w.ob.tmp1[i], kKfuJkickc);
  MakeFace(w, i);
  SetSfx(w, kSfxKfuJumpk);
}
// kfu_hurt_c: airborne states are knocked down by any hit.
bool KfuHurtC(const EnemyWorld& w, int i) {
  const int s = LoByte(w.ob.tmp1[i]);
  return s == kKfuFallc || s == kKfuJumpc || s == kKfuSomec || s == kKfuJkickc;
}
void KfuHurt(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetHiBit(ob.stat[i], obstat::Ouch, false);
  const bool dead = HiBit(ob.stat[i], obstat::Dead);
  const int limit = w.bossOn ? 4 : 8;
  const bool ko = dead || KfuHurtC(w, i) || HiByte(ob.tmp5[i]) >= limit;
  if (HiByte(ob.tmp4[i]) == 0) {
    if (ko)
      SetKfuKo(w, i, kAnim_kfu_kohi_anm, kAnimDel_kfu_kohi_del, kSfxStrongHead);
    else
      SetKfuHit(w, i, kAnim_kfu_hith_anm, kAnimDel_kfu_hith_del, kSfxLightHead);
  } else {
    if (ko)
      SetKfuKo(w, i, kAnim_kfu_kolo_anm, kAnimDel_kfu_kolo_del, kSfxStrongBody);
    else
      SetKfuHit(w, i, kAnim_kfu_hitl_anm, kAnimDel_kfu_hitl_del, kSfxLightBody);
  }
}
bool KfuSeqDone(const EnemyWorld& w, int i) {
  return static_cast<int8_t>(LoByte(w.ob.tmp7[i])) < 0;
}
void KfuHitC2(EnemyWorld& w, int i) {
  KfuAnim(w, i);
  if (!KfuSeqDone(w, i)) return;
  SetHiBit(w.ob.stat1[i], obstat1::Hit, false);
  NmeClrClr(w, i);
}
void KfuKoC2(EnemyWorld& w, int i) {
  if (KfuParaG(w, i, kKfuKotab)) {
    SetKfuFall(w, i);
    return;
  }
  KfuMove2A(w, i, 1);
  KfuAnim(w, i);
}
void KfuFallC2(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (ob.feet[i] <= ob.ypos[i]) {
    ob.ypos[i] = ob.feet[i];
    SetKfuDead(w, i);
    return;
  }
  NmeRecord& rec = NmeDataFor(w, i);
  rec.SetByte(nme_rec::kKfuDel,
              static_cast<uint8_t>((rec.Byte(nme_rec::kKfuDel) + 1) & 3));
  if (rec.Byte(nme_rec::kKfuDel) == 0)
    rec.SetByte(nme_rec::kKfuDex,
                static_cast<uint8_t>(rec.Byte(nme_rec::kKfuDex) + 1));
  KfuYmove2(w, i, rec.Byte(nme_rec::kKfuDex));
  KfuMove2A(w, i, 1);
  KfuAnim(w, i);
}
void KfuDeadC2(EnemyWorld& w, int i) {
  KfuAnim(w, i);
  if (!KfuSeqDone(w, i)) return;
  if (!HiBit(w.ob.stat[i], obstat::Dead)) {
    SetKfuGetup(w, i);
    return;
  }
  MakeNmeDie(w, i);
}
void KfuJumpC2(EnemyWorld& w, int i) {
  KfuAnim(w, i);
  if (KfuSeqDone(w, i)) SetKfuSommer(w, i);
}
void KfuCrouchC2(EnemyWorld& w, int i) {
  KfuAnim(w, i);
  if (!KfuSeqDone(w, i)) return;
  AiJoytable(w, i);
  if (w.nmeJoy != -1) {
    if ((w.nmeJoy >> kJoyButC) & 1) {
      SetKfuGroin(w, i);
      return;
    }
    if ((w.nmeJoy >> kJoyButB) & 1) {
      SetKfuSweep(w, i);
      return;
    }
  }
  NmeClr(w, i);
}
void KfuBackflipC2(EnemyWorld& w, int i) {
  KfuAnim(w, i);
  if (w.newNmeFrm) {
    const int idx = LoByte(w.ob.tmp7[i]) - 1;
    if (idx >= 0 && idx < 7) KfuXmoveF(w, i, kKfuBacktab[idx]);
    return;
  }
  if (KfuSeqDone(w, i)) NmeClr(w, i);
}
void KfuGetupC2(EnemyWorld& w, int i) {
  KfuAnim(w, i);
  if (!KfuSeqDone(w, i)) return;
  SetHiBit(w.ob.stat1[i], obstat1::Hit, false);
  NmeClrClr(w, i);
}
void KfuAttackC2(EnemyWorld& w, int i) {
  KfuAnim(w, i);
  if (KfuSeqDone(w, i)) NmeClr(w, i);
}
void KfuSommerC2(EnemyWorld& w, int i) {
  if (KfuPara(w, i)) {
    KfuAnim2(w, i, kAnim_kfu_stnd_anm);
    NmeDetEndD0(w, i);
    NmeClrClr(w, i);
    return;
  }
  KfuXmove(w, i, 2);
  KfuAnim(w, i);
  NmeRecord& rec = NmeDataFor(w, i);
  rec.SetByte(nme_rec::kWalk, 0);
  if (!NmeAiControl1(w, i, rec.aiTable)) return;
  if (w.nmeJoy == 0) return;
  if ((w.nmeJoy >> kJoyButB) & 1) SetKfuJkick(w, i);
}
void KfuJkickC2(EnemyWorld& w, int i) {
  if (KfuPara(w, i)) {
    SetLoByte(w.ob.tmp7[i], 0xff);
    NmeClr(w, i);
    return;
  }
  KfuXmove(w, i, 2);
  KfuAnim(w, i);
  if (KfuSeqDone(w, i)) {
    SetLoByte(w.ob.tmp7[i], 0xff);
    NmeClr(w, i);
  }
}
void KfuStand(EnemyWorld& w, int i) {
  if (w.ob.frm[i] != 7)  // kfustndfrm
    KfuAnim2(w, i, kAnim_kfu_stnd_anm);
  NmeDetEndD0(w, i);
  MakeFace(w, i);
}
}  // namespace

// nr3: kung fu guy. Fifteen states; the hurt setters return
// into the dispatch (the original bsr's kfu_hurt), so a fresh
// hit state animates the same frame.
void Nr3KungFu(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  DeclareType(w, i);
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetShadow(w, i);
    ob.tmp2[i] = 0;
    ob.tmp3[i] = 0;
    SetLoByte(ob.tmp7[i], 0xff);
    SetHiByte(ob.tmp7[i], 0);
    NmeDataFor(w, i).SetWord(nme_rec::kKfuWspd, 1);
    GetAiTableEntries(w, i, kAiCont_AI_CONTKUNGFU);
    ob.wid[i] = 0x18;
    ob.hig[i] = 0x30;
    ob.wido[i] = 8;
    ob.higo[i] = 4;
    KfuAnim2(w, i, kAnim_kfu_stnd_anm);
    return;
  }
  if (HiBit(ob.stat[i], obstat::Ouch)) KfuHurt(w, i);
  NmeRecord& rec = NmeDataFor(w, i);
  switch (LoByte(ob.tmp1[i])) {
    case kKfuJumpc: KfuJumpC2(w, i); return;
    case kKfuKicklc:
    case kKfuPunchc:
    case kKfuGroinc:
    case kKfuSweepc:
    case kKfuKickhc: KfuAttackC2(w, i); return;
    case kKfuCrouchc: KfuCrouchC2(w, i); return;
    case kKfuBflipc: KfuBackflipC2(w, i); return;
    case kKfuSomec: KfuSommerC2(w, i); return;
    case kKfuJkickc: KfuJkickC2(w, i); return;
    case kKfuHitc: KfuHitC2(w, i); return;
    case kKfuKoc: KfuKoC2(w, i); return;
    case kKfuDeadc: KfuDeadC2(w, i); return;
    case kKfuGetupc: KfuGetupC2(w, i); return;
    case kKfuFallc: KfuFallC2(w, i); return;
    default: break;
  }
  // s_kfu_ai
  if (w.onLaddFlg) {
    KfuStand(w, i);
    return;
  }
  bool joyPath = false;
  if (rec.Byte(nme_rec::kDelay) != 0) {
    rec.SetByte(nme_rec::kDelay,
                static_cast<uint8_t>(rec.Byte(nme_rec::kDelay) - 1));
    if (rec.Byte(nme_rec::kDelay) != 0) return;
    joyPath = true;
  } else if (rec.Byte(nme_rec::kChkJoy) != 0) {
    joyPath = true;
  }
  if (joyPath) {
    AiJoytable(w, i);
    if (w.nmeJoy == -1) return;
    if (w.nmeJoy == 0) {
      NmeClrBit(rec);
      if (!NmeAiControl(w, i, rec.aiTable)) {
        KfuStand(w, i);
        return;
      }
    }
  } else if (rec.Byte(nme_rec::kWflg) == 0) {
    if (!NmeAiControl(w, i, rec.aiTable)) {
      KfuStand(w, i);
      return;
    }
  } else {
    rec.SetByte(nme_rec::kAttking, 0xff);
    w.aiTableVec = rec.aiTable;
    w.aiWalkAnm = kAnim_kfu_walk_anm;
    w.aiWalkDel = kAnimDel_kfu_walk_del;
    w.aiAnmRout = &KfuAnim;
    if (!WalkTo(w, i)) return;
  }
  if (w.nmeJoy == -1 || w.nmeJoy == 0) {
    KfuStand(w, i);
    return;
  }
  rec.SetByte(nme_rec::kAttking, 0xff);
  if ((w.nmeJoy >> kJoyButA) & 1) {
    SetKfuJump(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyButB) & 1) {
    SetKfuKickl(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyUp) & 1) {
    SetKfuKickh(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyButC) & 1) {
    SetKfuPunch(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyDown) & 1) {
    SetKfuCrouch(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyLeft) & 1) {
    SetKfuBckflip(w, i);
    return;
  }
  KfuStand(w, i);
}

// ---- Knifemen (NMES.S) ----
bool ChkOffscrn(EnemyWorld& w, int i) {
  const int sx = w.ob.xpos[i] - w.mapXP;
  // Wide mode (sweep D2, 2026-12-05): throwers engage
  // across the full wide view, not just the classic
  // window.
  return sx > 0x82 && sx < 0x178 + (w.WideGameplay() ? 144 : 0);
}
void KnfAnim(EnemyWorld& w, int i) {
  w.spriteSet = kSprKnf;
  NmeAnimater(w, i);
}
void KnfAnim2(EnemyWorld& w, int i, const int16_t* anm) {
  w.spriteSet = kSprKnf;
  Nme1Frame(w, i, anm);
}

// set_knfknf: throw a Knife2 (two_knives=0: a single knife).
void SetKnfknf(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  const int s = GetFreeOb(w);
  if (s < 0) return;
  ob.frm[s] = 0;
  int x = ob.xpos[i];
  if (HiBit(ob.stat[i], obstat::XFlip)) {
    ob.stat1[s] = 0x0868;
    ob.stat[s] = 0x1302;
    x -= 0x18;
  } else {
    ob.stat1[s] = 0x0848;
    ob.stat[s] = 0x1102;
    x += 0x18;
  }
  x -= 4;
  ob.xpos[s] = static_cast<int16_t>(x);
  ob.stat2[s] = 0x4030;
  ob.types[s] = static_cast<uint16_t>(ActorType::Knife2);
  ob.type[s] = static_cast<uint8_t>(ActorType::Knife2);
  int y = ob.ypos[i];
  if (HiByte(ob.tmp3[i]) != 2) y -= 0x1a;
  y -= 0x18;
  ob.ypos[s] = static_cast<int16_t>(y);
  ob.feet[s] = ob.feet[i];
  ob.wid[s] = 0x10;
  ob.hig[s] = 4;
  ob.wido[s] = 8;
  ob.higo[s] = 2;
  ob.tmp8[s] = ob.tmp8[i];
  GetFrm(w, s, 0);
  NmeDetEndD0(w, s);
}

namespace {
// nr15 (dumb knifethrower) setters: state lives in tmp1a.
void SetKnfHit(EnemyWorld& w, int i, const int16_t* anm, const uint8_t* del,
               int sfx, bool ko) {
  SetLoByte(w.ob.tmp1[i], ko ? 2 : 1);
  SetSfx(w, sfx);
  if (ko) SetHiByte(w.ob.tmp2[i], 0);
  SetNmeAnim2(w, i, anm, del);
  NmeDetEndD0(w, i);
}
void SetKnfDead15(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 3);
  SetNmeAnim2(w, i, kAnim_knf_dead_anm, kAnimDel_knf_dead_del);
  SetSfx(w, kSfxHitGround);
}
void KnfHurt15(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetHiBit(ob.stat[i], obstat::Ouch, false);
  const bool ko = HiBit(ob.stat[i], obstat::Dead) || HiByte(ob.tmp5[i]) >= 8;
  if (HiByte(ob.tmp4[i]) == 0) {
    if (ko)
      SetKnfHit(w, i, kAnim_knf_kohi_anm, kAnimDel_knf_kohi_del, kSfxStrongHead, true);
    else
      SetKnfHit(w, i, kAnim_knf_hithi_anm, kAnimDel_knf_hithi_del, kSfxLightHead, false);
  } else {
    if (ko)
      SetKnfHit(w, i, kAnim_knf_kolo_anm, kAnimDel_knf_kolo_del, kSfxStrongBody, true);
    else
      SetKnfHit(w, i, kAnim_knf_hitlo_anm, kAnimDel_knf_hitlo_del, kSfxLightBody, false);
  }
}
// knf_dumb_act: the throw script walker (ai_tableknfthrw).
void KnfDumbAct(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (LoByte(ob.tmp3[i]) != 0) {
    KnfAnim(w, i);
    if (HiByte(ob.tmp7[i]) == 6 && LoByte(ob.tmp7[i]) == 3) {
      SetSfx(w, kSfxKnfThrow);
      SetKnfknf(w, i);
    }
    if (static_cast<int8_t>(LoByte(ob.tmp7[i])) < 0) SetLoByte(ob.tmp3[i], 0);
    return;
  }
  if (HiByte(ob.tmp2[i]) != 0) {
    SetHiByte(ob.tmp2[i], static_cast<uint8_t>(HiByte(ob.tmp2[i]) - 1));
    return;
  }
  if (!ChkOffscrn(w, i)) return;
  GetAiTable(w, i, kAiTable_AI_TABLEKNFTHRW);
  const int8_t* script = NmeDataFor(w, i).aiPnt;
  if (script == nullptr) return;
  int b;
  for (;;) {
    const int idx = LoByte(ob.tmp2[i]);
    SetLoByte(ob.tmp2[i], static_cast<uint8_t>(idx + 1));
    b = script[idx];
    if (b >= 0) break;
    SetLoByte(ob.tmp2[i], 0);
  }
  SetHiByte(ob.tmp3[i], static_cast<uint8_t>(b));
  if (b == 0) {
    SetHiByte(ob.tmp2[i], 32);
    SetLoByte(ob.tmp3[i], 0);
    return;
  }
  if (b == 1)
    SetNmeAnim2(w, i, kAnim_knf_sthrw_anm, kAnimDel_knf_sthrw_del);
  else
    SetNmeAnim2(w, i, kAnim_knf_kthrw_anm, kAnimDel_knf_kthrw_del);
  SetLoByte(ob.tmp3[i], 0xff);
  // Falls into .anm the same frame (NMES.S knf throw setup).
  KnfAnim(w, i);
  if (HiByte(ob.tmp7[i]) == 6 && LoByte(ob.tmp7[i]) == 3) {
    SetSfx(w, kSfxKnfThrow);
    SetKnfknf(w, i);
  }
  if (static_cast<int8_t>(LoByte(ob.tmp7[i])) < 0) SetLoByte(ob.tmp3[i], 0);
}
void KnfHitC15(EnemyWorld& w, int i) {
  KnfAnim(w, i);
  if (static_cast<int8_t>(LoByte(w.ob.tmp7[i])) < 0) {
    SetHiBit(w.ob.stat1[i], obstat1::Hit, false);
    NmeClr(w, i);
  }
}
void KnfKoC15(EnemyWorld& w, int i) {
  if (KfuParaG(w, i, kKnfKotab)) {
    SetKnfDead15(w, i);
    return;
  }
  KfuMove2A(w, i, 1);
  KnfAnim(w, i);
}
void KnfDeadC15(EnemyWorld& w, int i) {
  KnfAnim(w, i);
  if (static_cast<int8_t>(LoByte(w.ob.tmp7[i])) >= 0) return;
  if (!HiBit(w.ob.stat[i], obstat::Dead)) {
    NmeClr(w, i);  // set_knf_getup
    return;
  }
  MakeNmeDie(w, i);
}
}  // namespace

// nr15: knifeman 1, the scripted thrower.
void Nr15Knifeman1(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetShadow(w, i);
    ob.tmp6[i] = 0x80;
    DeclareType(w, i);
    KnfAnim2(w, i, kAnim_knf_sthrw_anm);
    ob.tmp2[i] = 0;
    ob.wid[i] = 0x20;
    ob.hig[i] = 0x40;
    ob.wido[i] = 8;
    ob.higo[i] = 4;
    return;
  }
  if (HiBit(ob.stat[i], obstat::Ouch)) {
    KnfHurt15(w, i);
    return;
  }
  switch (LoByte(ob.tmp1[i])) {
    case 1: KnfHitC15(w, i); return;
    case 2: KnfKoC15(w, i); return;
    case 3: KnfDeadC15(w, i); return;
    default:
      MakeFace(w, i);
      KnfDumbAct(w, i);
      return;
  }
}

namespace {
// nr21 (smart knifethrower) state codes.
constexpr int kKnfsBlockc = 1, kKnfsJumpc = 2, kKnfsSlashc = 3,
              kKnfsThrowc = 4, kKnfsJumpkc = 5, kKnfsHitc = 6,
              kKnfsKoc = 7, kKnfsDeadc = 8, kKnfsFallc = 9,
              kKnfsGetupc = 10;
void SetKnfs1(EnemyWorld& w, int i, const int16_t* anm, const uint8_t* del) {
  SetNmeAnim2(w, i, anm, del);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
}
void SetKnfsHit(EnemyWorld& w, int i, const int16_t* anm, const uint8_t* del,
                int sfx) {
  SetSfx(w, sfx);
  SetNmeAnim2(w, i, anm, del);
  SetLoByte(w.ob.tmp1[i], kKnfsHitc);
  NmeDetEndD0(w, i);
  MakeFace(w, i);
}
void SetKnfsKo(EnemyWorld& w, int i, const int16_t* anm, const uint8_t* del,
               int sfx) {
  SetSfx(w, sfx);
  SetNmeAnim2(w, i, anm, del);
  SetLoByte(w.ob.tmp1[i], kKnfsKoc);
  SetHiByte(w.ob.tmp2[i], 0);
  SetKnfs1(w, i, anm, del);
}
void SetKnfsDead(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_knf_dead_anm, kAnimDel_knf_dead_del);
  SetLoByte(w.ob.tmp1[i], kKnfsDeadc);
  NmeDetEndD0(w, i);
  SetNmeInv(w, i);
  SetSfx(w, kSfxHitGround);
}
void SetKnfsFall(EnemyWorld& w, int i) {
  NmeDataFor(w, i).SetWord(nme_rec::kKfuDex, 0);
  SetLoByte(w.ob.tmp1[i], kKnfsFallc);
  NmeDetEndD0(w, i);
}
void SetKnfsGetup(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], kKnfsGetupc);
  SetHiBit(w.ob.stat1[i], obstat1::Hit, false);
  SetKnfs1(w, i, kAnim_knfs_getu_anm, kAnimDel_knfs_getu_del);
}
void SetKnfsJump(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], kKnfsJumpc);
  w.ob.tmp2[i] = 0;
  SetSfx(w, kSfxKnfJump);
  SetKnfs1(w, i, kAnim_knfs_jump_anm, kAnimDel_knfs_jump_del);
}
void SetKnfsJumpk(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], kKnfsJumpkc);
  SetSfx(w, kSfxKnfJumpk);
  SetKnfs1(w, i, kAnim_knfs_jumpk_anm, kAnimDel_knfs_jumpk_del);
}
void SetKnfsSlash(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], kKnfsSlashc);
  SetSfx(w, kSfxKnfSlash);
  SetKnfs1(w, i, kAnim_knfs_slash_anm, kAnimDel_knfs_slash_del);
}
void SetKnfsThrow(EnemyWorld& w, int i) {
  if (!ChkOffscrn(w, i)) {
    NmeCcc(w, i);
    return;
  }
  SetHiByte(w.ob.tmp3[i], static_cast<uint8_t>(HiByte(w.ob.tmp3[i]) ^ 2));
  const bool stand = HiByte(w.ob.tmp3[i]) == 0;
  SetLoByte(w.ob.tmp1[i], kKnfsThrowc);
  SetSfx(w, kSfxKnfThrow);
  if (stand)
    SetKnfs1(w, i, kAnim_knf_sthrw_anm, kAnimDel_knf_sthrw_del);
  else
    SetKnfs1(w, i, kAnim_knf_kthrw_anm, kAnimDel_knf_kthrw_del);
}
void SetKnfsBlock(EnemyWorld& w, int i) {
  SetLoBit(w.ob.stat1[i], obstat1_a::Blocked, true);
  SetLoByte(w.ob.tmp1[i], kKnfsBlockc);
  SetSfx(w, kSfxKnfBlock);
  SetKnfs1(w, i, kAnim_knfs_blok_anm, kAnimDel_knfs_blok_del);
}
bool KnfsHurtC(const EnemyWorld& w, int i) {
  const int s = LoByte(w.ob.tmp1[i]);
  return s == kKnfsFallc || s == kKnfsJumpc || s == kKnfsJumpkc;
}
void KnfsHurt(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetHiBit(ob.stat[i], obstat::Ouch, false);
  const bool dead = HiBit(ob.stat[i], obstat::Dead);
  const bool ko = dead || KnfsHurtC(w, i) || HiByte(ob.tmp5[i]) >= 8;
  if (HiByte(ob.tmp4[i]) == 0) {
    if (ko)
      SetKnfsKo(w, i, kAnim_knf_kohi_anm, kAnimDel_knf_kohi_del, kSfxStrongHead);
    else
      SetKnfsHit(w, i, kAnim_knf_hithi_anm, kAnimDel_knf_hithi_del, kSfxLightHead);
  } else {
    if (ko)
      SetKnfsKo(w, i, kAnim_knf_kolo_anm, kAnimDel_knf_kolo_del, kSfxStrongBody);
    else
      SetKnfsHit(w, i, kAnim_knf_hitlo_anm, kAnimDel_knf_hitlo_del, kSfxLightBody);
  }
}
bool KnfsSeqDone(const EnemyWorld& w, int i) {
  return static_cast<int8_t>(LoByte(w.ob.tmp7[i])) < 0;
}
void KnfsStand(EnemyWorld& w, int i) {
  // .stand (NMES.S): stand frame if needed, then always
  // make_face + nme_detendd0.
  if (w.ob.frm[i] != 0) KnfAnim2(w, i, kAnim_knf_stnd_anm);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
}
}  // namespace

// nr21: knifeman 2, the smart thrower (full AI).
void Nr21Knifeman2(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  DeclareType(w, i);
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetShadow(w, i);
    ob.tmp2[i] = 0;
    ob.tmp3[i] = 0;
    SetHiByte(ob.tmp3[i], 2);
    SetLoByte(ob.tmp7[i], 0xff);
    SetHiByte(ob.tmp7[i], 0);
    NmeRecord& rec = NmeDataFor(w, i);
    rec.SetWord(nme_rec::kKfuWspd, 1);
    rec.SetByte(nme_rec::kHomeX, 0);
    rec.SetByte(nme_rec::kHomeZ, 0);
    ob.wid[i] = 0x20;
    ob.hig[i] = 0x38;
    ob.wido[i] = 8;
    ob.higo[i] = 4;
    GetAiTableEntries(w, i, kAiCont_AI_CONTKNIFEMAN);
    KnfAnim2(w, i, kAnim_knf_stnd_anm);
    return;
  }
  if (HiBit(ob.stat[i], obstat::Ouch)) {
    KnfsHurt(w, i);
    return;
  }
  NmeRecord& rec = NmeDataFor(w, i);
  switch (LoByte(ob.tmp1[i])) {
    case kKnfsBlockc: {
      BlockDown(w, i);
      KnfAnim(w, i);
      if (KnfsSeqDone(w, i)) {
        SetLoBit(ob.stat1[i], obstat1_a::Blocked, false);
        NmeClr(w, i);
      }
      return;
    }
    case kKnfsJumpc: {
      KnfAnim(w, i);
      if (static_cast<int8_t>(LoByte(ob.tmp7[i])) < 5) return;
      if (KfuPara(w, i)) {
        NmeClrClr(w, i);
        return;
      }
      KfuXmove(w, i, 2);
      rec.SetByte(nme_rec::kWalk, 0);
      if (!NmeAiControl1(w, i, rec.aiTable)) return;
      if (w.nmeJoy == 0) return;
      if ((w.nmeJoy >> kJoyButB) & 1) SetKnfsJumpk(w, i);
      return;
    }
    case kKnfsSlashc:
      KnfAnim(w, i);
      if (KnfsSeqDone(w, i)) NmeClr(w, i);
      return;
    case kKnfsThrowc:
      KnfAnim(w, i);
      if (KnfsSeqDone(w, i)) {
        NmeClr(w, i);
        return;
      }
      if (HiByte(ob.tmp7[i]) == 6 && LoByte(ob.tmp7[i]) == 3) SetKnfknf(w, i);
      return;
    case kKnfsJumpkc:
      if (KfuPara(w, i)) {
        NmeClr(w, i);
        return;
      }
      KfuXmove(w, i, 2);
      KnfAnim(w, i);
      NmeDetBase(w, i, 0x30, 0, -0x40, 0x30, 0x28, -17);  // dbox 0,-$40,$30,$28 d3=$30 ndt_14
      return;
    case kKnfsHitc:
      KnfAnim(w, i);
      if (KnfsSeqDone(w, i)) {
        SetHiBit(ob.stat1[i], obstat1::Hit, false);
        NmeClrClr(w, i);
      }
      return;
    case kKnfsKoc:
      KnfAnim(w, i);
      if (KfuParaG(w, i, kKfuKotab)) {
        SetKnfsFall(w, i);
        return;
      }
      KfuMove2A(w, i, 1);
      return;
    case kKnfsDeadc:
      KnfAnim(w, i);
      if (KnfsSeqDone(w, i)) {
        if (!HiBit(ob.stat[i], obstat::Dead))
          SetKnfsGetup(w, i);
        else
          MakeNmeDie(w, i);
      }
      return;
    case kKnfsFallc:
      if (ob.feet[i] <= ob.ypos[i]) {
        ob.ypos[i] = ob.feet[i];
        SetKnives(w, i);
        SetKnfsDead(w, i);
        return;
      }
      rec.SetByte(nme_rec::kKfuDel,
                  static_cast<uint8_t>((rec.Byte(nme_rec::kKfuDel) + 1) & 3));
      if (rec.Byte(nme_rec::kKfuDel) == 0)
        rec.SetByte(nme_rec::kKfuDex,
                    static_cast<uint8_t>(rec.Byte(nme_rec::kKfuDex) + 1));
      KfuYmove2(w, i, rec.Byte(nme_rec::kKfuDex));
      KfuMove2A(w, i, 1);
      KnfAnim(w, i);
      return;
    case kKnfsGetupc:
      KnfAnim(w, i);
      if (KnfsSeqDone(w, i)) {
        NmeClrClr(w, i);
        SetHiBit(ob.stat1[i], obstat1::Hit, false);
        NmeClr(w, i);
      }
      return;
    default: break;
  }
  // s_knfs_ai
  if (w.onLaddFlg) {
    KnfsStand(w, i);
    return;
  }
  bool joyPath = false;
  if (rec.Byte(nme_rec::kDelay) != 0) {
    rec.SetByte(nme_rec::kDelay,
                static_cast<uint8_t>(rec.Byte(nme_rec::kDelay) - 1));
    if (rec.Byte(nme_rec::kDelay) != 0) return;
    joyPath = true;
  } else if (rec.Byte(nme_rec::kChkJoy) != 0) {
    joyPath = true;
  }
  if (joyPath) {
    AiJoytable(w, i);
    if (w.nmeJoy == -1) return;
    if (w.nmeJoy == 0) {
      NmeClrBit(rec);
      if (!NmeAiControl(w, i, rec.aiTable)) {
        KnfsStand(w, i);
        return;
      }
    }
  } else if (rec.Byte(nme_rec::kWflg) == 0) {
    if (!NmeAiControl(w, i, rec.aiTable)) {
      KnfsStand(w, i);
      return;
    }
  } else {
    rec.SetByte(nme_rec::kAttking, 0xff);
    w.aiTableVec = rec.aiTable;
    w.aiWalkAnm = kAnim_knfs_walk_anm;
    w.aiWalkDel = kAnimDel_knfs_walk_del;
    w.aiAnmRout = &KnfAnim;
    if (!WalkTo(w, i)) return;
  }
  if (w.nmeJoy == -1 || w.nmeJoy == 0) {
    KnfsStand(w, i);
    return;
  }
  rec.SetByte(nme_rec::kAttking, 0xff);
  if ((w.nmeJoy >> kJoyButA) & 1) {
    SetKnfsJump(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyButC) & 1) {
    SetKnfsSlash(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyLeft) & 1) {
    SetKnfsThrow(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyUp) & 1) {
    SetKnfsBlock(w, i);
    return;
  }
  // Unmatched joy: original ends with bra nm_nxt (no stand).
}

namespace {
// ---- nr12 dynaman ----
void DynAnim(EnemyWorld& w, int i) {
  w.spriteSet = kSprDyn;
  NmeAnimater(w, i);
}
void DynAnim2(EnemyWorld& w, int i, const int16_t* anm) {
  w.spriteSet = kSprDyn;
  Nme1Frame(w, i, anm);
}
void SetArca(EnemyWorld& w, int s, int d3, int d4, int d5) {
  Objects& ob = w.ob;
  SetHiByte(ob.tmp1[s], 1);
  SetLoByte(ob.tmp1[s], 0);
  ob.tmp2[s] = static_cast<uint16_t>(d3);
  ob.tmp3[s] = static_cast<uint16_t>(d4);
  ob.tmp4[s] = static_cast<uint16_t>(d5);
}
// set_dynstk: spawn the dynamite stick on its arc.
void SetDynstk(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  const int s = GetFreeOb(w);
  if (s < 0) return;
  const int plr = w.plr;
  int d1, d2;
  if (w.chopFreak || HiBit(ob.stat[i], obstat::XFlip)) {
    d1 = ob.xpos[i];
    d2 = ob.xpos[plr];
  } else {
    d1 = ob.xpos[plr];
    d2 = ob.xpos[i];
  }
  d2 += 8;
  d1 -= d2;
  if (d1 < 0) d1 = 0;
  d1 >>= 4;
  d1 -= 3;
  if (d1 < 0) d1 = 0;
  if (d1 > 18) d1 = 18;
  if (w.chopFreak) {
    if (d1 <= 1)
      d1 = 0;
    else
      d1 -= 2;
  }
  const int base = d1 * 3;
  const int arcY = kN12Arcs[base];
  const int arcSpd = kN12Arcs[base + 1];
  int arcZ = kN12Arcs[base + 2];
  if (!HiBit(ob.stat[i], obstat::XFlip)) arcZ &= 0xff00;
  SetArca(w, s, arcSpd, arcY, arcZ);
  ob.types[s] = static_cast<uint16_t>(ActorType::Dynamite);
  ob.type[s] = static_cast<uint8_t>(ActorType::Dynamite);
  int x = ob.xpos[i];
  if (w.chopFlg || HiBit(ob.stat[i], obstat::XFlip)) {
    ob.stat[s] = 0x1302;
    SetLoByte(ob.stat1[s], 0x6a);
    SetHiByte(ob.stat2[s], 0x30);
    x -= 0x28;
  } else {
    ob.stat[s] = 0x1102;
    SetLoByte(ob.stat1[s], 0x4a);
    SetHiByte(ob.stat2[s], 0x30);
    x += 0x28;
  }
  SetHiByte(ob.stat1[s], 0x08);
  SetLoByte(ob.stat2[s], 0x20);
  // .s1 block (NMES.S:2259-2280) is skipped on the chopper
  // path: no z-speed, stat2 or, or YMoveDir writes there.
  if (!w.chopFlg) {
    int dz = static_cast<int>(ob.feet[plr]) - ob.feet[i];
    if (dz < 0) dz = -dz;
    dz >>= 3;
    const int zspd = kDynZSpd[dz < 16 ? dz : 15];
    SetHiByte(ob.stat2[s], static_cast<uint8_t>(HiByte(ob.stat2[s]) | 1));
    if (GetAbovBelo(w, i))
      SetLoBit(ob.stat1[s], obstat1_a::YMoveDir, false);
    else
      SetLoBit(ob.stat1[s], obstat1_a::YMoveDir, true);
    SetLoByte(ob.tmp6[s], static_cast<uint8_t>(zspd));
  }
  if (w.chopFlg) x += w.mapXP + w.pixXB;
  ob.xpos[s] = static_cast<int16_t>(x);
  int y;
  if (w.chopFreak) {
    ob.feet[s] = static_cast<int16_t>((0xe7 * 8) + 0x80);
    y = ob.ypos[i] - 0x18 + w.mapYP - w.pixYB;
  } else {
    ob.feet[s] = static_cast<int16_t>(ob.ypos[i] - 1);
    y = ob.feet[s] - 0x18;
    if (w.chopFlg) y += w.mapYP - w.pixYB;
  }
  ob.ypos[s] = static_cast<int16_t>(y);
  SetHiByte(ob.tmp8[s], static_cast<uint8_t>(-6));
  SetLoByte(ob.tmp8[s], static_cast<uint8_t>(-12));
  ob.wid[s] = 8;
  ob.hig[s] = 8;
  ob.wido[s] = 4;
  ob.higo[s] = 4;
  ob.ram[s] = ob.ram[i];
  NmeDetEndD0(w, s);
  Get1stFrm(w, s);
}
// dyn_throw: true while a throw is animating.
bool DynThrow(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (LoByte(ob.tmp1[i]) == 0) {
    if (HiByte(ob.tmp1[i]) != 0) {
      SetHiByte(ob.tmp1[i], static_cast<uint8_t>(HiByte(ob.tmp1[i]) - 1));
      return false;
    }
    if (!ChkOffscrn(w, i)) return false;
    const int8_t* script = NmeDataFor(w, i).aiPnt;
    if (script == nullptr) return false;
    int b;
    for (;;) {
      const int idx = LoByte(ob.tmp2[i]);
      SetLoByte(ob.tmp2[i], static_cast<uint8_t>(idx + 1));
      b = script[idx];
      if (b >= 0) break;
      SetLoByte(ob.tmp2[i], 0);
    }
    if (b == 0) {
      SetHiByte(ob.tmp1[i], 60);  // hz5060
      SetLoByte(ob.tmp1[i], 0);
      return false;
    }
    DeclareType(w, i);
    SetNmeAnim2(w, i, kAnim_dyn_thrw_anm, kAnimDel_dyn_thrw_del);
    SetHiByte(ob.tmp2[i], 0);
    SetLoByte(ob.tmp1[i], 0xff);
  }
  DynAnim(w, i);
  if (HiByte(ob.tmp7[i]) == 0 && LoByte(ob.tmp7[i]) == 4) {
    SetSfx(w, kSfxDynThrow);
    SetDynstk(w, i);
  }
  if (static_cast<int8_t>(LoByte(ob.tmp7[i])) < 0) {
    SetLoByte(ob.tmp1[i], 0);
    return false;
  }
  return true;
}
void SetDynHit(EnemyWorld& w, int i, const int16_t* anm, const uint8_t* del,
               int sfx, bool ko) {
  SetSfx(w, sfx);
  SetLoByte(w.ob.tmp3[i], ko ? 2 : 1);
  SetNmeAnim2(w, i, anm, del);
  if (ko) SetHiByte(w.ob.tmp2[i], 0);
  NmeDetEndD0(w, i);
}
void SetDynDead(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp3[i], 3);
  SetNmeAnim2(w, i, kAnim_kfu_dead_anm, kAnimDel_kfu_dead_del);
  NmeDetEndD0(w, i);
  SetSfx(w, kSfxHitGround);
}
void DynHurt(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (LoByte(ob.tmp3[i]) != 0) {
    SetType(w, i, static_cast<int>(ActorType::KungFu));
    switch (LoByte(ob.tmp3[i])) {
      case 1:  // dyn_hit
        KfuAnim(w, i);
        if (static_cast<int8_t>(LoByte(ob.tmp7[i])) < 0) {
          SetHiBit(ob.stat1[i], obstat1::Hit, false);
          SetHiBit(ob.stat[i], obstat::Ouch, false);
          SetLoByte(ob.tmp3[i], 0);
          SetHiByte(ob.tmp2[i], 0);
        }
        return;
      case 2:  // dyn_ko
        if (KfuParaG(w, i, kKnfKotab)) {
          SetDynDead(w, i);
          return;
        }
        KfuMove2A(w, i, 1);
        KfuAnim(w, i);
        return;
      case 3:  // dyn_dead
        KfuAnim(w, i);
        if (static_cast<int8_t>(LoByte(ob.tmp7[i])) < 0) MakeNmeDie(w, i);
        return;
      default: return;
    }
  }
  const bool ko = HiBit(ob.stat[i], obstat::Dead) || HiByte(ob.tmp5[i]) >= 8;
  if (HiByte(ob.tmp4[i]) == 0) {
    if (ko)
      SetDynHit(w, i, kAnim_kfu_kohi_anm, kAnimDel_kfu_kohi_del, kSfxStrongHead, true);
    else
      SetDynHit(w, i, kAnim_kfu_hith_anm, kAnimDel_kfu_hith_del, kSfxLightHead, false);
  } else {
    if (ko)
      SetDynHit(w, i, kAnim_kfu_kolo_anm, kAnimDel_kfu_kolo_del, kSfxStrongBody, true);
    else
      SetDynHit(w, i, kAnim_kfu_hitl_anm, kAnimDel_kfu_hitl_del, kSfxLightBody, false);
  }
}
}  // namespace

// nr12: dynaman. Poses as a kungfu guy when hurt; throws
// arcing dynamite on the kfuthrw script.
void Nr12Dynaman(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetShadow(w, i);
    ob.tmp2[i] = 0;
    NmeDetEndD0(w, i);
    ob.wid[i] = 0x20;
    ob.hig[i] = 0x40;
    ob.wido[i] = 8;
    ob.higo[i] = 4;
    GetAiTable(w, i, kAiTable_AI_TABLEKNFTHRW);
    KfuAnim2(w, i, kAnim_kfu_stnd_anm);
    return;
  }
  if (HiBit(ob.stat[i], obstat::Ouch)) {
    DynHurt(w, i);
    return;
  }
  MakeFace(w, i);
  if (DynThrow(w, i)) return;
  if (HiByte(ob.tmp2[i]) == 0) {
    SetHiByte(ob.tmp2[i], 0xff);
    SetType(w, i, static_cast<int>(ActorType::KungFu));
    KfuAnim2(w, i, kAnim_kfu_stnd_anm);
  }
}

// arca: the shared arc physics (mobx + fixed-point gravity).
// tmp2 packs velocity: low byte = speed, high byte = gravity
// accumulator; tmp3's low byte is gravity; tmp1's high byte
// is the up/down direction, flipping at the apex.
void Arca(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  const int dx = HiByte(ob.tmp4[i]);
  if (LoBit(ob.stat1[i], obstat1_a::XMoveDir))
    ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] - dx);
  else
    ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] + dx);
  if (HiByte(ob.tmp1[i]) == 0) {
    const int vel = LoByte(ob.tmp2[i]);
    ob.ypos[i] = static_cast<int16_t>(ob.ypos[i] + vel);
    if (static_cast<int8_t>(vel) < 6) {
      const int sum = HiByte(ob.tmp2[i]) + LoByte(ob.tmp3[i]);
      SetHiByte(ob.tmp2[i], static_cast<uint8_t>(sum));
      if (sum > 0xff) SetLoByte(ob.tmp2[i], static_cast<uint8_t>(vel + 1));
    }
  } else {
    const int diff = HiByte(ob.tmp2[i]) - LoByte(ob.tmp3[i]);
    SetHiByte(ob.tmp2[i], static_cast<uint8_t>(diff));
    if (diff < 0) {
      const int nv = static_cast<int8_t>(LoByte(ob.tmp2[i])) - 1;
      SetLoByte(ob.tmp2[i], static_cast<uint8_t>(nv));
      if (nv <= 0) {
        SetHiByte(ob.tmp1[i], static_cast<uint8_t>(HiByte(ob.tmp1[i]) ^ 1));
        ob.tmp2[i] = 0x8000;
      }
    }
    ob.ypos[i] = static_cast<int16_t>(ob.ypos[i] - LoByte(ob.tmp2[i]));
  }
}

// set_explode: spawn an explosion on the thrower.
void SetExplode(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  const int s = GetFreeOb(w);
  if (s < 0) return;
  SetSfx(w, kSfxExplosion2);
  ob.types[s] = static_cast<uint16_t>(ActorType::Explosion);
  ob.type[s] = static_cast<uint8_t>(ActorType::Explosion);
  ob.stat[s] = 0x0182;
  ob.stat1[s] = 0x0848;
  SetHiByte(ob.stat2[s], 0);
  SetLoByte(ob.stat2[s], static_cast<uint8_t>(0x30 | (GetNmeId(w, i) + 1)));
  ob.xpos[s] = ob.xpos[i];
  if (w.chopFlg) {
    SetLoBit(ob.stat2[s], obstat2_a::ZTect, true);
    if (!w.chopFreak) {
      ob.ypos[s] = ob.ypos[i];
    } else {
      ob.feet[s] = ob.feet[i];
      ob.ypos[s] = ob.feet[i];
    }
  } else {
    ob.feet[s] = ob.feet[i];
    ob.ypos[s] = ob.feet[i];
  }
  ob.frm[s] = 0;
  SetHiByte(ob.tmp8[s], static_cast<uint8_t>(-6));
  SetLoByte(ob.tmp8[s], static_cast<uint8_t>(-16));
  ob.wid[s] = 0x20;
  ob.hig[s] = 0x30;
  ob.wido[s] = 8;
  ob.higo[s] = 8;
  ob.ram[s] = static_cast<uint16_t>(ob.ram[i] + 0xa00);  // dyn_len
  NmeDetBase(w, s, 0, -0x18, -0x20, 0x30, 0x40, -15);  // ndt_12 explosion
}

namespace {
// Single-word frame "sequences" (NANIMDAT.S dc.w data).
constexpr int16_t kRokStndFrm[] = {16};
constexpr int16_t kRokPileFrm[] = {0};
void RokAnim(EnemyWorld& w, int i) {
  w.spriteSet = kSprRok;
  NmeAnimater(w, i);
}
void RokAnim2(EnemyWorld& w, int i, const int16_t* anm) {
  w.spriteSet = kSprRok;
  Nme1Frame(w, i, anm);
}
void SetRokHit(EnemyWorld& w, int i, const int16_t* anm, const uint8_t* del,
               int sfx, bool ko) {
  SetHiByte(w.ob.tmp1[i], ko ? 2 : 1);
  SetSfx(w, sfx);
  if (ko) SetHiByte(w.ob.tmp2[i], 0);
  SetNmeAnim2(w, i, anm, del);
}
void SetRokDead(EnemyWorld& w, int i) {
  SetHiByte(w.ob.tmp1[i], 3);
  SetNmeAnim2(w, i, kAnim_rok_dead_anm, kAnimDel_rok_dead_del);
  SetSfx(w, kSfxHitGround);
}
void RokHurt(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  const bool ko = HiBit(ob.stat[i], obstat::Dead) || HiByte(ob.tmp5[i]) >= 8;
  if (HiByte(ob.tmp4[i]) == 0) {
    if (ko)
      SetRokHit(w, i, kAnim_rok_kohi_anm, kAnimDel_rok_kohi_del, kSfxStrongHead, true);
    else
      SetRokHit(w, i, kAnim_rok_hithi_anm, kAnimDel_rok_hithi_del, kSfxLightHead, false);
  } else {
    if (ko)
      SetRokHit(w, i, kAnim_rok_kolo_anm, kAnimDel_rok_kolo_del, kSfxStrongBody, true);
    else
      SetRokHit(w, i, kAnim_rok_hitlo_anm, kAnimDel_rok_hitlo_del, kSfxLightBody, false);
  }
}
}  // namespace

// set_bigrock: the rockman's rock (nr17).
void SetBigrock(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  const int s = GetFreeOb(w);
  if (s < 0) return;
  int x = ob.xpos[i];
  if (HiBit(ob.stat[i], obstat::XFlip)) {
    ob.stat1[s] = 0x0868;
    ob.stat[s] = 0x1300;
    x += 4;
  } else {
    ob.stat1[s] = 0x0848;
    ob.stat[s] = 0x1100;
    x -= 4;
  }
  ob.xpos[s] = static_cast<int16_t>(x);
  ob.stat2[s] = 0x40b0;
  ob.types[s] = static_cast<uint16_t>(ActorType::RockmanRock);
  ob.type[s] = static_cast<uint8_t>(ActorType::RockmanRock);
  ob.ypos[s] = static_cast<int16_t>(ob.ypos[i] - 0x48);
  ob.feet[s] = ob.feet[i];
  ob.wid[s] = 0x10;
  ob.hig[s] = 4;
  ob.wido[s] = 8;
  ob.higo[s] = 2;
  ob.tmp8[s] = ob.tmp8[i];
  SetHiByte(ob.tmp5[s], static_cast<uint8_t>(i));  // thrower slot
}

// nr16: rockman (strongman's rock thrower, scripted).
void Nr16Rockman(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetShadow(w, i);
    DeclareType(w, i);
    RokAnim2(w, i, kRokStndFrm);
    ob.wid[i] = 0x20;
    ob.hig[i] = 0x40;
    ob.wido[i] = 8;
    ob.higo[i] = 4;
    GetAiTable(w, i, kAiTable_AI_TABLESTGTHRW);
    return;
  }
  if (HiBit(ob.stat[i], obstat::Ouch)) {
    switch (HiByte(ob.tmp1[i])) {
      case 1:  // rok_hit_c
        RokAnim(w, i);
        if (static_cast<int8_t>(LoByte(ob.tmp7[i])) < 0) {
          ob.tmp1[i] = 0;
          SetHiBit(ob.stat1[i], obstat1::Hit, false);
          SetHiBit(ob.stat[i], obstat::Ouch, false);
        }
        return;
      case 2:  // rok_ko_c
        if (KfuParaG(w, i, kKnfKotab)) {
          SetRokDead(w, i);
          return;
        }
        KfuMove2A(w, i, 1);
        RokAnim(w, i);
        return;
      case 3:  // rok_dead_c
        RokAnim(w, i);
        if (static_cast<int8_t>(LoByte(ob.tmp7[i])) < 0) MakeNmeDie(w, i);
        return;
      default:
        RokHurt(w, i);
        return;
    }
  }
  if (LoByte(ob.tmp3[i]) != 0) {
    RokAnim(w, i);
    if (HiByte(ob.tmp7[i]) == 0 && LoByte(ob.tmp7[i]) == 3) {
      SetSfx(w, kSfxStrThrow);
      SetBigrock(w, i);
    }
    if (static_cast<int8_t>(LoByte(ob.tmp7[i])) < 0) SetLoByte(ob.tmp3[i], 0);
    return;
  }
  MakeFace(w, i);
  if (HiByte(ob.tmp3[i]) != 0) {
    SetHiByte(ob.tmp3[i], static_cast<uint8_t>(HiByte(ob.tmp3[i]) - 1));
    return;
  }
  if (!ChkOffscrn(w, i)) return;
  const int8_t* script = NmeDataFor(w, i).aiPnt;
  if (script == nullptr) return;
  int b;
  for (;;) {
    const int idx = LoByte(ob.tmp2[i]);
    SetLoByte(ob.tmp2[i], static_cast<uint8_t>(idx + 1));
    b = script[idx];
    if (b >= 0) break;
    SetLoByte(ob.tmp2[i], 0);
  }
  if (b == 0) {
    SetHiByte(ob.tmp3[i], 32);
    SetLoByte(ob.tmp3[i], 0);
    return;
  }
  SetNmeAnim2(w, i, kAnim_rok_thrw_anm, kAnimDel_rok_thrw_del);
  SetLoByte(ob.tmp3[i], 0xff);
  // Falls into .throw the same frame (NMES.S rok setup).
  RokAnim(w, i);
  if (HiByte(ob.tmp7[i]) == 0 && LoByte(ob.tmp7[i]) == 3) {
    SetSfx(w, kSfxStrThrow);
    SetBigrock(w, i);
  }
  if (static_cast<int8_t>(LoByte(ob.tmp7[i])) < 0) SetLoByte(ob.tmp3[i], 0);
}

namespace {
void SetRokarc(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  const int plr = w.plr;
  int d1, d2;
  if (HiBit(ob.stat[i], obstat::XFlip)) {
    d1 = ob.xpos[i];
    d2 = ob.xpos[plr];
  } else {
    d1 = ob.xpos[plr];
    d2 = ob.xpos[i];
  }
  d1 += 0x28;
  d2 += 0x10;
  d1 -= d2;
  if (d1 < 0) d1 = 0;
  d1 >>= 4;
  d1 -= 3;
  if (d1 < 0) d1 = 0;
  if (d1 > 18) d1 = 18;
  const int base = d1 * 3;
  int d5 = kN12Arcs[base + 2];
  if (!HiBit(ob.stat[i], obstat::XFlip)) d5 &= 0xff00;
  SetArca(w, i, kN12Arcs[base + 1], kN12Arcs[base], d5);
}
void RockTst(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (LoBit(ob.stat[i], obstat_a::Shadow) && ob.ypos[i] >= ob.feet[i])
    SetLoBit(ob.stat[i], obstat_a::Shadow, false);
  if (ob.frm[i] == 17 || ob.frm[i] == 18) return;  // rck1 / rck1a
  if (HiByte(ob.tmp1[i]) != 0) return;
  GetFrm(w, i, (w.levnum == 5 || w.levnum == 8) ? 2 : 0);
}
void RockFall(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  ob.ypos[i] = static_cast<int16_t>(ob.ypos[i] + HiByte(ob.tmp2[i]));
  SetLoByte(ob.tmp2[i], static_cast<uint8_t>((LoByte(ob.tmp2[i]) + 1) & 3));
  if (LoByte(ob.tmp2[i]) == 0)
    SetHiByte(ob.tmp2[i], static_cast<uint8_t>(HiByte(ob.tmp2[i]) + 1));
  RockTst(w, i);
}
}  // namespace

// nr17: the rockman's rock: wind-up steps, arc flight, fall.
void Nr17Rock(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    ob.tmp6[i] = 0x09ff;
    NmeDetEndD0(w, i);
    // Falls into .ok the same frame (NMES.S nr17 setup).
  }
  const int phase = LoByte(ob.tmp6[i]);
  if (phase == 3) {
    NmeDetBase(w, i, 0, -0x10, -0x18, 0x20, 0x18, -16);  // ndt_13 rock
    Arca(w, i);
    RockTst(w, i);
    return;
  }
  if (phase == 4) {
    RockFall(w, i);
    return;
  }
  const int thr = HiByte(ob.tmp5[i]);
  if (thr >= 0 && thr < kMaxObjects && HiBit(ob.stat[thr], obstat::Ouch)) {
    SetLoByte(ob.tmp6[i], 4);
    ob.tmp2[i] = 0;
    RockFall(w, i);
    return;
  }
  const int limit = (phase == 2) ? 6 : 11;
  SetHiByte(ob.tmp6[i], static_cast<uint8_t>(HiByte(ob.tmp6[i]) + 1));
  if (HiByte(ob.tmp6[i]) != limit) return;
  const int np = static_cast<uint8_t>(phase + 1);
  SetLoByte(ob.tmp6[i], static_cast<uint8_t>(np));
  SetHiByte(ob.tmp6[i], 0);
  int frmIdx = 0;
  if (np == 1) {
    if (HiBit(ob.stat[i], obstat::XFlip))
      ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] + 0xb);
    else
      ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] - 0xb);
    frmIdx = 1;
  } else if (np == 2) {
    if (HiBit(ob.stat[i], obstat::XFlip))
      ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] - 0x38);
    else
      ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] + 0x38);
    SetLoBit(ob.stat[i], obstat_a::Shadow, true);
    SetRokarc(w, i);
    frmIdx = 1;
  } else if (np == 3) {
    NmeDetBase(w, i, 0, -0x10, -0x18, 0x20, 0x18, -16);  // ndt_13 rock
    Arca(w, i);
    RockTst(w, i);
    return;
  }
  if (w.levnum == 5 || w.levnum == 8) frmIdx += 2;
  GetFrm(w, i, frmIdx);
}

// nr18: rockpile (static scenery with a type).
void Nr18Rockpile(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (HiBit(ob.stat[i], obstat::Set)) return;
  SetHiBit(ob.stat[i], obstat::Set, true);
  DeclareType(w, i);
  RokAnim2(w, i, kRokPileFrm);
  ob.wid[i] = 0x50;
  ob.hig[i] = 0;
  ob.wido[i] = 8;
  ob.higo[i] = 0;
}

namespace {
void CmpAnim(EnemyWorld& w, int i) {
  w.spriteSet = kSprCmp;
  NmeAnimater(w, i);
}
void CmpAnim2(EnemyWorld& w, int i, const int16_t* anm) {
  w.spriteSet = kSprCmp;
  Nme1Frame(w, i, anm);
}
}  // namespace

// nr24: campfire. Lights when the player gets close above.
void Nr24Campfire(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  const int varia = GetVaria(w, i);
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetShadow(w, i);
    DeclareType(w, i);
    if (varia != 0) {
      CmpAnim2(w, i, kAnim_cmp_out_anm);
      return;
    }
    SetNmeAnim2(w, i, kAnim_cmp_fire_anm, kAnimDel_cmp_fire_del);
    return;
  }
  if (varia != 0) return;
  if (w.campfireOn == 0 && !w.onLaddFlg) {
    if (GetProxY(w, i, 0x30)) {  // player within ±0x30 in y
      w.campfireOn = 0xff;
      w.campfireY = static_cast<int16_t>(ob.ypos[i] + 9);
      if (WhichSide(w, i)) {
        // Player right of the fire: target right side, lr set
        // (NMES.S campfire: which_side yes falls through).
        w.campfireX = static_cast<int16_t>(ob.xpos[i] + 0x20);
        w.campfireLr = 0xff;
      } else {
        w.campfireX = static_cast<int16_t>(ob.xpos[i] - 0x20);
        w.campfireLr = 0;
      }
      w.campfireUpdn = 0;
      if (!GetAbovBelo(w, i)) w.campfireUpdn = 0xff;
    }
  }
  CmpAnim(w, i);
}

namespace {
void AvaMove(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetLoByte(ob.tmp1[i], static_cast<uint8_t>(LoByte(ob.tmp1[i]) ^ 3));
  const int d1 = LoByte(ob.tmp1[i]);
  ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] + d1);
  w.pixXB = static_cast<int16_t>(w.pixXB + d1);
  w.avaBx = static_cast<int16_t>(w.avaBx + d1);
  if ((d1 & 1) == 0) {
    ob.ypos[i] = static_cast<int16_t>(ob.ypos[i] + 1);
    w.pixYB = static_cast<int16_t>(w.pixYB - 1);
  }
}
}  // namespace

// set_ava_head: spawn the five avalanche head objects.
void SetAvaHead(EnemyWorld& w, int i) {
  (void)i;
  Objects& ob = w.ob;
  int d6 = 10;
  for (int d1 = 4; d1 >= 0; --d1, ++d6) {
    const int s = GetFreeOb(w);
    if (s < 0) return;
    ob.frm[s] = 0;
    ob.stat[s] = 0x7140;
    ob.stat1[s] = 0x0040;
    ob.stat2[s] = static_cast<uint16_t>(0x0080 + d6);
    ob.types[s] = static_cast<uint16_t>(ActorType::Avahead);
    ob.type[s] = static_cast<uint8_t>(ActorType::Avahead);
    ob.feet[s] = static_cast<int16_t>(d1);
    ob.wid[s] = 0x18;
    ob.hig[s] = 0x18;
    ob.wido[s] = 4;
    ob.higo[s] = 4;
    ob.nrg[s] = 56;  // max_nrg
    ob.tmp1[s] = static_cast<uint16_t>((d1 << 8) | d1);
    ob.tmp2[s] = 0;
  }
}

// nr22: avalanche boss controller. Drives plane B's scroll
// position from the avalanch_ai speed script.
void Nr22Avalanche(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    w.dnldAva = true;
    SetLoByte(ob.tmp1[i], 1);
    w.avaScrlB = static_cast<uint16_t>(0xe000 + 42 * 2);  // scrl_b_base
    SetAvaHead(w, i);
    w.bFxNum = 3;
    w.pixXB = static_cast<int16_t>(0xff60 - 0x80);
    w.pixYB = static_cast<int16_t>(0xfff8);
    w.avaAx = 0;
    w.avaBx = 0;
    w.avaSlowAcc = 0;
    SetSfx(w, 58);  // avalanche_s
    return;
  }
  if (w.pixYB < static_cast<int16_t>(0xfc80 - 0x100)) {
    w.avaSpeed = 0;
    return;
  }
  SetHiByte(ob.tmp3[i], static_cast<uint8_t>(HiByte(ob.tmp3[i]) + 1));
  while (w.avaBx - 0x10 - w.avaAx < 0) AvaMove(w, i);  // .lbak: bpl exits
  w.avaPos = static_cast<int16_t>(w.avaBx - w.avaAx);
  w.avaX = ob.xpos[i];
  w.avaY = ob.ypos[i];
  if (w.avaPos >= 0xc0) {
    w.avaSpeed = 0;
    return;
  }
  SetLoByte(ob.tmp2[i], static_cast<uint8_t>((LoByte(ob.tmp2[i]) + 1) & 0xf));
  if (LoByte(ob.tmp2[i]) == 0)
    SetHiByte(ob.tmp2[i], static_cast<uint8_t>(HiByte(ob.tmp2[i]) + 1));
  const int spd = kAvalanchAi[HiByte(ob.tmp2[i])];
  w.avaSpeed = static_cast<uint8_t>(spd);
  if (spd == 0) return;
  // Port (Tyler, 2026-12-04): the avalanche runs slower
  // on Easy and Story. The script pace (spd 1 = a move
  // every 3rd frame, 2 = every 2nd, 3 = 1, 4 = 2,
  // 5 = 3 moves a frame) is scaled to 3/4 on Easy and
  // 1/2 on Story through a fractional accumulator; the
  // catch-up loop above still keeps the wall from
  // falling behind the camera anchor. Normal keeps the
  // original dispatch below untouched.
  if (w.difficulty != 0) {
    static constexpr int kRate24[6] = {0, 8, 12, 24, 48, 72};
    const int rate = (spd >= 1 && spd <= 5) ? kRate24[spd] : 24;
    w.avaSlowAcc = static_cast<int16_t>(
        w.avaSlowAcc + (w.difficulty == 1 ? rate * 3 / 4 : rate / 2));
    while (w.avaSlowAcc >= 24) {
      w.avaSlowAcc = static_cast<int16_t>(w.avaSlowAcc - 24);
      AvaMove(w, i);
    }
    return;
  }
  if (spd == 1) {
    if (HiByte(ob.tmp3[i]) < 2) return;
    SetHiByte(ob.tmp3[i], 0);
  } else if (spd == 2) {
    SetHiByte(ob.tmp3[i], static_cast<uint8_t>(HiByte(ob.tmp3[i]) & 1));
    if (HiByte(ob.tmp3[i]) != 0) return;
  } else if (spd == 5) {
    AvaMove(w, i);
    AvaMove(w, i);
    AvaMove(w, i);
    return;
  } else if (spd == 4) {
    AvaMove(w, i);
    AvaMove(w, i);
    return;
  }
  AvaMove(w, i);
}

// nr23: avalanche head. Positioned from the controller's
// anchor plus its per-head offset (n23xymod).
void Nr23Avahead(EnemyWorld& w, int i) {
  static constexpr int16_t kXYMod[5][2] = {{0x1a8, 0x2c},
                                           {0x188, 0x30},
                                           {0x170, 0x40},
                                           {0x16c, 0x5c},
                                           {0x178, 0x64}};
  Objects& ob = w.ob;
  NmeDetBase(w, i, 0, -0x40, -0x30, 0x40, 0x40, -18);  // ndt_15 avalanche head
  const int idx = HiByte(ob.tmp1[i]);
  ob.xpos[i] = static_cast<int16_t>(w.avaX - kXYMod[idx][0] + 0x18c);
  ob.ypos[i] = static_cast<int16_t>(w.avaY - kXYMod[idx][1] + 0xec);
  if (w.avaSpeed == 0) {
    SetLoBit(ob.stat[i], obstat_a::Null, true);
    return;
  }
  SetLoBit(ob.stat[i], obstat_a::Null, false);
  SetLoByte(ob.tmp1[i], static_cast<uint8_t>((LoByte(ob.tmp1[i]) + 1) & 7));
  if (LoByte(ob.tmp1[i]) != 0) return;
  SetHiByte(ob.tmp2[i], static_cast<uint8_t>(HiByte(ob.tmp2[i]) + 1));
  if (HiByte(ob.tmp2[i]) >= 3) SetHiByte(ob.tmp2[i], 0);
  GetFrm(w, i, HiByte(ob.tmp2[i]));
}

// move_lift_x/y: move the lift object and, when the player
// is being carried, hand the speed to the player physics
// (the mv_p_* nudges are hooks until the player lands).
void MoveLiftX(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if ((LoByte(ob.stat1[i]) & 0x03) == 0x03) return;
  MoveObX(w, i);
  if (w.disabLeftright) return;
  if (!HiBit(ob.stat1[i], obstat1::Carry)) return;
  w.plrXSpd = GetXSpd(w, i);
  if (LoBit(ob.stat1[i], obstat1_a::XMoveDir))
    MvPL1(w, i);
  else
    MvPR1(w, i);
}

void MoveLiftY(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if ((LoByte(ob.stat1[i]) & 0x0c) == 0x0c) return;
  MoveObY(w, i);
  if (w.disabLeftright) return;
  if (!HiBit(ob.stat1[i], obstat1::Carry)) return;
  w.plrYSpd = GetYSpd(w, i);
  if (LoBit(ob.stat1[i], obstat1_a::YMoveDir))
    MvPUlft(w, i);
  else
    MvPDlft(w, i);
}

// The _1 variants: inverted player-nudge branches (and no
// disab_leftright gate on X).
void MoveLiftX1(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if ((LoByte(ob.stat1[i]) & 0x03) == 0x03) return;
  MoveObX1(w, i);
  if (!HiBit(ob.stat1[i], obstat1::Carry)) return;
  w.plrXSpd = GetXSpd(w, i);
  if (LoBit(ob.stat1[i], obstat1_a::XMoveDir))
    MvPR1(w, i);
  else
    MvPL1(w, i);
}

void MoveLiftY1(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if ((LoByte(ob.stat1[i]) & 0x0c) == 0x0c) return;
  MoveObY1(w, i);
  if (w.disabLeftright) return;
  if (!HiBit(ob.stat1[i], obstat1::Carry)) return;
  w.plrYSpd = GetYSpd(w, i);
  if (LoBit(ob.stat1[i], obstat1_a::YMoveDir))
    MvPDlft(w, i);
  else
    MvPUlft(w, i);
}

// nr2: lift. A bytecode interpreter: the object's liftPath
// selects a byte script from lp_vec (generated into
// anim_data.h); tmp2 HI is the current command, tmp1 the
// script index, tmp3 the move duration / wait delay.
// Commands: mov -1, wt1 -2, wt2 -3, rpt -7, fin -8,
// chk1 -9, push -14, pop -15, bob -16, fal -17.
void Nr2Lift(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!w.plrFalldeath) LiftDetect(w, i);
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    ob.tmp1[i] = 0;
    ob.tmp2[i] = 0;
    ob.tmp3[i] = 0;
  }
  // .move action; returns true when it bumps to the next
  // command and control returns to the dispatch head (.ok).
  auto moveAction = [&]() -> bool {
    if (w.levnum == 7 && (w.second & 1) == 0) return false;
    if (ob.tmp3[i] != 0) {
      ob.tmp3[i] = static_cast<uint16_t>(ob.tmp3[i] - 1);
      MoveLiftX(w, i);
      MoveLiftY(w, i);
      return false;
    }
    ob.tmp1[i] = static_cast<uint16_t>(ob.tmp1[i] + 4);
    SetHiByte(ob.tmp2[i], 0);
    return true;
  };
  for (;;) {
    if (HiBit(ob.stat1[i], obstat1::Carry))
      SetLoByte(ob.tmp2[i], 0xff);  // has-ridden flag (tmp2a)
    const int8_t* p = kLpVec[(ob.liftPath[i] >> 2) & 7];
    const int8_t cur = static_cast<int8_t>(HiByte(ob.tmp2[i]));
    if (cur == -1) {  // mov in progress
      if (moveAction()) continue;
      return;
    }
    if (cur == -2) {  // wt1 in progress
      if (HiByte(ob.tmp3[i]) != 0) {
        SetHiByte(ob.tmp3[i],
                  static_cast<uint8_t>(HiByte(ob.tmp3[i]) - 1));
        return;
      }
      ob.tmp1[i] = static_cast<uint16_t>(ob.tmp1[i] + 2);
      SetHiByte(ob.tmp2[i], 0);
      return;
    }
    if (cur == -3) {  // wt2: wait for the player to stand on it
      if (!HiBit(ob.stat1[i], obstat1::Carry)) return;
      ob.tmp1[i] = static_cast<uint16_t>(ob.tmp1[i] + 1);
      w.ledgeFallFlg = 0xff;
      ob.tmp1[i] = static_cast<uint16_t>(ob.tmp1[i] + 1);
      SetHiByte(ob.tmp2[i], 0);
      return;
    }
    // .set_nxt: fetch and set up the next command.
    const int d1 = ob.tmp1[i];
    const int8_t d2 = p[d1];
    SetHiByte(ob.tmp2[i], static_cast<uint8_t>(d2));
    switch (d2) {
      case -1: {  // .smove, then run the move this frame
        SetLoByte(ob.stat1[i], static_cast<uint8_t>(p[d1 + 1]));
        SetHiByte(ob.stat2[i], static_cast<uint8_t>(p[d1 + 2]));
        const int dur = p[d1 + 3];
        ob.tmp3[i] = static_cast<uint16_t>(dur < 0 ? (dur & 0x7f)
                                                   : (dur << 3));
        if (moveAction()) continue;
        return;
      }
      case -2: {  // .swait1
        uint8_t d = static_cast<uint8_t>(p[d1 + 1]);
        if (d == 0)
          d = static_cast<uint8_t>((HiByte(w.nrndnum) & 0x3f) | 0x10);
        SetHiByte(ob.tmp3[i], d);
        return;
      }
      case -7: {  // .srpt
        const uint8_t d = static_cast<uint8_t>(p[d1 + 1]);
        if (d != 0) {
          ob.tmp1[i] = d;
          ob.tmp2[i] = 0;
          ob.tmp3[i] = 0;
          return;
        }
        SetHiBit(ob.stat[i], obstat::Set, false);
        return;
      }
      case -9:  // .schek1: proceed if carried or was ridden
        if (HiBit(ob.stat1[i], obstat1::Carry) ||
            LoByte(ob.tmp2[i]) != 0) {
          ob.tmp1[i] = static_cast<uint16_t>(ob.tmp1[i] + 1);
          SetHiByte(ob.tmp2[i], 0);
          return;
        }
        SetHiBit(ob.stat[i], obstat::Set, false);
        return;
      case -16:  // .sbob: switch to the bob macro path
        ob.liftPath[i] = 16;
        SetHiBit(ob.stat[i], obstat::Set, false);
        return;
      case -17:  // .sfall: switch to the fall macro path
        TurnObOff(w, i);
        ob.liftPath[i] = 12;
        SetHiBit(ob.stat[i], obstat::Set, false);
        return;
      case -14:  // .spush: save path + index
        ob.tmp5[i] = ob.liftPath[i];
        ob.tmp6[i] = ob.tmp1[i];
        ob.tmp1[i] = static_cast<uint16_t>(ob.tmp1[i] + 1);
        SetHiByte(ob.tmp2[i], 0);
        return;
      case -15:  // .spop: restore and re-dispatch this frame
        ob.liftPath[i] = ob.tmp5[i];
        ob.tmp1[i] = static_cast<uint16_t>(ob.tmp6[i] + 2);
        continue;
      default:
        return;
    }
  }
}

namespace {
// log_frm: the log's single-frame "sequence" (NMES.S data).
inline constexpr int16_t kLogFrm[] = {0};
inline constexpr uint8_t kLogDel[] = {0};
inline constexpr int16_t kBatgenY[] = {0xe8 + 0x78, 0xf8 + 0x78,
                                       0x108 + 0x78, 0xe8 + 0x78};

void LogAnim2(EnemyWorld& w, int i) {
  w.spriteSet = kSprLog;
  w.ob.anm[i] = kLogFrm;
  w.ob.del[i] = kLogDel;
  Nme1Frame(w, i, kLogFrm);
}
}  // namespace

// mobx: the shared tail of move_ob_x — shift x by a raw
// speed in the stat1_a XMoveDir sense.
void MobX(EnemyWorld& w, int i, int spd) {
  Objects& ob = w.ob;
  if (LoBit(ob.stat1[i], obstat1_a::XMoveDir))
    ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] - spd);
  else
    ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] + spd);
}

// ob_fall1: fall under move_ob_y, speeding up every
// fourth frame (stat2 speed byte +1).
void ObFall1(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  MoveObY(w, i);
  if ((LoByte(ob.tmp1[i]) & 3) == 0)
    SetHiByte(ob.stat2[i], static_cast<uint8_t>(HiByte(ob.stat2[i]) + 1));
}

// set_splash: spawn a Splash object at the log's position.
void SetSplash(EnemyWorld& w, int i, int count) {
  Objects& ob = w.ob;
  const int s = GetFreeOb(w);
  if (s < 0) return;
  ob.xpos[s] = ob.xpos[i];
  ob.ypos[s] = ob.ypos[i];
  ob.stat[s] = 0x1100;
  ob.stat1[s] = 0x0042;
  ob.stat2[s] = 0;
  ob.type[s] = static_cast<uint8_t>(ActorType::Splash);
  ob.types[s] = static_cast<uint16_t>(ActorType::Splash);
  ob.feet[s] = static_cast<int16_t>(ob.feet[i] + 8);
  ob.tmp1[s] = 0;
  SetHiByte(ob.tmp2[s], static_cast<uint8_t>(count));
  GetFrm(w, s, 0);
  SetSfx(w, 31);  // watersplash_s
}

namespace {
void SetLog(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetHiByte(ob.tmp2[i], 0x44);
  LogAnim2(w, i);
  ob.feet[i] = -2;
}
}  // namespace

// nr31: waterfall log. Falls on a 0x44-frame cycle timed
// by the shared log_stage global; splashes at 0x10.
void Nr31Log(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  DeclareType(w, i);
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    ob.tmp4[i] = static_cast<uint16_t>(ob.xpos[i]);
    ob.tmp5[i] = static_cast<uint16_t>(ob.ypos[i]);
    w.logStage = 0;
    SetLog(w, i);
    return;
  }
  if (w.logStage != 0) return;
  SetHiByte(ob.tmp2[i], static_cast<uint8_t>(HiByte(ob.tmp2[i]) - 1));
  if (HiByte(ob.tmp2[i]) == 0) {
    w.logStage = -1;
    ob.xpos[i] = static_cast<int16_t>(ob.tmp4[i]);
    ob.ypos[i] = static_cast<int16_t>(ob.tmp5[i]);
    SetLog(w, i);
    return;
  }
  if (HiByte(ob.tmp2[i]) == 0x10) SetSplash(w, i, 4);
  MoveObY(w, i);
}

// nr32: splash. Cycles frames every 8 ticks up to the
// count set_splash stored, then turns off.
void Nr32Splash(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetHiByte(ob.tmp1[i], static_cast<uint8_t>((HiByte(ob.tmp1[i]) + 1) & 7));
  if (HiByte(ob.tmp1[i]) != 0) return;
  const int idx = LoByte(ob.tmp1[i]);
  SetLoByte(ob.tmp1[i], static_cast<uint8_t>(idx + 1));
  if (idx == HiByte(ob.tmp2[i])) {
    ob.stat[i] = 0;
    ob.stat1[i] = 0;
    return;
  }
  GetFrm(w, i, idx);
}

namespace {
void SetLog2(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetHiByte(ob.tmp9[i], 0x48);
  w.spriteSet = kSprLog;
  SetNmeAnim2(w, i, kAnim_log_flt_anm, kAnimDel_log_flt_del);
  Nme1Frame(w, i, kAnim_log_flt_anm);
  ob.feet[i] = -1;
}
}  // namespace

// nr33: floating log. Rides the shared log_stage: while
// negative it bobs on its float animation; then it turns
// into a lift (lp6) until its timer runs out.
void Nr33Log2(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  DeclareType(w, i);
  if (!LoBit(ob.stat2[i], obstat2_a::ZTect)) {
    SetLoBit(ob.stat2[i], obstat2_a::ZTect, true);
    ob.tectx[i] = ob.xpos[i];
    ob.tecty[i] = ob.ypos[i];
    SetLog2(w, i);
    return;
  }
  if (w.logStage == 0) return;
  if (w.logStage > 0) {
    SetHiByte(ob.tmp9[i], static_cast<uint8_t>(HiByte(ob.tmp9[i]) - 1));
    if (HiByte(ob.tmp9[i]) != 0) {
      Nr2Lift(w, i);
      return;
    }
    w.logStage = 0;
    ob.xpos[i] = ob.tectx[i];
    ob.ypos[i] = ob.tecty[i];
    if (w.onLift) {
      Soff3(w, i);
      SoffLift(w, i);
    }
    SetLog2(w, i);
    return;
  }
  // log_stage < 0: bobbing on the water.
  if (static_cast<int8_t>(LoByte(ob.tmp7[i])) < 0) {
    w.logStage = 2;
    SetHiBit(ob.stat[i], obstat::Set, false);
    ob.wid[i] = 0xa;
    ob.hig[i] = 0x28;
    ob.wido[i] = 0xc;
    ob.higo[i] = 0;
    ob.liftPath[i] = 28;  // lp6
    return;
  }
  w.spriteSet = kSprLog;
  NmeAnimater(w, i);
}

// nr34: waterfall splash. Cycles 4 frames every 8 ticks,
// flipping on odd frames.
void Nr34Wfall(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    ob.tmp1[i] = w.nrndnum;
  }
  SetHiByte(ob.tmp1[i], static_cast<uint8_t>((HiByte(ob.tmp1[i]) + 1) & 7));
  if (HiByte(ob.tmp1[i]) != 0) return;
  SetLoByte(ob.tmp1[i], static_cast<uint8_t>((LoByte(ob.tmp1[i]) + 1) & 3));
  GetFrm(w, i, LoByte(ob.tmp1[i]));
  if (LoByte(ob.tmp1[i]) & 1)
    SetHiBit(ob.stat[i], obstat::XFlip, !HiBit(ob.stat[i], obstat::XFlip));
}

// nr35: bat generator. Walks the ai_tablebats byte script;
// a nonzero byte spawns a bat at a random height.
void Nr35Batgen(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    w.batId = 1;
    return;
  }
  if (HiByte(ob.tmp2[i]) != 0) {
    SetHiByte(ob.tmp2[i], static_cast<uint8_t>(HiByte(ob.tmp2[i]) - 1));
    return;
  }
  GetAiTable(w, i, kAiTable_AI_TABLEBATS);
  const NmeRecord& rec = w.nme[GetNmeId(w, i)];
  if (rec.aiPnt == nullptr) {
    SetHiByte(ob.tmp2[i], 32);
    return;
  }
  for (;;) {
    int idx = LoByte(ob.tmp2[i]);
    SetLoByte(ob.tmp2[i], static_cast<uint8_t>(idx + 1));
    const int8_t b = rec.aiPnt[idx];
    if (b < 0) {
      SetLoByte(ob.tmp2[i], 0);
      continue;
    }
    if (b == 0) break;
    // Spawn the bat.
    const int s = GetFreeOb(w);
    if (s >= 0) {
      SetSfx(w, 44);  // batsright_s
      const int feet = kBatgenY[w.nrndnum & 3];
      ob.feet[s] = static_cast<int16_t>(feet);
      ob.ypos[s] = static_cast<int16_t>(feet - 0x24);
      ob.xpos[s] = static_cast<int16_t>(w.mapXP + 0x58);
      ob.stat[s] = 0x0302;
      ob.stat1[s] = 0x0040;
      ob.stat2[s] = static_cast<uint16_t>(0x2050 + w.batId);
      ob.ram[s] = static_cast<uint16_t>(0x9f00 + (w.batId - 1) * 0x300);
      if (++w.batId == 4) w.batId = 1;
      ob.type[s] = static_cast<uint8_t>(ActorType::Bat);
      ob.types[s] = static_cast<uint16_t>(ActorType::Bat);
      SetHiByte(ob.tmp1[s], static_cast<uint8_t>(-6));
      SetLoByte(ob.tmp1[s], static_cast<uint8_t>(-0x14));
      ob.tmp3[s] = 0;
    }
    break;
  }
  SetHiByte(ob.tmp2[i], 32);
}

// nr36: cave bat. Flies at the player end of the cave;
// past pix_x $34A0 it plays the boss song once (varia 0).
void Nr36Bat(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    w.batsOn = false;
    SetShadow(w, i);
    DeclareType(w, i);
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetNmeAnim2(w, i, kAnim_bat_anm, kAnimDel_bat_del);
    if (w.pixX < 0x34a0) return;
    if (GetVaria(w, i) == 0) {
      w.musicNumber = 8;  // boss_m (music macro: dispatcher starts it)
      SetSfx(w, 45);   // batsleft_s
    }
    w.batsOn = true;
    // Wide mode (sweep D10): spawn past the wide
    // edge instead of popping in at screen 264.
    ob.xpos[i] = static_cast<int16_t>(w.mapXP + 0x88 + 32 * 8 +
                                      (w.WideGameplay() ? 144 : 0));
    ob.ypos[i] = static_cast<int16_t>(ob.ypos[i] - 0x14);
    SetHiByte(ob.tmp3[i], static_cast<uint8_t>(HiByte(w.nrndnum) & 3));
    SetLoBit(ob.stat2[i], obstat2_a::ZTect, true);
    return;
  }
  if (HiByte(ob.tmp3[i]) != 0) {
    SetHiByte(ob.tmp3[i], static_cast<uint8_t>(HiByte(ob.tmp3[i]) - 1));
    return;
  }
  int d2 = 2;
  if (ob.xpos[i] - w.mapXP >=
      0x80 + 28 * 8 + (w.WideGameplay() ? 144 : 0)) {  // blt skips the adjust
    d2 = 1;
    if (w.jumpFlg) d2 += 1;
    d2 += 1;
  }
  MobX(w, i, d2);
  w.spriteSet = kSprBat;
  NmeAnimater(w, i);
  if (w.pixX < 0x34a0)
    NmeDetBase(w, i, 0, -0x10, -0x20, 0x20, 0x20, -34);
  else
    NmeDetBase(w, i, 0, -0x10, -0x30, 0x60, 0x40, -34);
}

// nr37: stalactite. Waits until the player is under it,
// then falls with a growing speed.
void Nr37Stalag(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    GetFrm(w, i, 0);
    ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] - 4);
    return;
  }
  if (HiByte(ob.tmp1[i]) == 0) {
    if (!GetProxX(w, i, 0x28)) return;
    SetSfx(w, 64);
    SetHiByte(ob.tmp1[i], 0xff);
    SetLoByte(ob.tmp1[i], 0);
    TurnObOff(w, i);
    return;
  }
  SetLoByte(ob.tmp1[i], static_cast<uint8_t>(LoByte(ob.tmp1[i]) + 1));
  ObFall1(w, i);
  NmeDetBase(w, i, 0, -0xc, -0x24, 0x10, 0x20, -35);
}

// rf_set: spawn a rockfall. On chopper levels the x is
// overridden by cchop_throw; the caller's first frame is
// refreshed (the chopper rifle-fire visual).
void RfSet(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  const int s = GetFreeOb(w);
  if (s < 0) return;
  int16_t x = ob.xpos[i];
  if (w.chopFlg) {
    if (w.cchopThrow == 1)
      x = 0x20 + 0x80;
    else if (w.cchopThrow == 2)
      x = 0x90 + 0x80;
    else if (w.cchopThrow == 3)
      x = 0x60 + 0x80;
  }
  ob.xpos[s] = x;
  ob.ypos[s] = static_cast<int16_t>(w.mapYP + 0x88);
  ob.stat[s] = 0x1100;
  ob.stat1[s] = 0x0040;
  ob.stat2[s] = 0x0380;
  ob.ram[s] = 0;
  Get1stFrm(w, s);
  ob.type[s] = static_cast<uint8_t>(ActorType::Rockfall);
  ob.types[s] = static_cast<uint16_t>(ActorType::Rockfall);
}

// nr38: rockfall generator. Walks the ai_tablerocks
// script; a nonzero byte calls rf_set.
void Nr38Rockgen(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    return;
  }
  if (HiByte(ob.tmp2[i]) != 0) {
    SetHiByte(ob.tmp2[i], static_cast<uint8_t>(HiByte(ob.tmp2[i]) - 1));
    return;
  }
  GetAiTable(w, i, kAiTable_AI_TABLEROCKS);
  const NmeRecord& rec = w.nme[GetNmeId(w, i)];
  if (rec.aiPnt != nullptr) {
    for (;;) {
      int idx = LoByte(ob.tmp2[i]);
      SetLoByte(ob.tmp2[i], static_cast<uint8_t>(idx + 1));
      const int8_t b = rec.aiPnt[idx];
      if (b < 0) {
        SetLoByte(ob.tmp2[i], 0);
        continue;
      }
      if (b == 0) break;
      RfSet(w, i);
      break;
    }
  }
  SetHiByte(ob.tmp2[i], 32);
}

// nr39: rockfall. Falls under move_ob_y with a big
// strike box.
void Nr39Rockfall(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    ob.tmp3[i] = 0;
    GetFrm(w, i, 0);
    SetSfx(w, 57);  // rockslide_s
    return;
  }
  MoveObY(w, i);
  NmeDetBase(w, i, 0, -0xc, -0x50, 0x18, 0x48, -36);
}

// nr41: plank. A lift (lp4) that cracks (woodbreak) once
// its path switches to the fall macro.
void Nr41Plank(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!LoBit(ob.stat2[i], obstat2_a::ZTect)) {
    SetLoBit(ob.stat2[i], obstat2_a::ZTect, true);
    ob.feet[i] = -1;
    GetFrm(w, i, w.levnum == 4 ? 0 : 2);
    ob.wid[i] = 6;
    ob.hig[i] = 0x28;
    ob.wido[i] = 0xc;
    ob.higo[i] = 0;
    ob.liftPath[i] = 20;  // lp4
    return;
  }
  if (ob.liftPath[i] == 12 && !HiBit(ob.stat[i], obstat::Set)) {
    SetSfx(w, 47);  // woodbreak_s
    GetFrm(w, i, w.levnum == 4 ? 1 : 3);
  }
  Nr2Lift(w, i);
}

// nr42: ledge. A lift (lp1) that cracks when the ledge
// fall flag fires (set by a lift's wt2).
void Nr42Ledge(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!LoBit(ob.stat2[i], obstat2_a::ZTect)) {
    SetLoBit(ob.stat2[i], obstat2_a::ZTect, true);
    ob.feet[i] = -1;
    GetFrm(w, i, 0);
    ob.wid[i] = 0xa;
    ob.hig[i] = 0x28;
    ob.wido[i] = 0xb;
    ob.higo[i] = 0;
    ob.liftPath[i] = 0;  // lp1
    return;
  }
  if (w.ledgeFallFlg != 0) {
    w.ledgeFallFlg = 0;
    SetSfx(w, 50);  // ledgecrack_s
  }
  Nr2Lift(w, i);
}

// nr43: ice. A lift whose path is chosen by varia
// (ice_path: lp2 / lp3).
void Nr43Ice(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!LoBit(ob.stat2[i], obstat2_a::ZTect)) {
    SetLoBit(ob.stat2[i], obstat2_a::ZTect, true);
    ob.feet[i] = -1;
    GetFrm(w, i, 0);
    ob.wid[i] = 6;
    ob.hig[i] = 0x18;
    ob.wido[i] = 0xe;
    ob.higo[i] = -0xa;
    ob.liftPath[i] = static_cast<uint16_t>(GetVaria(w, i) == 0 ? 4 : 8);
    return;
  }
  Nr2Lift(w, i);
}

// nr44: money case. Touch it (proximity) to end the
// level via change_lev.
void Nr44Case(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetShadow(w, i);
    GetFrm(w, i, w.levnum == 2 ? 0 : w.levnum == 3 ? 1 : 2);
    return;
  }
  if (!GetProxX(w, i, 0x30)) return;
  ChangeLev(w);
}

// nr50: level-change trigger (proximity box).
void Nr50Levchange(EnemyWorld& w, int i) {
  if (!GetProxY(w, i, 0x10)) return;
  if (!GetProxX(w, i, 0x30)) return;
  ChangeLev(w);
}

// set_shatter: spawn a Cshatter at the damage point.
void SetShatter(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  const int s = GetFreeOb(w);
  if (s < 0) return;
  ob.stat[s] = 0x3100;
  ob.stat1[s] = 0x0042;
  ob.stat2[s] = 0x000f;
  ob.xpos[s] = ob.xpos[i];
  ob.ypos[s] = static_cast<int16_t>(ob.ypos[i] + w.mapYP - w.pixYB);
  ob.type[s] = static_cast<uint8_t>(ActorType::Cshatter);
  ob.types[s] = static_cast<uint16_t>(ActorType::Cshatter);
}

// nr51: chopper damage point. At energy thresholds by
// varia it shatters (spawning a Cshatter).
void Nr51Cdamage(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetLoBit(ob.stat[i], obstat_a::Null, true);
    ob.tmp1[i] = 0;
    if (GetVaria(w, i) != 0) return;
    ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] + 4);
    return;
  }
  if (!LoBit(ob.stat[i], obstat_a::Null)) return;
  const int v = GetVaria(w, i);
  const bool trig = v == 0   ? w.chopNrg == 56 - 36 - 9
                    : v == 1 ? w.chopNrg == 56 - 36
                             : static_cast<int8_t>(w.chopNrg) <= 56 - 18;
  if (!trig) return;
  SetLoBit(ob.stat[i], obstat_a::Null, false);
  GetFrm(w, i, v);
  SetShatter(w, i);
  SetSfx(w, 49);  // glassbreak_s
}

// nr52: chopper flame. Ignites at energy thresholds by
// varia, then flickers random frames.
void Nr52Cflame(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetLoBit(ob.stat[i], obstat_a::Null, true);
    ob.tmp1[i] = 0;
    return;
  }
  if (LoBit(ob.stat[i], obstat_a::Null)) {
    const int v = GetVaria(w, i);
    const bool trig = v == 0   ? w.chopNrg == 56 - 36 - 14
                      : v == 1 ? w.chopNrg == 56 - 36 - 9
                               : static_cast<int8_t>(w.chopNrg) <= 56 - 36;
    if (!trig) return;
    SetLoBit(ob.stat[i], obstat_a::Null, false);
    GetFrm(w, i, HiByte(w.nrndnum) & 1);
    return;
  }
  SetLoByte(ob.tmp1[i], static_cast<uint8_t>((LoByte(ob.tmp1[i]) + 1) & 3));
  if (LoByte(ob.tmp1[i]) != 0) return;
  GetFrm(w, i, HiByte(w.nrndnum) & 1);
}

// nr53: chopper glass shatter. Falls, accelerating
// every 8 frames.
void Nr53Cshatter(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    ob.tmp1[i] = 0;
    return;
  }
  GetFrm(w, i, 0);
  SetHiByte(ob.tmp1[i], static_cast<uint8_t>((HiByte(ob.tmp1[i]) + 1) & 7));
  if (HiByte(ob.tmp1[i]) == 0)
    SetLoByte(ob.tmp1[i], static_cast<uint8_t>(LoByte(ob.tmp1[i]) + 1));
  ob.ypos[i] = static_cast<int16_t>(ob.ypos[i] + LoByte(ob.tmp1[i]));
}

namespace {
// Chopper state codes (NMES.S equates).
inline constexpr int8_t kCDeath = -5, kCGener = -4, kCLand = -3,
                        kCWait = -2, kCInit = -1;
// chop_aitable / 2 / 3 (CAIDATA.S): phase scripts, -128
// terminated (the read loop wraps to index 0).
inline constexpr int8_t kChopAi1[] = {0, 2, 3, 1, 4, 6, 0, 5, -128};
inline constexpr int8_t kChopAi2[] = {7, 0, 7, 0, 7, 8, -128};
inline constexpr int8_t kChopAi3[] = {7, 7, 7, 8, -128};
// nme_list (CAIDATA.S): the generate cycle's enemy types.
inline constexpr int8_t kNmeList[] = {28, 26, 2, 19, -1};  // judo, strongman, kfu, uziman (a_judo=28, a_strongman=26)

void Chopi(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  ob.tmp4[i] = 0;
  ob.tmp5[i] = 0;
  ob.tmp6[i] = 0;
  w.home1st = 0;
  w.homecdir = 0;
  w.homefdir = 0;
}

void ChopNxt2(EnemyWorld& w) {
  w.chopIdleset = 0;
  w.chopFire = false;
  w.chopThrow = 0;
  w.chopMoveto = 0;
}

void ChopNxt(EnemyWorld& w) {
  w.chopNewai = 0xff;
  ChopNxt2(w);
}

void SetCMaxmin(EnemyWorld& w) {
  w.chopHd = 7;
  w.maxn61oxs = 2;
  w.minn61oxs = -2;
  w.maxn61oys = 2;
  w.minn61oys = -2;
  w.chopMoveto = 0xff;
  w.chopIdleCnt = 0xf8;
}

void GetRndPos(EnemyWorld& w, int d4, int d5) {
  w.chopHx = w.chopHxO;
  w.chopHy = w.chopHyO;
  const int dx = w.nrndnum & d4;
  if (HiByte(w.nrndnum) & 0x80)
    w.chopHx = static_cast<int16_t>(w.chopHx - dx);
  else
    w.chopHx = static_cast<int16_t>(w.chopHx + dx);
  const int dy = w.nrndnum2 & d5;
  if (HiByte(w.nrndnum2) & 0x80)
    w.chopHy = static_cast<int16_t>(w.chopHy - dy);
  else
    w.chopHy = static_cast<int16_t>(w.chopHy + dy);
}

void ChopWobble(EnemyWorld& w, int i) {
  if (w.second & 1) return;
  N40Homer(w, i, w.chopHx, w.chopHy);
}

// Shared run body of the four shot states.
void ChopShotRun(EnemyWorld& w, int i) {
  if (w.chopIdleCnt-- == 1) {
    ChopNxt(w);
    return;
  }
  w.chopScratch8 = static_cast<uint8_t>((w.chopScratch8 + 1) & 0x1f);
  if (w.chopScratch8 == 0) GetRndPos(w, 0xf, 3);
  ChopWobble(w, i);
}

// Shared setup of the four shot states (hy differs).
void ChopShotSetup(EnemyWorld& w, int i, int hy) {
  SetCMaxmin(w);
  w.chopFire = true;
  w.chopHxO = -0x18;
  w.chopHyO = static_cast<int16_t>(hy);
  w.chopHx = -0x18;
  w.chopHy = static_cast<int16_t>(hy);
  Chopi(w, i);
}

// Shared setup of the throw states (chop_sthrw).
void ChopSthrw(EnemyWorld& w, int i) {
  SetCMaxmin(w);
  w.chopHd = 3;
  w.chopHxO = 8;
  w.chopHyO = -0x20;
  w.chopHx = 8;
  w.chopHy = -0x20;
  Chopi(w, i);
}

// Shared run body of the throw states (throw value differs).
void ChopThrwRun(EnemyWorld& w, int i, int throwVal) {
  if (w.chopIdleCnt-- == 1) {
    ChopNxt(w);
    return;
  }
  if (w.chopIdleCnt == 0xa0) {
    w.chopThrow = static_cast<uint8_t>(throwVal);
    w.cchopThrow = static_cast<uint8_t>(throwVal);
  }
  w.chopScratch8 = static_cast<uint8_t>((w.chopScratch8 + 1) & 7);
  if (w.chopScratch8 == 0) GetRndPos(w, 1, 1);
  ChopWobble(w, i);
}

void ChopDeath(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  (void)ob;
  if (w.chopMoveto == 0) {
    SetCMaxmin(w);
    w.chopMoveto = 1;
    w.chopHd = 0;
    w.chopHxO = -0x18;
    w.chopHyO = 8;
    w.chopHx = -0x18;
    w.chopHy = 8;
    Chopi(w, i);
    return;
  }
  if (w.chopMoveto == 1) {
    if (w.chopIdleCnt-- == 1) {
      w.chopMoveto = static_cast<uint8_t>(w.chopMoveto + 1);
      w.chopHy = 0;
      // fall into the moveto >= 2 branch below
    } else {
      w.chopScratch8 = static_cast<uint8_t>((w.chopScratch8 + 1) & 7);
      if (w.chopScratch8 == 0) GetRndPos(w, 1, 1);
      ChopWobble(w, i);
      return;
    }
  }
  w.chopScratch8 = static_cast<uint8_t>((w.chopScratch8 + 1) & 0x1f);
  if (w.chopScratch8 == 0) w.chopHy = static_cast<int16_t>(w.chopHy + 1);
  w.pixYB = static_cast<int16_t>(w.pixYB - w.chopHy);
  w.pixXB = static_cast<int16_t>(w.pixXB + 1);
  if (w.pixYB > static_cast<int16_t>(0xfd80)) return;
  ChangeLev(w);
}

void ChopGenerate(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (w.chopMoveto != 0) {
    // Wait until every generated enemy is gone.
    bool anyAlive = false;
    for (int s = 15; s >= 0; --s) {
      if (s == w.plr) continue;
      const int t = ob.type[s];
      if (t == static_cast<int>(ActorType::Choprfl) ||
          t == static_cast<int>(ActorType::Chopdyn) ||
          t == static_cast<int>(ActorType::Chopper))
        continue;
      if (LoBit(ob.stat1[s], obstat1_a::Ignore)) continue;
      if (HiBit(ob.stat[s], obstat::On)) {
        anyAlive = true;
        break;
      }
    }
    if (anyAlive) {
      w.chopScratch8 = static_cast<uint8_t>((w.chopScratch8 + 1) & 1);
      if (w.chopScratch8 == 0) GetRndPos(w, 3, 3);
      ChopWobble(w, i);
      return;
    }
    const int8_t d6 = kNmeList[w.chopNme];
    if (d6 < 0) {
      w.chopDex = 0;
      w.chopFreak = 1;
      ChopNxt(w);
      return;
    }
    w.chopPhase = kCLand;
    ChopNxt2(w);
    return;
  }
  const int8_t d6 = kNmeList[w.chopNme];
  w.chopNme = static_cast<uint8_t>(w.chopNme + 1);
  TrigANme(w, d6);
  SetCMaxmin(w);
  w.chopHd = 3;
  // The asm saves hx/hy into hx_o/hy_o and immediately
  // overwrites both with the same constants (dead saves).
  w.chopHxO = -0x18;
  w.chopHyO = 0x22;
  w.chopHx = -0x18;
  w.chopHy = 0x22;
  Chopi(w, i);
}

void ChopLand(EnemyWorld& w, int i) {
  if (w.chopMoveto == 0) {
    SetCMaxmin(w);
    w.chopLanded = 0xff;
    w.chopHx = 0x30;
    w.chopHy = -0x10;
    w.chopMoveto = 1;
    Chopi(w, i);
    return;
  }
  if (w.chopMoveto == 1) {
    if (w.second & 1) return;
    if (!N40Homer(w, i, w.chopHx, w.chopHy)) return;
    w.chopMoveto = static_cast<uint8_t>(w.chopMoveto + 1);
    return;
  }
  if (w.pixYB == static_cast<int16_t>(0xffd0)) {
    w.chopPhase = kCGener;
    ChopNxt2(w);
    return;
  }
  w.pixYB = static_cast<int16_t>(w.pixYB - 1);
}
}  // namespace

// n40_homer: steer pix_x_b/pix_y_b toward (tx, ty) with
// accelerating signed speeds in the chopper's tmp6 bytes,
// clamped by the n61 min/max bytes. True when the travel
// direction matches the first direction (arrived).
bool N40Homer(EnemyWorld& w, int i, int tx, int ty) {
  Objects& ob = w.ob;
  SetHiByte(ob.tmp4[i], static_cast<uint8_t>(HiByte(ob.tmp4[i]) + 1));
  SetHiByte(ob.tmp4[i], static_cast<uint8_t>(HiByte(ob.tmp4[i]) & w.chopHd));
  if (HiByte(ob.tmp4[i]) == 0) {
    if (tx < w.pixXB) {
      if (!w.home1st) {
        w.home1st = 0xff;
        w.homefdir = 1;
      }
      w.homecdir = 1;
      if (static_cast<int8_t>(HiByte(ob.tmp6[i])) != w.minn61oxs)
        SetHiByte(ob.tmp6[i], static_cast<uint8_t>(static_cast<int8_t>(HiByte(ob.tmp6[i])) - 1));
    } else {
      if (!w.home1st) {
        w.home1st = 0xff;
        w.homefdir = 2;
      }
      w.homecdir = 2;
      if (static_cast<int8_t>(HiByte(ob.tmp6[i])) != w.maxn61oxs)
        SetHiByte(ob.tmp6[i], static_cast<uint8_t>(static_cast<int8_t>(HiByte(ob.tmp6[i])) + 1));
    }
    if (ty < w.pixYB) {
      if (static_cast<int8_t>(LoByte(ob.tmp6[i])) != w.minn61oys)
        SetLoByte(ob.tmp6[i], static_cast<uint8_t>(static_cast<int8_t>(LoByte(ob.tmp6[i])) - 1));
    } else {
      if (static_cast<int8_t>(LoByte(ob.tmp6[i])) != w.maxn61oys)
        SetLoByte(ob.tmp6[i], static_cast<uint8_t>(static_cast<int8_t>(LoByte(ob.tmp6[i])) + 1));
    }
  }
  w.pixXB = static_cast<int16_t>(w.pixXB + static_cast<int8_t>(HiByte(ob.tmp6[i])));
  w.pixYB = static_cast<int16_t>(w.pixYB + static_cast<int8_t>(LoByte(ob.tmp6[i])));
  return w.homecdir != w.homefdir;  // arrived when direction flipped (NMES.S .fin)
}

// trig_a_nme: spawn a generated enemy for the chopper
// fight at the fixed arena entry point.
void TrigANme(EnemyWorld& w, int type) {
  Objects& ob = w.ob;
  const int s = GetFreeOb(w);
  if (s < 0) return;
  ob.type[s] = static_cast<uint8_t>(type);
  ob.types[s] = static_cast<uint16_t>((3 << 8) | type);  // pall 3
  ob.pall[s] = 3;  // trig_a_nme sets ob_pall = 3 (NMES.S)
  ob.xpos[s] = static_cast<int16_t>((0x22 * 8) + 0x80);
  ob.ypos[s] = static_cast<int16_t>((0xe8 * 8) + 0x80);
  ob.frm[s] = 0;
  ob.feet[s] = static_cast<int16_t>((0xe8 * 8) + 0x80);
  ob.nrg[s] = 28;  // max_nrg/2
  ob.stat[s] = 0x2102;
  ob.stat1[s] = 0;
  ob.stat2[s] = 0x0033;
  ob.ram[s] = 0x9800;
  SetHiByte(ob.tmp1[s], static_cast<uint8_t>(-6));
  SetLoByte(ob.tmp1[s], static_cast<uint8_t>(-0xc));
  ob.tmp2[s] = 0;
  ob.tmp3[s] = 0;
  ob.tmp4[s] = 0;
  ob.tmp5[s] = 0;
  ob.tmp6[s] = 0;
  ob.tmp7[s] = 0;
  ob.tmp8[s] = 0;
  ob.tmp9[s] = 0;
  NmeRecord& rec = NmeDataFor(w, s);
  for (int k = 0; k < 32; ++k) rec.b[k] = 0;  // asm clears 32 of 48
  rec.aiPnt = nullptr;
  rec.aiTable = nullptr;
  rec.actTab = nullptr;
}

// nr40: the chopper boss. A phase machine (chop_phase)
// over the c_* codes: it hovers via n40_homer on the
// plane-B scroll registers, generates minions from
// nme_list, shoots and throws through chop_fire /
// chop_throw (consumed by nr45/nr46), flashes on hits,
// and sinks away dead into change_lev.
void Nr40Chopper(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    ob.feet[i] = 0x4000;
    ob.ypos[i] = static_cast<int16_t>(ob.ypos[i] - 6);
    w.pixXB = 0x70;
    w.pixYB = 0x50;
    w.chopNewai = 0;
    w.chopDex = 0;
    w.chopFreak = 0;
    w.chopFlash = 0;
    w.chopLanded = 0;
    w.chopPhase = 0;
    w.chopNme = 0;
    w.chopFlg = true;
    w.chopPhase = kCWait;
    SetNmeAnim2(w, i, kAnim_rot_anm, kAnimDel_rot_del);
    DeclareType(w, i);
    w.nmePanState = 1;
    // Port (Tyler, 2026-12-04): the boss bar starts
    // full red. The original zeroes it at face load
    // and only fills it after the first hit.
    w.nmeEnergy = ob.nrg[i];
    w.lastNrgOb = static_cast<int16_t>(i);
    w.lastNrgType = ob.type[i];
    w.setNmeNrg = 0xff;
    w.nmeNumber = 5;
    ob.wid[i] = 0x30;
    ob.hig[i] = 0x40;
    ob.wido[i] = -0xa;
    ob.higo[i] = 0x28;
    return;
  }
  // do_rotor
  w.spriteSet = kSprRot;
  NmeAnimater(w, i);
  if (w.chopPhase == kCDeath) {
    ChopDeath(w, i);
    return;
  }
  w.chopNrg = ob.nrg[i];
  if (w.chopNrg == 0 || static_cast<int8_t>(w.chopNrg) < 0) {
    w.chopPhase = kCDeath;
    ChopNxt2(w);
    return;
  }
  if (w.chopFreak >= 0 && w.chopNrg <= 28) {
    w.chopDex = 0;
    w.chopFreak = -1;
  }
  bool skipOuch = false;
  if (w.chopFlash != 0) {
    w.chopFlash = static_cast<uint8_t>(w.chopFlash - 1);
    if (w.chopFlash == 0) {
      SetChopPalette(w, false);
      SetHiBit(ob.stat[i], obstat::Ouch, false);
      SetHiBit(ob.stat1[i], obstat1::Hit, false);
    } else {
      skipOuch = true;
    }
  }
  if (!skipOuch && HiBit(ob.stat[i], obstat::Ouch)) {
    w.chopFlash = 4;
    SetChopPalette(w, true);
  }
  NmeDetBase2(w, i, 0, -0x50, -0x10, 0x60, 0x70, -36);
  // Landing check: player low enough and not on a ladder.
  if (!w.chopLanded && !w.onLaddFlg && w.plr >= 0 &&
      ob.ypos[w.plr] >= static_cast<int16_t>((0xe6 * 8) + 0x80)) {
    if (w.chopPhase != kCLand) {
      w.plrHasDied = false;
      w.chopPhase = kCLand;
      ChopNxt2(w);
      return;
    }
  }
  if (w.chopNewai) {
    const int8_t* table = w.chopFreak < 0   ? kChopAi3
                          : w.chopFreak > 0 ? kChopAi2
                                            : kChopAi1;
    for (;;) {
      const int8_t d1 = table[w.chopDex];
      w.chopDex = static_cast<uint8_t>(w.chopDex + 1);
      if (d1 < 0) {
        w.chopDex = 0;
        continue;
      }
      w.chopPhase = d1;
      break;
    }
    w.chopNewai = 0;
  }
  const int8_t ph = w.chopPhase;
  if (ph < 0) {
    if (ph == kCGener)
      ChopGenerate(w, i);
    else if (ph == kCLand)
      ChopLand(w, i);
    else if (ph == kCWait) {
      if (w.plr >= 0 && ob.ypos[w.plr] < static_cast<int16_t>((0x30 * 8) + 0x80))
        return;
      SetSfx(w, 36);  // hele_s
      w.chopPhase = kCInit;
      w.chopHd = 3;
      w.maxn61oxs = 4;
      w.minn61oxs = -4;
      w.maxn61oys = 4;
      w.minn61oys = -4;
      w.chopHx = -0x18;
      w.chopHy = -0x20;
      Chopi(w, i);
    } else if (ph == kCInit) {
      if (w.second & 1) return;
      if (N40Homer(w, i, w.chopHx, w.chopHy)) ChopNxt(w);
    }
    return;
  }
  switch (ph) {
    case 0:  // chop_idle
      if (!w.chopIdleset) {
        w.chopIdleset = 0xff;
        SetCMaxmin(w);
        w.chopIdleCnt = 0xc0;
        w.chopHx = -0x10;
        w.chopHxO = w.chopHx;
        w.chopHyO = w.chopHy;
        Chopi(w, i);
        return;
      }
      if (w.chopIdleCnt-- == 1) {
        ChopNxt(w);
        return;
      }
      w.chopScratch8 = static_cast<uint8_t>((w.chopScratch8 + 1) & 7);
      if (w.chopScratch8 == 0) GetRndPos(w, 7, 7);
      ChopWobble(w, i);
      return;
    case 1:  // chop_shotlow
      if (w.chopMoveto == 0)
        ChopShotSetup(w, i, -0x58);
      else
        ChopShotRun(w, i);
      return;
    case 2:  // chop_shotmed
      if (w.chopMoveto == 0)
        ChopShotSetup(w, i, -0x20);
      else
        ChopShotRun(w, i);
      return;
    case 3:  // chop_shothigh
      if (w.chopMoveto == 0)
        ChopShotSetup(w, i, 0x1a);
      else
        ChopShotRun(w, i);
      return;
    case 4:  // chop_thrwleft
      if (w.chopMoveto == 0)
        ChopSthrw(w, i);
      else
        ChopThrwRun(w, i, 3);
      return;
    case 5:  // chop_thrwmid
      if (w.chopMoveto == 0)
        ChopSthrw(w, i);
      else
        ChopThrwRun(w, i, 2);
      return;
    case 6:  // chop_thrwright
      if (w.chopMoveto == 0)
        ChopSthrw(w, i);
      else
        ChopThrwRun(w, i, 1);
      return;
    case 7:  // chop_thrwplr
      if (w.chopMoveto == 0) {
        SetCMaxmin(w);
        w.chopHd = 3;
        w.chopHxO = 8;
        w.chopHyO = 8;
        w.chopHx = 8;
        w.chopHy = 8;
        Chopi(w, i);
      } else {
        ChopThrwRun(w, i, 3);
      }
      return;
    case 8:  // chop_shotplr
      if (w.chopMoveto == 0)
        ChopShotSetup(w, i, -0x38);
      else
        ChopShotRun(w, i);
      return;
    default:
      return;
  }
}

namespace {
// Collision attribute bytes (DETECT.S equates).
inline constexpr int kUndIgnore = 0, kUndFullSafe = 1;

template <std::size_t N>
bool InSet(int v, const int (&set)[N]) {
  for (int s : set)
    if (s == v) return true;
  return false;
}

// The probes' on-screen window check (skipped on level
// 11): the object must sit within the play window.
bool ProbeOffWindow(EnemyWorld& w, int i) {
  if (w.levnum == 11) return false;
  const int rel = w.ob.xpos[i] - w.mapXP;
  return rel <= 0x92 ||
         rel >= 0x80 + 0xe8 + (w.WideGameplay() ? 144 : 0);
}
}  // namespace

// get_und_nme (DETECT.S): sample the collision map at the
// object's feet (offset by d6 vertically), then at byte
// offset d5 from that cell; the attribute byte comes from
// detect_tab indexed by the cell's block word >> 3.
int GetUndNme(EnemyWorld& w, int i, int d5, int d6) {
  Objects& ob = w.ob;
  if (w.mapBuff == nullptr || w.detectTab == nullptr || w.mapWideBytes <= 0)
    return kUndFullSafe;
  // gua2: cell column/row from pixel coordinates.
  int cx = ob.xpos[i] - 0x80;
  if (cx < 0) cx = 0;
  const int colByte = (cx >> 4) << 1;
  int cy = ob.feet[i] - d6 - 0x80;
  if (cy < 0) cy = 0;
  const int row = cy >> 4;
  const int off = row * w.mapWideBytes + colByte + d5;
  if (off < 0) return kUndFullSafe;
  const uint16_t cell = static_cast<uint16_t>(
      (w.mapBuff[off] << 8) | w.mapBuff[off + 1]);
  return w.detectTab[cell >> 3];
}

// oulft/ourte/ouup/oudn (NMES.S wrappers over
// get_und_nme): is the object's edge blocked by the
// background? The blocked attribute sets differ per side.
bool OuLft(EnemyWorld& w, int i, int d1, int d3) {
  if (ProbeOffWindow(w, i)) return false;
  const int attr = GetUndNme(w, i, w.mapWideBytes * d1 - d3, 8);
  static constexpr int kSet[] = {0,    9,    0xd,  0xe,  0xf,  0x11, 0x17,
                                 0x1a, 0x1d, 0x27, 0x2b, 0x33, 0x38, 0x39,
                                 0x41};
  return InSet(attr, kSet);
}

bool OuRte(EnemyWorld& w, int i, int d1, int d4) {
  if (ProbeOffWindow(w, i)) return false;
  const int attr = GetUndNme(w, i, w.mapWideBytes * d1 + d4, 8);
  static constexpr int kSet[] = {0,    8,    0xc,  0xe,  0x10, 0x11, 0x18,
                                 0x19, 0x1d, 0x27, 0x2e, 0x36, 0x38, 0x39,
                                 0x40};
  return InSet(attr, kSet);
}

bool OuUp(EnemyWorld& w, int i, int d1, int d3) {
  if (ProbeOffWindow(w, i)) return false;
  const int attr = GetUndNme(w, i, w.mapWideBytes * d1 + d3, 0);
  return attr != kUndFullSafe;
}

bool OuDn(EnemyWorld& w, int i, int d1, int d3) {
  if (ProbeOffWindow(w, i)) return false;
  const int attr = GetUndNme(w, i, w.mapWideBytes * d1 + d3, 8);
  return attr != kUndFullSafe;
}

namespace {
// rest_tab (TRIGGER.S): per-level lists of obs_onoff
// indices restore_lifts re-enables (-1 terminated).
inline constexpr int8_t kRtab4[] = {7, -1};
inline constexpr int8_t kRtab6[] = {7, 8, 9, 15, 16, 17, 18, -1};
inline constexpr int8_t kRtabEmpty[] = {-1};
inline constexpr const int8_t* kRestTab[15] = {
    kRtabEmpty, kRtabEmpty, kRtabEmpty, kRtabEmpty, kRtab4,
    kRtabEmpty, kRtab6,     kRtabEmpty, kRtabEmpty, kRtabEmpty,
    kRtabEmpty, kRtabEmpty, kRtabEmpty, kRtabEmpty, kRtabEmpty};
}  // namespace

// restore_lifts: re-enable this level's lift triggers
// after a restart.
void RestoreLifts(EnemyWorld& w) {
  if (w.levnum < 0 || w.levnum >= 15) return;
  const int8_t* tab = kRestTab[w.levnum];
  for (int k = 0; tab[k] >= 0; ++k) w.obsOnOff[tab[k]] = 0;
}

// clr_obs: reset the spawn-id list and trigger flags.
void ClrObs(EnemyWorld& w) {
  for (int s = 0; s < 16; ++s) w.obOnList[s] = -1;
  w.otSet = 0;
  w.otSave = 0;
}

// clr_onoff: clear all 128 one-shot spawn flags.
void ClrOnOff(EnemyWorld& w) {
  for (int k = 0; k < 128; ++k) w.obsOnOff[k] = 0;
}

// save_old_tp: snapshot the trigger cursors (the game
// restores them around player death).
void SaveOldTp(EnemyWorld& w) {
  w.tmpsOt = w.otTab;
  w.tmpsCot = w.cotTab;
  w.tmpsOtd = w.otdTab;
  w.tmpsCotd = w.cotdTab;
  w.tmpsObNum = w.obNumber;
  w.tmpsCobNum = w.cobNumber;
}

// trigit: try to spawn the current trigger entry.
// Returns true when the walk must stop (a scroll-lock
// entry was involved; the original ends tas yes).
bool TrigIt(EnemyWorld& w) {
  Objects& ob = w.ob;
  const TriggerDef& def = w.trigList[w.otTab];
  const TriggerDat& dat = w.trigDat[w.otdTab];
  const bool isLock = def.typ == static_cast<int>(ActorType::ScrollLock);
  auto next = [&]() {
    if (isLock) {
      w.beenALock = static_cast<uint8_t>(w.beenALock + 1);
      w.otReset = 0;
      return true;
    }
    return false;
  };
  if (w.obsOnOff[w.obNumber] != 0) return next();
  int x = def.x;
  int y = def.y;
  // Wide mode (Tyler, 2026-12-04): enemies spawn at the
  // new right edge, but scroll-lock entries keep the
  // original bound so the camera still pauses at the
  // ambush points where it always did.
  const int x2Bound =
      isLock ? w.tAreaX2 - (w.WideGameplay() ? 144 : 0) : w.tAreaX2;
  if (x < w.tAreaX1 || x > x2Bound || y < w.tAreaY1 || y > w.tAreaY2)
    return next();
  const int id = dat.st2 & 0xf;
  if (id != 0) {
    for (int s = 0; s < 16; ++s)
      if (w.obOnList[s] == id) return next();
  }
  const int s = GetFreeOb(w);
  if (s < 0) return next();
  w.obOnList[s] = static_cast<int16_t>(id);
  x += 0x80;
  y += 0x80;
  ob.type[s] = def.typ;
  if (def.typ == static_cast<int>(ActorType::Kfuboss))
    SetKynettePalette(w);  // spawn-time kyn_pal copy
  ob.xpos[s] = static_cast<int16_t>(x);
  ob.ypos[s] = static_cast<int16_t>(y);
  ob.frm[s] = 0;
  ob.feet[s] = static_cast<int16_t>(y);
  ob.nrg[s] = def.nrg;
  // stat: the varia goes into the stat low byte (bits
  // 4-6); varia bit 6 also sets OtherSide, bit 7 moves
  // the spawn to the screen's left anchor.
  ob.stat[s] = static_cast<uint16_t>(
      (dat.st & 0xff00) |
      static_cast<uint8_t>(LoByte(dat.st) + ((def.varia << 4) & 0xff)));
  ob.stat1[s] = dat.st1;
  ob.stat2[s] = dat.st2;
  if (def.varia & 0x40) SetLoBit(ob.stat1[s], obstat1_a::OtherSide, true);
  if (def.varia & 0x80)
    ob.xpos[s] = static_cast<int16_t>(w.mapXP + 0x58);
  ob.types[s] = static_cast<uint16_t>((dat.tmp3a << 8) | def.typ);
  ob.ram[s] = dat.ram;
  ob.tmp1[s] = static_cast<uint16_t>((dat.tmp1 << 8) | dat.tmp1a);
  if (dat.tmp2 != 0) {
    if (dat.tmp2 == 1)
      w.tlockLeft = true;
    else if (dat.tmp2 == 2)
      w.tlockRight = true;
    else if (dat.tmp2 == 3)
      w.tlockUp = true;
    else if (dat.tmp2 == 4)
      w.tlockDown = true;
  }
  ob.tmp2[s] = dat.tmp2a;  // high byte cleared
  ob.pall[s] = dat.tmp3a;  // t_tmp3a is the object's palette (TRIGGER.S:
                           // "strip palette" -> ob_pall); tmp3a then clears.
  ob.tmp3[s] = static_cast<uint16_t>(dat.tmp3 << 8);  // low = pall, cleared
  ob.tmp4[s] = 0;
  ob.tmp5[s] = 0;
  ob.tmp6[s] = 0;
  ob.tmp7[s] = 0;
  ob.tmp8[s] = 0;
  ob.tmp9[s] = w.obNumber;  // high byte 0, low = ob number
  ob.wid[s] = 0;
  ob.hig[s] = 0;
  ob.wido[s] = 0;
  ob.higo[s] = 0;
  ob.tectx[s] = -1;
  ob.tecty[s] = -1;
  ob.tectw[s] = 0;
  ob.tecth[s] = 0;
  NmeRecord& rec = NmeDataFor(w, s);
  for (int k = 0; k < 32; ++k) rec.b[k] = 0;  // asm clears 32 of 48
  rec.aiPnt = nullptr;
  rec.aiTable = nullptr;
  rec.actTab = nullptr;
  if (isLock) {
    w.beenALock = static_cast<uint8_t>(w.beenALock + 1);
    w.otReset = 0;
    w.otTab += 1;
    w.otdTab += 1;
    w.obNumber = static_cast<uint8_t>(w.obNumber + 1);
    w.cotTab = w.otTab;
    w.cotdTab = w.otdTab;
    w.cobNumber = w.obNumber;
    w.otSave = 0;
    return true;
  }
  return false;
}

// trig_obs: walk the level's trigger list, spawning
// what has entered the trigger area (ot_cnt per call).
// disab_trigs is 0 in the source, so no master gate.
namespace {
void TrigWalk(EnemyWorld& w, bool lockGate) {
  if (lockGate &&
      (w.lockLeft || w.lockRight || w.lockUp || w.lockDown))
    return;
  if (w.trigList == nullptr || w.trigDat == nullptr) return;
  if (!w.otSet) {
    w.otTab = 0;
    w.cotTab = 0;
    w.otdTab = 0;
    w.cotdTab = 0;
    w.obNumber = 0;
    w.cobNumber = 0;
    w.otReset = 0;
    w.beenALock = 0;
    w.otSet = 0xff;
  }
  uint8_t otDex = w.otCnt;
  if (!w.otSave) {
    w.otSave = 0xff;
    SaveOldTp(w);
  }
  for (;;) {
    if (!w.otReset) {
      w.otTab = w.cotTab;
      w.otdTab = w.cotdTab;
      w.obNumber = w.cobNumber;
      w.otReset = 0xff;
    }
    const TriggerDef& def = w.trigList[w.otTab];
    if (def.pal == -1 && def.typ == 0xff) {
      w.otReset = 0;
      if (w.beenALock) return;
      w.otSet = 0;
      w.otSave = 0;
      return;
    }
    if (TrigIt(w)) return;
    w.otTab += 1;
    w.otdTab += 1;
    w.obNumber = static_cast<uint8_t>(w.obNumber + 1);
    otDex = static_cast<uint8_t>(otDex - 1);
    if (otDex == 0) return;
  }
}
}  // namespace

void TrigObs(EnemyWorld& w) { TrigWalk(w, true); }

// tobs2 (TRIGGER.S): the trigger walk without the scroll-lock gate.
void Tobs2(EnemyWorld& w) { TrigWalk(w, false); }

// obs_off: despawn live objects that have left the
// trigger area (persistent types are exempt).
void ObsOff(EnemyWorld& w) {
  Objects& ob = w.ob;
  if (w.disabScroll) return;
  for (int s = 15; s >= 0; --s) {
    if (s == w.plr) continue;
    if (!HiBit(ob.stat[s], obstat::On)) continue;
    const int t = ob.type[s];
    if (t == static_cast<int>(ActorType::Avalanch) ||
        t == static_cast<int>(ActorType::Avahead) ||
        t == static_cast<int>(ActorType::Detect) ||
        t == static_cast<int>(ActorType::Chopper) ||
        t == static_cast<int>(ActorType::Choprfl) ||
        t == static_cast<int>(ActorType::Chopdyn) ||
        t == static_cast<int>(ActorType::Cdamage) ||
        t == static_cast<int>(ActorType::Cflame) ||
        t == static_cast<int>(ActorType::Qualen))
      continue;
    const int x2 = ob.xpos[s] - 0x80;
    const int y2 = ob.ypos[s] - 0x80;
    bool off = false;
    if (x2 < w.tAreaX1 || x2 > w.tAreaX2) {
      off = true;
    } else {
      if (t != static_cast<int>(ActorType::RockmanRock) && y2 < w.tAreaY1)
        off = true;
      else if (y2 >= w.tAreaY2)
        off = true;
    }
    if (!off) continue;
    ob.stat[s] = 0;
    ob.stat1[s] = 0;
    ob.stat2[s] = 0;
    w.obOnList[s] = -1;
    NmeDetEndD1(w, s);
  }
}

// g_trig_area: compute the trigger window from the map
// position (level 11 gets a wider x window).
void GTrigArea(EnemyWorld& w) {
  int d0 = w.mapXP - 0x20;
  w.tAreaX1a = static_cast<int16_t>(d0);
  d0 -= 0x50 - 0x20;
  w.tAreaX1 = static_cast<int16_t>(d0);
  d0 += 0x50 + 0x100;
  w.tAreaX2a = static_cast<int16_t>(d0);
  d0 += 0x30;
  w.tAreaX2 = static_cast<int16_t>(d0);
  if (w.levnum == 11) {
    w.tAreaX1 = static_cast<int16_t>(w.tAreaX1 - 0x30);
    w.tAreaX1a = static_cast<int16_t>(w.tAreaX1a - 0x30);
    w.tAreaX2 = static_cast<int16_t>(w.tAreaX2 + 0x30);
    w.tAreaX2a = static_cast<int16_t>(w.tAreaX2a + 0x30);
  }
  if (w.WideGameplay()) {
    // Wide view (400px): the spawn/despawn window's
    // right edge moves out by the extra 144px so
    // enemies become visible at the new edge instead
    // of popping in mid-screen (Tyler, 2026-12-04).
    w.tAreaX2 = static_cast<int16_t>(w.tAreaX2 + 144);
    w.tAreaX2a = static_cast<int16_t>(w.tAreaX2a + 144);
  }
  d0 = w.mapYP - 0x20;
  w.tAreaY1a = static_cast<int16_t>(d0);
  d0 -= 0x20;
  w.tAreaY1 = static_cast<int16_t>(d0);
  d0 = w.mapYP + 0xe0;
  w.tAreaY2a = static_cast<int16_t>(d0);
  d0 += 0x40;
  w.tAreaY2 = static_cast<int16_t>(d0);
}

// get_und_plr (DETECT.S): fill the und_plr grid — 6 rows
// of 5 collision attributes starting above-left of the
// player's feet (pxdmod/pydmod offsets).
void GetUndPlr(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (w.mapBuff == nullptr || w.detectTab == nullptr || w.mapWideBytes <= 0) {
    for (int k = 0; k < 30; ++k) w.undPlr[k] = 1;  // full_safe
    return;
  }
  int cx = ob.xpos[i] - 0x10 - 0x80;
  if (cx < 0) cx = 0;
  const int colByte = (cx >> 4) << 1;
  int cy = ob.feet[i] - 0xc - 0x40 - 0x80;
  if (cy < 0) cy = 0;
  const int row0 = cy >> 4;
  for (int r = 0; r < 6; ++r) {
    for (int c = 0; c < 5; ++c) {
      const int off = (row0 + r) * w.mapWideBytes + colByte + c * 2;
      const uint16_t cell = static_cast<uint16_t>(
          (w.mapBuff[off] << 8) | w.mapBuff[off + 1]);
      w.undPlr[r * 5 + c] = w.detectTab[cell >> 3];
    }
  }
}

// clr_mode1 / clr_mode2 (GAME.S): clear the player's
// ladder flag and the mode-flag set.
void ClrMode1(EnemyWorld& w) {
  w.onLaddFlg = false;
  w.fallFlg = 0;
  w.jumpFlg = 0;
  w.fallDex = 0;
  w.attackFlg = 0;
  w.edgeRFlg = 0;
  w.edgeLFlg = 0;
  w.edgeFFlg = 0;
  w.ouchLeft = 0;
  w.ouchRight = 0;
  w.jumped = 0;
}

// set_p_tect (MAIN.S): set an object's body box.
void SetPTect(EnemyWorld& w, int i, int wid, int hig, int wido, int higo) {
  Objects& ob = w.ob;
  ob.wid[i] = static_cast<int16_t>(wid);
  ob.hig[i] = static_cast<int16_t>(hig);
  ob.wido[i] = static_cast<int16_t>(wido);
  ob.higo[i] = static_cast<int16_t>(higo);
}

// find_carrier (NMES.S): clear Carry on every live
// non-player object.
void FindCarrier(EnemyWorld& w) {
  Objects& ob = w.ob;
  for (int s = 15; s >= 0; --s) {
    if (s == w.plr) continue;
    if (!HiBit(ob.stat[s], obstat::On)) continue;
    SetHiBit(ob.stat1[s], obstat1::Carry, false);
  }
}

// other_lifts (NMES.S): is any other object (not the
// player, not self) carrying?
bool OtherLifts(EnemyWorld& w, int self) {
  Objects& ob = w.ob;
  for (int s = 15; s >= 0; --s) {
    if (s == w.plr || s == self) continue;
    if (!HiBit(ob.stat[s], obstat::On)) continue;
    if (HiBit(ob.stat1[s], obstat1::Carry)) return true;
  }
  return false;
}

// soff_lift (NMES.S): the player steps off lift i.
void SoffLift(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (w.disabLeftright) return;
  SetHiBit(ob.stat1[i], obstat1::Carry, false);
  w.onLift = false;
  w.liftTDelay = 0x30;
  MakeFall2(w);
}

// soff3 (NMES.S): clear carry state and jump state.
void Soff3(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetHiBit(ob.stat1[i], obstat1::Carry, false);
  w.onLift = false;
  w.jumpDex = 0;
  w.jumpFlg = 0;
  w.plrYSpd = 0;
}

// lift_detect (NMES.S): boarding/alighting for lift i —
// called from nr2 every frame with the lift's index.
void LiftDetect(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (w.deadFlag) return;
  if (w.liftTDelay != 0) {
    w.liftTDelay = static_cast<uint8_t>(w.liftTDelay - 1);
    return;
  }
  if (HiBit(ob.stat1[i], obstat1::Carry)) {
    if (HiBit(ob.stat[i], obstat::Dead)) {
      SoffLift(w, i);
      return;
    }
    if (Test4Plr(w, i)) return;  // still standing on it
    if (w.jumpFlg) return;
    SoffLift(w, i);
    return;
  }
  // Not carrying: can the falling player land on it?
  if (!w.fallFlg) return;
  if (!Test4Plr(w, i)) return;
  SetHiBit(ob.stat1[i], obstat1::Carry, true);
  w.onLift = true;
  if (TstHoles2(w)) return;
  if (w.disabLeftright) return;
  ClrMode1(w);
  w.jkicked = 0;
  w.hohFlg = 0;
  w.keelFlg = 4;
  w.plrYSpd = 0;
  if (w.plr >= 0) ob.ypos[w.plr] = ob.feet[w.plr];
}

namespace {
// Player frame constants (GAME.S equates).
inline constexpr int kStandFrm = 10, kRunFrm = 29, kBulldozerFrm = 35,
                     kClimbFrm = 49, kHohFrm = 59, kHohDela = 0xc;
// gabe_action bits used by control/standard.
inline constexpr uint16_t kGabeStand = 1, kGabeWalk = 2, kGabeRun = 64,
                          kGabeBull = 512, kGabeClimb = 4096,
                          kGabePickup = 16384;
// joy1 bit indices.
inline constexpr int kPadUp = 0, kPadDown = 1, kPadLeft = 2, kPadRight = 3;

bool Joy(EnemyWorld& w, int bit) { return (w.joy1 >> bit) & 1; }

// The .33 standard-input block of control's main_c:
// directional walking, ladder grabs, and the stand
// fallback. Returns the scroll-tail selector.
int StandardInput(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (w.stutter) {
    w.stutter = static_cast<uint8_t>(w.stutter - 1);
    return 0;
  }
  if (w.knifeFlg || w.gunFlg) return 0;
  GetUndPlr(w, i);
  w.walked = 0;
  w.walkingUp = 0;
  w.walkingDn = 0;
  w.walkingLft = 0;
  w.walkingRte = 0;
  if (w.plrPunching) {
    w.plrPunching = static_cast<uint8_t>(w.plrPunching - 1);
    goto s2a;
  }
  if (w.batsOn2) {
    // .w2: forced left walk.
    if (!w.walkingLft) w.walkingLft = 0xff;
    w.walkLrSpd = 1;
    WalkLft(w);
    w.walked = 0xff;
    if (w.teeterFlg) return 0;
    goto tud;
  }
  if (w.avaFlg2) {
    // .w1/.y1: latched avalanche run forces rightward walk.
    if (!w.walkingRte) w.walkingRte = 0xff;
    w.walkLrSpd = 1;
    WalkRte(w);
    w.walked = 0xff;
    if (w.teeterFlg) return 0;
    goto tud;
  }
  if (w.hohFlgl) {
    // .y2
    w.walkLrSpd = 1;
    WalkLft(w);
    w.walked = 0xff;
    if (w.teeterFlg) return 0;
    goto tud;
  }
  if (w.hohFlgr) {
    // .y1
    w.walkLrSpd = 1;
    WalkRte(w);
    w.walked = 0xff;
    if (w.teeterFlg) return 0;
    goto tud;
  }
  if (Joy(w, kPadRight)) {
    if (w.avaFlg) w.avaFlg2 = 0xff;  // force_run latch
    if (w.hohFlg) {
      w.hohFlgr = kHohDela * 2;
      w.climbSdel = kHohDela - 1;
    }
    if (!w.walkingRte) w.walkingRte = 0xff;
    w.walkLrSpd = 1;
    WalkRte(w);
    w.walked = 0xff;
    if (w.teeterFlg) return 0;
    goto tud;
  }
  if (!w.avaFlg && !w.hohFlgr && Joy(w, kPadLeft)) {
    if (w.batsOn) w.batsOn2 = 0xff;
    if (w.hohFlg) {
      w.hohFlgl = kHohDela * 2;
      w.climbSdel = kHohDela - 1;
    }
    if (!w.walkingLft) w.walkingLft = 0xff;
    w.walkLrSpd = 1;
    WalkLft(w);
    w.walked = 0xff;
    if (w.teeterFlg) return 0;
  }
tud:
  // .tud: up/down (skipped entirely while hanging).
  if (!w.hohFlg) {
    if (Joy(w, kPadUp)) {
      if (!LockTest(w) && TstOnLadd1(w)) {
        if (!w.chopLanded) {
          PlrAnim(w, kClimbFrm + 4);
          w.onLaddFlg = true;
          SetHiBit(ob.stat[i], obstat::XFlip, false);
          w.stutter2 = 6;
          MvPU2(w, i, 0x10);
          ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] & ~7);
          w.ladderDiag = 0;
          w.ladderUpdn = 0;
          w.plrYSpd = 1;
          return 0;
        }
        // chop landed: fall through to the down test.
      } else {
        w.walkingUp = 0xff;
        w.walkUdSpd = 1;
        WalkUp(w);
        w.walked = 0xff;
        goto s2a;
      }
    }
    if (Joy(w, kPadDown)) {
      if (!LockTest(w) && TstOnLadd2(w)) {
        w.climbOnLadd = 0xff;
        w.climbDel = 7;
        w.climbDex = 0;
        SetHiBit(ob.stat[i], obstat::XFlip, false);
        ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] & ~7);
        w.ladderDiag = 0;
        w.ladderUpdn = 0;
        w.plrYSpd = 1;
        return 0;
      }
      w.walkingDn = 0xff;
      w.walkUdSpd = 1;
      WalkDn(w);
      w.walked = 0xff;
    }
  }
s2a:
  // .2a: stand or walk bookkeeping.
  if (!w.walked) {
    if (w.onLaddFlg) return 0;
    if (!w.hohFlg) {
      w.standCnt += 1;
      Standard(w);
      w.runDel = 3;
    }
  } else {
    w.gabeAction = 0;
    w.gabeAction |= w.runFlg ? kGabeRun : kGabeWalk;
  }
  // .30
  return w.hohFlg ? 2 : 0;
}
}  // namespace

// main_c: the ground-state action dispatcher at the
// tail of control (bulldozer setup, combat traps,
// pre-jump/block, then standard input).
int MainC(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (!w.knifeFlg && !w.gunFlg) {
    if (w.batsOn || w.avaFlg) {
      w.runFlg = 0xff;
      goto n_k;
    }
    if (w.runFlg) {
      if (TstDButtonA(w)) {
        const int frm = ob.frm[i];
        if (frm >= kRunFrm && frm < kBulldozerFrm) {
          w.attackFlg = static_cast<uint8_t>(-3);
          w.bullFlg = 0xff;
          w.climbDel = 0;
          w.bullSpd = 3;
          w.gabeAction |= kGabeBull;
          PlrAnim(w, kBulldozerFrm);
          SetSfx(w, 17);  // bulldozer_s
          return 0;
        }
      }
      goto n_k;
    }
    // .l
    if (w.hohFlg) goto n_k;
    if (!w.kicking) {
      // .ap: punching, or neither punching nor kicking
      // (the original falls through to here).
      if (TstDButtonA(w)) {
        if (TstPickup(w)) return 0;
        if (TstGun(w)) return 0;
        if (TstKnife(w)) return 0;
        if (TstButtonB(w) && SetSuprkick(w)) return 0;
        SetPunch(w);
        return 0;
      }
    }
    // kicking only, or no double-tap: → .n_p
  }
n_p:
  if (w.fireGun) return StandardInput(w);
  if (!w.powerKick) {
    if (TstDButtonB(w)) {
      if (TstButtonA(w)) {
        ClrKnifegun(w);
        if (SetSuprkick(w)) return 0;
      }
      // .n_kck
      if (!TstButtonC(w)) {
        ClrKnifegun(w);
        SetKick(w);
        return 0;
      }
      SetBlock(w);
      return 0;
    }
    goto n_k;
  }
  // .dk
  ClrKnifegun(w);
  SetKick(w);
  return 0;
n_k:
  if (!w.xjmpFlg) {
    if (!TstDButtonC(w)) return StandardInput(w);
    if (!w.hohFlg && TstButtonB(w)) {
      SetBlock(w);
      return 0;
    }
  }
  // .32
  w.xjmpFlg = 0;
  ClrKnifegun(w);
  MakeJump(w);
  return 2;
}

// standard: the idle pose selector (stand / hang /
// climb / run-stop).
void Standard(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (w.teeterFlg) return;
  SetLoBit(ob.stat[i], obstat_a::Shadow, true);
  if (w.hohFlg) {
    SetPDefault(w);
    w.climbSdel = 9;
    w.climbDex = 0;
    if (ob.frm[i] == kHohFrm) return;
    PlrAnim(w, kHohFrm);
    return;
  }
  if (w.onLaddFlg) {
    w.ladderUpdn = 0;
    if (ob.frm[i] == kClimbFrm + 4) return;
    if (w.walkingUp) MvPU2(w, i, 4);
    PlrAnim(w, kClimbFrm + 4);
    return;
  }
  if (w.runFlg) {
    w.runFlg = 0;
    w.lJoy1 = 0;
    w.standCnt = 0;
    // fall into .norm
  }
  SetPDefault(w);
  w.gabeAction = 0;
  w.gabeAction |= kGabeStand;
  if (ob.frm[i] == kStandFrm) return;
  PlrAnim(w, kStandFrm);
}

// mod_xx / mod_yy: the player's map-relative position
// and in-tile phase, refreshed every frame.
void ModXX(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (i < 0) return;
  w.plrX = static_cast<int16_t>(ob.xpos[i] - w.mapXP);
  w.plrXP = static_cast<int16_t>((ob.xpos[i] + 4) & 0xf);
}

void ModYY(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (i < 0) return;
  w.plrY = static_cast<int16_t>(ob.ypos[i] - w.mapYP);
  w.plrYP = static_cast<int16_t>(ob.ypos[i] & 0xf);
}

// mv_p_u / mv_p_d family: raw player y moves.
void MvPU(EnemyWorld& w, int i, int spd) {
  w.ob.ypos[i] = static_cast<int16_t>(w.ob.ypos[i] - spd);
  ModYY(w);
}

void MvPD(EnemyWorld& w, int i, int spd) {
  if (PlrDnOk(w, i)) {
    ModYY(w);
    return;
  }
  w.ob.ypos[i] = static_cast<int16_t>(w.ob.ypos[i] + spd);
  ModYY(w);
}

void MvPU2(EnemyWorld& w, int i, int spd) {
  w.ob.ypos[i] = static_cast<int16_t>(w.ob.ypos[i] - spd);
  ModYY(w);
}

void MvPD2(EnemyWorld& w, int i, int spd) {
  w.ob.ypos[i] = static_cast<int16_t>(w.ob.ypos[i] + spd);
  ModYY(w);
}

// plr_dn_ok: down-move limit (feet near the map bottom
// and not falling).
bool PlrDnOk(EnemyWorld& w, int i) {
  if (w.fallFlg) return false;
  const int d1 = w.ob.feet[i] - w.mapYP;
  return d1 > 0x128 + 0x30;
}

// mod_feet: feet follow ypos; the feet phase bytes are
// the in-tile remainders used by the terrain tests.
void ModFeet(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  ob.feet[i] = ob.ypos[i];
  w.feetYP1 = static_cast<int16_t>(ob.feet[i] & 0xf);
  w.feetYP2 = static_cast<int16_t>((ob.feet[i] + 8) & 0xf);
  w.feetXP1 = static_cast<int16_t>(ob.xpos[i] & 0xf);
  w.feetXP2 = static_cast<int16_t>((ob.xpos[i] + 8) & 0xf);
}

void GetFeetFeet(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  const int d7 = ob.feet[i];
  w.feetYP1 = static_cast<int16_t>(d7 & 0xf);
  w.feetYP2 = static_cast<int16_t>((d7 + 8) & 0xf);
  w.feetXP1 = static_cast<int16_t>(ob.xpos[i] & 0xf);
  w.feetXP2 = static_cast<int16_t>((ob.xpos[i] + 8) & 0xf);
}

// lock_test: any scroll lock (or the special lock) set.
bool LockTest(EnemyWorld& w) {
  return w.lockUp || w.lockDown || w.lockLeft || w.lockRight || w.speshLock;
}

// p_lft_rte / p_up_dn: d-pad axis tests.
bool PLftRte(EnemyWorld& w) {
  return Joy(w, kPadLeft) || Joy(w, kPadRight);
}

bool PUpDn(EnemyWorld& w) { return Joy(w, kPadUp) || Joy(w, kPadDown); }

// control: the player's per-frame update — a priority
// chain over the mode flags (see GAME.S). The debug
// free-move block is compiled out in the original
// (debug equ 0) and omitted here.
int Control(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (i < 0) return 0;
  if (w.invincible) {
    // While dangling after a ladder hit (ladder_fall -1) the
    // flail anim must stay readable: hold the sprite solid
    // instead of strobing it away before the fall. The
    // invincibility timer still runs.
    if (w.ladderFall == -1) {
      SetLoBit(ob.stat[i], obstat_a::Null, false);
    } else {
      SetLoBit(ob.stat[i], obstat_a::Null,
               !LoBit(ob.stat[i], obstat_a::Null));
    }
    w.invincible = static_cast<uint8_t>(w.invincible - 1);
    if (!w.invincible) SetLoBit(ob.stat[i], obstat_a::Null, false);
  }
  if (w.stutter2) {
    w.stutter2 = static_cast<uint8_t>(w.stutter2 - 1);
    return 0;
  }
  w.pixYModU = 0;
  w.pixYModD = 0;
  w.pixXModL = 0;
  w.pixXModR = 0;
  ModXX(w);
  ModYY(w);
  // plr_c
  GetUndPlr(w, i);
  if (!w.jumpFlg && w.campfireOn) {
    DoCampfire(w);
    return 0;
  }
  if (w.waterDeath) {
    Waterdeath(w);
    return 0;
  }
  if (w.throwFlg) {
    NmeDetEndD0(w, i);  // plrdet_end
    return 2;
  }
  if (HiBit(ob.stat[i], obstat::Ouch)) {
    return PlrHurt(w) ? 0 : 2;  // bmi scrolly; death/no-hurt scrolly2
  }
  if (w.climbOffLadd) {
    ClimbOff(w);
    return 0;
  }
  if (w.climbOnLadd) {
    ClimbOn(w);
    return 0;
  }
  if (w.edgeRFlg || w.edgeLFlg) {
    OffEdge(w);
    XJumpD(w);
    // fall through to the fall test (.1z)
  } else if (w.keelFlg) {
    Keel(w);
    if (w.xjmpFlg) {
      w.keelFlg = 0;
      return MainC(w);
    }
    if (w.keelFlg) return 2;
    PlrAnim(w, kStandFrm);
    return 2;
  }
  if (w.jumpFlg) {
    Jump(w);
    if (w.waterDeath) {
      Waterdeath(w);
      return 0;
    }
    if (!w.hohFlg) {
      if (JtHoh(w)) return 2;
    }
    GetFeetFeet(w, i);
    J_Ud(w);
    JfLr(w);
    return 2;
  }
  // .1z
  if (w.fallFlg) {
    Fall(w);
    if (w.waterDeath) {
      Waterdeath(w);
      return 0;
    }
    if (w.xjmpFlg) {
      MakeJump(w);
      return 3;  // branched in: jump's rts skips scrolly2
    }
    if (w.disabLeftright) return 2;
    JfLr(w);
    return 2;
  }
  // .2z
  if (w.attackFlg && static_cast<int8_t>(w.attackFlg) > 0) {
    Attack(w);
    if (w.kickAgain) {
      ClrKnifegun(w);
      SetKick(w);
    }
    return 0;
  }
  if (w.pickupFlg) {
    w.gabeAction |= kGabePickup;
    Pickup(w);
    return 0;
  }
  if (w.blockFlg) {
    Block(w);
    return 0;
  }
  if (w.onLaddFlg) {
    w.gabeAction |= kGabeClimb;
    Climb(w);
    SetPTect(w, i, 2 * 12, 0x28, 4, 4);
    return 0;
  }
  if (w.gunFlg) {
    DoGun(w);
    return MainC(w);
  }
  if (w.knifeFlg) {
    DoKnife(w);
    return MainC(w);
  }
  if (w.teeterFlg) {
    EdgeTeeter(w);
    if (w.teeterFlg != static_cast<uint8_t>(-2)) {
      if (XJump(w)) {
        MakeJump(w);
        return 3;  // branched in: jump's rts skips scrolly2
      }
    }
    if (!w.waterDeath) return 0;
    if (w.teeterSide == 0)
      MvPR2(w, i, 0x10);
    else
      MvPL2(w, i, 0x10);
    Waterdeath(w);
    return 0;
  }
  if (w.bullFlg) {
    Bulldozer(w);
    return 0;
  }
  return MainC(w);
}

namespace {
// para1a (GAME.S): the jump parabola — per-frame y
// speeds, terminated by -128.
inline constexpr int8_t kPara1a[] = {
    6, 5, 5, 4, 5, 4, 4, 3, 4, 3, 3, 2, 1, 2, 2, 1,
    0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, -1, -1, 0, -1,
    -2, -2, -1, -2, -3, -3, -4, -3, -4, -4, -5, -4, -5, -5, -6, -128};
inline constexpr int kJumpFrm = 6, kMidJumpFrm = 7, kFallFrm = 8,
                     kJumpKickFrm = 18, kLongJumpFrm = 36;
inline constexpr uint16_t kGabeJump = 4, kGabeFall = 8, kGabeKick = 32;

// jkick_tect: the jump kick's strike box.
void JkickTect(EnemyWorld& w) {
  if (w.disabTect) return;
  GetDetBase(w, w.plr, 0x22, 0, -0x24, 0x22, 0x14);
}

// The shared long/short jump body; the frame-swap
// dex marks differ per variant.
void JumpBody(EnemyWorld& w, bool run) {
  Objects& ob = w.ob;
  const int i = w.plr;
  const int8_t v =
      w.jumpDex < 48 ? kPara1a[w.jumpDex] : static_cast<int8_t>(-128);
  if (v < 0) {
    if (v == -128) {
      // jump_fin
      MakeFall(w);
      w.plrYSpd = 5;
      w.disabWater = 1;
      Fall(w);
      return;
    }
    w.plrYSpd = -v;
    MvPD2(w, i, w.plrYSpd);
  } else {
    w.plrYSpd = v;
    MvPU2(w, i, w.plrYSpd);
  }
  w.jumpDex = static_cast<uint8_t>(w.jumpDex + 1);
  w.jumpXtra = static_cast<int8_t>(w.jumpXtra + 1);
  if (w.attackFlg) {
    if (!w.jkicked) {
      w.jkicked = 0xff;
      w.gabeAction |= kGabeKick;
      PlrAnim(w, kJumpKickFrm);
    }
    JkickTect(w);
    return;
  }
  const int dex = w.jumpDex;
  const bool jattHit = dex <= 34 && Jatt(w);
  if (!jattHit) {
    if (dex == 4) {
      PlrAnim(w, kMidJumpFrm);
      return;
    }
    if (run && dex == 12) {
      PlrAnim(w, kLongJumpFrm);
      return;
    }
    if (dex == (run ? 30 : 16)) {
      PlrAnim(w, kFallFrm);  // mid_jump_frm2 == fall_frm
      return;
    }
  }
  if (dex == (run ? 31 : 24)) {
    w.gabeAction = static_cast<uint16_t>(w.gabeAction & ~kGabeJump);
    w.gabeAction |= kGabeFall;
    if (PLftRte(w)) PlrAnim(w, kFallFrm);
  }
}
}  // namespace

// make_fall (DETECT.S): enter the fall state.
bool MakeFall(EnemyWorld& w) {
  w.fallFlg = 0xff;
  w.gabeAction |= kGabeFall;
  w.gabeAction = static_cast<uint16_t>(w.gabeAction & ~kGabeJump);
  w.jumpDex = 0;
  w.jumpFlg = 0;
  w.plrYSpd = 0;
  w.pastFeet = 0;
  w.fallDex = 4;
  return true;
}

// make_fall2 (DETECT.S): make_fall + left/right lock
// (the lift step-off entry).
void MakeFall2(EnemyWorld& w) {
  w.disabLeftright = true;
  MakeFall(w);
}

// get_det_base (GAME.S): the player's strike box,
// flip-adjusted like nme_det_base but with no record.
void GetDetBase(EnemyWorld& w, int i, int d3, int dx, int dy, int bw,
                int bh) {
  Objects& ob = w.ob;
  if (HiBit(ob.stat[i], obstat::XFlip)) {
    if (dx >= 0) dx = -dx;
    dx -= d3;
  }
  ob.tectx[i] = static_cast<int16_t>(ob.xpos[i] - 0x80 + dx);
  ob.tecty[i] = static_cast<int16_t>(ob.ypos[i] - 0x80 + dy);
  ob.tectw[i] = static_cast<int16_t>(bw);
  ob.tecth[i] = static_cast<int16_t>(bh);
}

// make_jump (GAME.S): set up a jump (mj2 clears the
// mode litter and releases any lift carrier).
void MakeJump(EnemyWorld& w) {
  PlrAnim(w, kJumpFrm);
  w.jumpFlg = 0xff;
  w.jumpDex = 0;
  w.jumpXtra = -4;
  w.jumped = 0xff;
  w.keelFlg = 4;
  w.plrJmoved = 0;
  w.jumpLim = 0;
  w.jumpDebo = 0;
  w.onLaddFlg = false;
  w.edgeFFlg = 0;
  w.edgeLFlg = 0;
  w.edgeRFlg = 0;
  w.attackFlg = 0;
  w.xjmpFlg = 0;
  w.punchkickDex = 0;
  w.onLift = false;
  w.jkicked = 0;
  w.gabeAction = 0;
  w.hohFlgr = 0;
  w.hohFlgl = 0;
  w.teeterFlg = 0;
  w.teeterSide = 0;
  w.feetYP1T = w.feetYP1;
  w.gabeAction |= kGabeJump;
  FindCarrier(w);
  SetSfx(w, w.runFlg ? 20 : 18);  // superjump_s / gjump_s
  w.tectHoh = w.undPlr[22] == 0x1f;  // und_bot+2 == special_1
  Jump(w);  // make_jump falls through into jump
}

// jump (GAME.S): one frame of the parabola; the run
// variant is the long jump.
void Jump(EnemyWorld& w) { JumpBody(w, w.runFlg != 0); }

// jatt (GAME.S): the mid-jump kick trap. Returns true
// when the kick was set up.
bool Jatt(EnemyWorld& w) {
  if (static_cast<int8_t>(w.attackFlg) == -1) return false;
  if (!TstDButtonB(w)) return false;
  SetSfx(w, 19);  // gjumpkick_s
  SetPTect(w, w.plr, 2 * 12, 0x24, 2, 4);
  w.attackFlg = 0xff;
  w.disabTect = false;
  return true;
}

// x_jump / x_jump_d (GAME.S): pre-jump traps — pressing
// (or double-tapping) C arms xjmp_flg.
bool XJump(EnemyWorld& w) {
  if (!TstButtonC(w)) return false;
  w.xjmpFlg = 0xff;
  return true;
}

bool XJumpD(EnemyWorld& w) {
  if (!TstDButtonC(w)) return false;
  w.xjmpFlg = 0xff;
  return true;
}

// stop_fall (GAME.S): land — clear the air modes and
// settle into standard or the stand pose.
void StopFall(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  ClrMode1(w);
  w.jkicked = 0;
  w.hohFlg = 0;
  w.hohFlgl = 0;
  w.hohFlgr = 0;
  w.disabLeftright = false;
  w.keelFlg = 4;
  NmeDetEndD0(w, i);  // plrdet_end
  SetLoBit(ob.stat[i], obstat_a::Shadow, true);
  SetSfx(w, 21);  // jumpland_s
  if (!w.runFlg)
    Standard(w);
  else
    PlrAnim(w, kStandFrm);
}

// fall (GAME.S): gravity while y < feet, then the
// landing tests (holes, teeter, land, water, obstacle).
void Fall(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (ob.frm[i] != kFallFrm) PlrAnim(w, kFallFrm);
  auto fallStep = [&]() {
    SetLoBit(ob.stat[i], obstat_a::Shadow, false);
    if (w.fallDex == 0) {
      w.fallDex = 4;
      if (w.plrYSpd != 6) w.plrYSpd += 1;  // max_fall_spd
    }
    w.fallDex = static_cast<uint8_t>(w.fallDex - 1);
    MvPD(w, i, w.plrYSpd);
    // The original adds d7 here, and mv_plr_dn leaves
    // d7 = the new ypos (via mod_yy) — so fall_distance
    // accumulates position, not speed. Kept literal.
    w.fallDistance = static_cast<int16_t>(w.fallDistance + ob.ypos[i]);
  };
  if (w.pastFeet) {
    fallStep();
    return;
  }
  int d7 = ob.feet[i];
  if (w.hohFlg) d7 -= 0x14;
  if (ob.ypos[i] < d7) {
    fallStep();
    return;
  }
  // .do_tests
  if (w.disabWater) {
    w.disabWater = static_cast<uint8_t>(w.disabWater - 1);
    return;
  }
  GetUndPlr(w, i);
  if (TstHoles2(w)) return;
  if (TstTeeter(w)) return;
  if (!TstLand(w)) {
    w.pastFeet = 0xff;
    fallStep();
    return;
  }
  bool water = false;
  if (!w.onLift && TstWater(w)) {
    SetWaterdeath(w);
    water = true;
  }
  if (!water && TstObsticle(w)) return;
  ob.ypos[i] = ob.feet[i];
  StopFall(w);
}

// ---- Player combat and weapons (GAME.S) ----
// The player's hand-to-hand chains (punch/kick/suprkick/block),
// the gun and knife draw/fire/throw cycles, and the proximity
// pickup, plus the MAIN.S button tests they all gate on.
//
// Conventions inherited from the original:
//  - The tst_button_* routines are bare `btst` against the pad
//    byte: they return here as bool "bit is set". Callers in the
//    original branch on beq for "not pressed", which is the same
//    test inverted. tst_button_* reads joy1 (held), tst_d_button_*
//    reads d_joy1 (bits that went down this frame, produced by
//    Joy1_Read's debounce in MAIN.S).
//  - The gun/knife/pickup animation stepper (anim/anim_1/3/7)
//    shares the climb_dex/climb_del counters — that is why those
//    fields are named for climbing; the original reuses the same
//    two RAM bytes for every player action animation.
//  - an_seqfrm sequences are (frame, duration) byte pairs where
//    negative frames are commands: -1 end, -2..-5 step forward/
//    back 12/22 px, -32..-39 detection-box setups (dt_end parks
//    the box via plrdet_end).
// This section uses SetHiByte/SetLoByte from the anonymous
// namespace earlier in enemies.cpp, and the already-ported
// GetDetBase / SetPTect / MoveXFace / MoveXNface / GetFreeOb /
// PLftRte / PUpDn / Standard.

namespace {
// Frame equates (GAME.S:24-88).
inline constexpr int kCbStandFrm = 10, kCbJabFrm = 11,
                     kCbRightCrossFrm = 12, kCbLeftCrossFrm = 14,
                     kCbUpperCutFrm = 16, kCbBackhand1Frm = 20,
                     kCbBackhand2Frm = 21, kCbMiddKickFrm = 23,
                     kCbHeadKickFrm = 24, kCbBodyKickFrm = 25,
                     kCbRoundhouseFrm = 26, kCbBlockStndFrm = 37,
                     kCbBlockCrchFrm = 39, kCbPickupFrm = 63,
                     kCbSuperKickFrm = 65, kCbDrawGunFrm = 75,
                     kCbDrawKnifeFrm = 79, kCbSlash1Frm = 81,
                     kCbSlash2Frm = 83, kCbKnfThrwFrm = 85;
// gabe_action bits (CLIFHANG.S:588-599).
inline constexpr uint16_t kCbGabePunch = 16, kCbGabeKick = 32,
                          kCbGabeBlock = 128, kCbGabeSuper = 1024,
                          kCbGabePickup = 16384, kCbGabeObject = 32768;
// Sfx (CLIFHANG.S:97-108). The set_punch chain uses the raw
// ids 9/10/11 from the source.
inline constexpr int kSfxHeadKick = 13, kSfxBodyKick = 14,
                     kSfxSuperKick = 15, kSfxSpinKick = 16,
                     kSfxPickup = 22, kSfxKnifeSlash = 24;
// max_ammo, CLIFHANG.S:44 is 12; port tuning (Tyler,
// 2026-12-04): an Uzi magazine holds 32 rounds and
// each shot is a 4-round burst, so a pickup gives
// 8 bursts.
inline constexpr int kMaxAmmo = 8;
inline constexpr int kKpow1 = 8;     // kpow1 (set_kick charge cap)

// an_seqfrm command bytes (GAME.S: an_end/an_sp*/dt_*).
inline constexpr int8_t kAnEnd = -1, kAnSp1 = -2, kAnSp2 = -3,
                        kAnSp3 = -4, kAnSp4 = -5, kDtEnd = -32,
                        kDt1 = -33, kDt1a = -34, kDt2 = -35,
                        kDt3 = -36, kDt4 = -37, kDt5 = -38, kDt6 = -39;

// Punch/kick sequences (GAME.S: jab*_seq, bakh_seq,
// kick*_seq, rndhouse_seq, suprkick_seq).
inline constexpr int8_t kJab1Seq[] = {kCbStandFrm, 0, kDt1, 0, kCbJabFrm, 6,
                                      kDtEnd, 0, kAnEnd, 0};
inline constexpr int8_t kJab2Seq[] = {kCbLeftCrossFrm, 4, kDt1, 0,
                                      kCbLeftCrossFrm + 1, 8, kDtEnd, 0,
                                      kCbLeftCrossFrm, 1, kAnEnd, 0};
inline constexpr int8_t kJab3Seq[] = {kCbRightCrossFrm, 4, kDt1, 0,
                                      kCbRightCrossFrm + 1, 8, kDtEnd, 0,
                                      kCbRightCrossFrm, 1, kAnEnd, 0};
inline constexpr int8_t kJab4Seq[] = {kAnSp3, 0, kCbUpperCutFrm, 4, kDt1a, 0,
                                      kCbUpperCutFrm + 1, 10, kDtEnd, 0,
                                      kCbUpperCutFrm, 4, kAnSp4, 0,
                                      kCbStandFrm, 0, kAnEnd, 0};
inline constexpr int8_t kBakhSeq[] = {kCbBackhand1Frm, 2, kDt6, 0,
                                      kCbBackhand2Frm, 3, kCbBackhand1Frm, 1,
                                      kDtEnd, 0, kCbStandFrm, 0, kAnEnd, 0};
inline constexpr int8_t kKick1Seq[] = {kCbMiddKickFrm, 3, kDt2, 0,
                                       kCbHeadKickFrm, 10, kDtEnd, 0,
                                       kCbMiddKickFrm, 3, kAnEnd, 0};
inline constexpr int8_t kKick2Seq[] = {kCbMiddKickFrm, 3, kDt3, 0,
                                       kCbBodyKickFrm, 10, kDtEnd, 0,
                                       kCbMiddKickFrm, 3, kAnEnd, 0};
inline constexpr int8_t kRndhouseSeq[] = {kCbRoundhouseFrm, 8, kAnSp1, 0,
                                          kDt4, 0, kCbRoundhouseFrm + 1, 16,
                                          kDtEnd, 0, kCbRoundhouseFrm + 2, 6,
                                          kAnSp2, 0, kCbStandFrm, 0,
                                          kAnEnd, 0};
inline constexpr int8_t kSuprkickSeq[] = {
    kCbSuperKickFrm, 8, kDt5, 0, kCbSuperKickFrm + 1, 6, kAnSp1, 0,
    kCbSuperKickFrm + 2, 6, kCbSuperKickFrm + 3, 6, kAnSp2, 0,
    kCbSuperKickFrm + 4, 6, kCbSuperKickFrm + 1, 6, kAnSp1, 0,
    kCbSuperKickFrm + 2, 6, kCbSuperKickFrm + 3, 6, kAnSp2, 0,
    kCbSuperKickFrm + 4, 6, kDtEnd, 0, kCbSuperKickFrm, 6, kCbStandFrm, 0,
    kAnEnd, 0};

// Byte-frame animation lists for the gun/knife/pickup cycles
// (GAME.S: pup_anim, gun_anim, gun_fire_anim, init_*_anim,
// knife_s*_anim). -1 terminates.
inline constexpr int8_t kPupAnim[] = {kCbPickupFrm, kCbPickupFrm + 1,
                                      kCbPickupFrm + 1, kCbPickupFrm, -1};
inline constexpr int8_t kGunAnim[] = {kCbDrawGunFrm, kCbDrawGunFrm + 1, -1};
inline constexpr int8_t kGunFireAnim[] = {
    kCbDrawGunFrm + 2, kCbDrawGunFrm + 3, kCbDrawGunFrm + 2, kCbDrawGunFrm + 3,
    kCbDrawGunFrm + 2, kCbDrawGunFrm + 3, kCbDrawGunFrm + 2, kCbDrawGunFrm + 3,
    -1};
inline constexpr int8_t kInitGunAnim[] = {kCbDrawGunFrm + 1, -1};
// knife_s1_anim has no terminator of its own in the source:
// it runs straight into knife_s2_anim's bytes, so the
// effective list is slash1 pair then slash2 pair then -1.
inline constexpr int8_t kKnifeS1Anim[] = {kCbSlash1Frm, kCbSlash1Frm + 1,
                                          kCbSlash2Frm, kCbSlash2Frm + 1, -1};
inline constexpr int8_t kKnifeS3Anim[] = {kCbSlash2Frm, kCbKnfThrwFrm, -1};
inline constexpr int8_t kInitKnifeAnim[] = {kCbDrawKnifeFrm + 1, -1};

// gset_fire (GAME.S, inside do_gun): start firing. When the
// chopper is up, or ammo remains, it tails into do_gun2.
void GSetFire(EnemyWorld& w);
// kset_fire (GAME.S, inside do_knife): start a slash (returns
// true — the original falls through into do_knife2) or arm a
// throw (returns false).
bool KSetFire(EnemyWorld& w);
// The drawn-weapon "put it away" exits (do_gun .fin / do_knife
// .fin, the latter after clr_knifegun at the grsf label).
void GunAway(EnemyWorld& w) {
  ClrKnifegun(w);
  PlrAnim(w, kCbDrawGunFrm);
  w.stutter = 8;
}
void KnifeAway(EnemyWorld& w) {
  ClrKnifegun(w);
  PlrAnim(w, kCbDrawKnifeFrm);
  w.stutter = 8;
}
// The shared drawn-weapon turn step (do_gun/do_knife .turn):
// count fire_turn down; at zero put the weapon away.
// Returns true when the caller should finish (weapon away).
bool DrawnTurn(EnemyWorld& w, bool knife) {
  Objects& ob = w.ob;
  const int i = w.plr;
  w.fireTurn = static_cast<uint8_t>(w.fireTurn - 1);
  if (w.fireTurn == 0) {
    if (knife)
      KnifeAway(w);
    else
      GunAway(w);
    return true;
  }
  if (Joy(w, kJoyLeft))
    SetHiBit(ob.stat[i], obstat::XFlip, true);
  else if (Joy(w, kJoyRight))
    SetHiBit(ob.stat[i], obstat::XFlip, false);
  return false;
}
}  // namespace

// sub_plr_nrg (DETECT.S:1924): subtract d7 energy from the
// player. Death when the hit meets either the lethal
// threshold (plr_nrg) or the remaining energy. Returns the
// tas outcome: true when dmg >= 8 (or on death).
bool SubPlrNrg(EnemyWorld& w, int dmg) {
  Objects& ob = w.ob;
  const uint8_t d = static_cast<uint8_t>(dmg);
  if (d >= w.plrNrg || d >= w.plrEnergy) {
    SetHiBit(ob.stat[w.plr], obstat::Dead, true);
    w.plrEnergy = 0;
    w.plrNrg = 0;
    SetSfx(w, kSfxDieYell);
    return true;
  }
  w.plrEnergy = static_cast<int16_t>(w.plrEnergy - d);
  return d >= 8;
}

// tst_button_a/b/c (MAIN.S:1815): is the (remappable) button
// bit set in the held pad byte?
bool TstButtonA(EnemyWorld& w) { return (w.joy1 >> w.buttonA) & 1; }
bool TstButtonB(EnemyWorld& w) { return (w.joy1 >> w.buttonB) & 1; }
bool TstButtonC(EnemyWorld& w) { return (w.joy1 >> w.buttonC) & 1; }
// tst_d_button_a/b/c (MAIN.S:1806): same test against
// d_joy1, the newly-pressed bits from the debounce.
bool TstDButtonA(EnemyWorld& w) { return (w.dJoy1 >> w.buttonA) & 1; }
bool TstDButtonB(EnemyWorld& w) { return (w.dJoy1 >> w.buttonB) & 1; }
bool TstDButtonC(EnemyWorld& w) { return (w.dJoy1 >> w.buttonC) & 1; }

// anim (GAME.S): step the byte-frame list at climb_dex.
// Returns true ("yes") when the list has ended.
bool Anim(EnemyWorld& w, const int8_t* seq) {
  const int8_t f = seq[w.climbDex];
  if (f < 0) return true;
  PlrAnim(w, f);
  w.climbDex = static_cast<uint8_t>(w.climbDex + 1);
  return false;
}
// anim_1/anim_3/anim_7: anim gated to every 2nd/4th/8th
// call by the climb_del counter.
bool Anim1(EnemyWorld& w, const int8_t* seq) {
  w.climbDel = static_cast<uint8_t>((w.climbDel + 1) & 1);
  if (w.climbDel) return false;
  return Anim(w, seq);
}
bool Anim3(EnemyWorld& w, const int8_t* seq) {
  w.climbDel = static_cast<uint8_t>((w.climbDel + 1) & 3);
  if (w.climbDel) return false;
  return Anim(w, seq);
}
bool Anim7(EnemyWorld& w, const int8_t* seq) {
  w.climbDel = static_cast<uint8_t>((w.climbDel + 1) & 7);
  if (w.climbDel) return false;
  return Anim(w, seq);
}

// plrdet_end (GAME.S): park the player's detection box.
void PlrDetEnd(EnemyWorld& w) { NmeDetEndD0(w, w.plr); }

// change_dir (GAME.S:716): face the way the pad is held.
void ChangeDir(EnemyWorld& w) {
  Objects& ob = w.ob;
  if (Joy(w, kJoyLeft))
    SetHiBit(ob.stat[w.plr], obstat::XFlip, true);
  else if (Joy(w, kJoyRight))
    SetHiBit(ob.stat[w.plr], obstat::XFlip, false);
}

// an_seqfrm (GAME.S): run one (frame, duration) sequence.
// punchkick_cmp is the current entry's duration and
// punchkick_dex the frames spent on it; command bytes are
// executed in a chain (the original's .retry loop) until a
// real frame or the end marker is reached.
void AnSeqfrm(EnemyWorld& w, const int8_t* seq) {
  if (w.punchkickDex != w.punchkickCmp) {
    w.punchkickDex = static_cast<uint8_t>(w.punchkickDex + 1);
    return;
  }
  for (;;) {  // .1 / .retry
    const int idx = w.punchkickCnt * 2;
    w.punchkickCmp = static_cast<uint8_t>(seq[idx + 1]);
    w.punchkickDex = 0;
    const int8_t f = seq[idx];
    if (f >= 0) {
      w.punchkickCnt = static_cast<uint8_t>(w.punchkickCnt + 1);
      PlrAnim(w, f);
      return;
    }
    if (f == kAnEnd) {  // .end
      w.attackFlg = 0;
      return;
    }
    switch (f) {
      case kAnSp1: MoveXFace(w, w.plr, 12); break;
      case kAnSp2: MoveXNface(w, w.plr, 12); break;
      case kAnSp3: MoveXFace(w, w.plr, 22); break;
      case kAnSp4: MoveXNface(w, w.plr, 22); break;
      case kDtEnd: PlrDetEnd(w); break;
      // dt_1: jab box. dt_1a: uppercut box.
      case kDt1: GetDetBase(w, w.plr, 0x18, 8, -0x40, 0x18, 0x10); break;
      case kDt1a: GetDetBase(w, w.plr, 0x0e, 8, -0x4c, 0x0e, 0x28); break;
      // dt_2: body-kick box. dt_3: head-kick box.
      case kDt2: GetDetBase(w, w.plr, 0x1e, 8, -0x30, 0x1e, 0x10); break;
      case kDt3: GetDetBase(w, w.plr, 0x1e, 8, -0x40, 0x1e, 0x18); break;
      // dt_4: roundhouse box. dt_5: superkick box.
      case kDt4: GetDetBase(w, w.plr, 0x22, 0, -0x36, 0x22, 0x14); break;
      case kDt5: GetDetBase(w, w.plr, 0x18, -0x14, -0x1c, 0x40, 0x1c); break;
      // dt_6: backhand box (d3 itself is negative here).
      case kDt6: GetDetBase(w, w.plr, -0x20, -0x20, -0x42, 0x28, 0x10); break;
      default: break;  // an_sp5..7 / dt_7 / dt_8: skipped (.retry)
    }
    w.punchkickCnt = static_cast<uint8_t>(w.punchkickCnt + 1);  // .retry
  }
}

// an_incfrm (GAME.S:3723): frame-counter stepper — advance
// punchkick_dex towards the target in d7; on reaching it,
// move to the next frame (frm+1) until punchkick_cnt meets
// the limit in d6, which ends the attack. No callers remain
// in the shipped source; ported as found.
void AnIncfrm(EnemyWorld& w, int cntLimit, int targetDex) {
  if (w.punchkickDex != static_cast<uint8_t>(targetDex)) {
    w.punchkickDex = static_cast<uint8_t>(w.punchkickDex + 1);
    return;
  }
  w.punchkickDex = 0;
  w.punchkickCnt = static_cast<uint8_t>(w.punchkickCnt + 1);
  if (w.punchkickCnt == static_cast<uint8_t>(cntLimit)) {
    w.attackFlg = 0;
    return;
  }
  PlrAnim(w, w.ob.frm[w.plr] + 1);
}

// set_punch (GAME.S:3260): start a jab, or — when the last
// jab connected (plr_punching) — chain the combo: alternating
// crosses by jab_cnt, or a backhand (attack 5) when the pad
// is held towards the player's back. Ends in clr_punch.
void SetPunch(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  w.punching = 0xff;
  if (!w.plrPunching) {
    w.jabCnt = 0;
    w.attackFlg = 1;  // .j1
    SetSfx(w, 9);
  } else {
    w.plrPunching = 0;
    const bool flip = HiBit(ob.stat[i], obstat::XFlip);
    const bool toBack = flip ? Joy(w, kJoyRight) : Joy(w, kJoyLeft);
    if (toBack) {
      w.attackFlg = 5;  // .set_bakh (no sfx on this branch)
    } else {
      w.jabCnt = static_cast<uint8_t>((w.jabCnt + 1) & 3);
      if (w.jabCnt == 0) {
        w.attackFlg = 1;  // .j1
        SetSfx(w, 9);
      } else if (w.jabCnt == 1) {
        w.attackFlg = 3;  // .j2 (cross mapping is swapped, as shipped)
        SetSfx(w, 9);
      } else if (w.jabCnt == 2) {
        w.attackFlg = 2;  // .j3
        SetSfx(w, 10);
      } else {
        w.attackFlg = 4;  // .j4
        SetSfx(w, 11);
      }
    }
  }
  ClrPunch(w);  // .clr falls through into clr_punch
}

// clr_punch (GAME.S:3297).
void ClrPunch(EnemyWorld& w) {
  w.punchkickDex = 0;
  w.punchkickCnt = 0;
  w.powerKick = 0;
  w.punching = 0;
  w.kicking = 0;
}

// set_kick (GAME.S:3331): start a kick. With B held, each
// call charges power_kick; at kpow1+1 the charge becomes
// the spin kick (attack 10) instead. A chained kick
// (kick_again, armed by do_kick1/2) starts at sequence
// count 1, and kick_cnt picks body vs head height.
void SetKick(EnemyWorld& w) {
  if (w.kickAgain) {
    w.punchkickCnt = 1;  // .ka
  } else if (!TstButtonB(w)) {
    w.punchkickCnt = 0;  // .kick
    w.kickCnt = 0;
  } else {
    w.kicking = 0xff;
    w.powerKick = static_cast<uint8_t>(w.powerKick + 1);
    if (w.powerKick >= kKpow1 + 1) {
      w.attackFlg = 10;  // .str
      w.punchkickCnt = 0;
      SetSfx(w, kSfxSpinKick);
      ClrKick(w);
    }
    return;  // still charging (or spun, via clr_kick)
  }
  // .1
  w.attackFlg = 8;
  SetSfx(w, kSfxBodyKick);
  if (w.kickCnt) {
    w.attackFlg = static_cast<uint8_t>(w.attackFlg + 1);  // 9: head kick
    SetSfx(w, kSfxHeadKick);
  }
  ClrKick(w);  // .clr
}

// clr_kick (GAME.S:3358). Note it does NOT clear
// punchkick_cnt (clr_punch does) — the kick chain keeps it.
void ClrKick(EnemyWorld& w) {
  w.punchkickDex = 0;
  w.powerKick = 0;
  w.punching = 0;
  w.kicking = 0;
  w.kickAgain = 0;
}

// set_suprkick (GAME.S:3310): the superkick costs 8 energy
// (sub_plr_nrg) and needs more than 8 to start. Returns the
// tas outcome.
bool SetSuprkick(EnemyWorld& w) {
  if (w.plrEnergy <= 8) return false;
  SubPlrNrg(w, 8);
  w.attackFlg = 0x0b;
  ClrKick(w);
  w.punchkickCnt = 0;
  w.gabeAction = 0;
  w.gabeAction |= kCbGabeSuper;
  SetSfx(w, kSfxSuperKick);
  SetPTect(w, w.plr, (2 * 12) + 4, 0x20, 8, 4);
  return true;
}

// setclr_punch / setclr_kick (GAME.S): after an attack
// sequence step, publish the gabe_action word — cleared
// first, then the punch/kick bit re-set while the attack
// is still live. (In setclr_kick the and with ~gabe_kick
// after the clear is a no-op, as shipped.)
void SetClrPunch(EnemyWorld& w) {
  w.gabeAction = 0;
  if (w.attackFlg) w.gabeAction |= kCbGabePunch;
}
void SetClrKick(EnemyWorld& w) {
  w.gabeAction = 0;
  if (!w.attackFlg) {
    w.gabeAction = static_cast<uint16_t>(w.gabeAction & ~kCbGabeKick);
    return;
  }
  w.gabeAction |= kCbGabeKick;
}

// attack (GAME.S:3367): dispatch on attack_flg through
// attack_rout. Entries 0, 6 and 7 are `bra.l 0` in the
// original — a jump to address 0; they are unreachable
// through control (it only calls attack with 1..5/8..11
// live) and are left as a no-op here.
void Attack(EnemyWorld& w) {
  switch (w.attackFlg) {
    case 1: DoJab1(w); break;
    case 2: DoJab2(w); break;
    case 3: DoJab3(w); break;
    case 4: DoJab4(w); break;
    case 5: DoBakh(w); break;
    case 8: DoKick1(w); break;
    case 9: DoKick2(w); break;
    case 10: DoRoundh(w); break;
    case 11: DoSuprkick(w); break;
    default: break;  // bra.l 0 in the original
  }
}

// do_jab1..4 / do_bakh (GAME.S:3388): run the jab sequence,
// then setclr_punch. The backhand also drops plr_punching
// once the attack has fully ended.
void DoJab1(EnemyWorld& w) {
  AnSeqfrm(w, kJab1Seq);
  SetClrPunch(w);
}
void DoJab2(EnemyWorld& w) {
  AnSeqfrm(w, kJab2Seq);
  SetClrPunch(w);
}
void DoJab3(EnemyWorld& w) {
  AnSeqfrm(w, kJab3Seq);
  SetClrPunch(w);
}
void DoJab4(EnemyWorld& w) {
  AnSeqfrm(w, kJab4Seq);
  SetClrPunch(w);
}
void DoBakh(EnemyWorld& w) {
  AnSeqfrm(w, kBakhSeq);
  if (!w.attackFlg) w.plrPunching = 0;
  SetClrPunch(w);
}

// tst_4_block / tst_4_super (GAME.S): mid-kick traps, only
// live at the very start of a kick sequence (cnt == 0).
bool Tst4Block(EnemyWorld& w) {
  if (w.punchkickCnt) return false;
  return TstButtonC(w);
}
bool Tst4Super(EnemyWorld& w) {
  if (w.punchkickCnt) return false;
  if (w.plrEnergy <= 8) return false;
  return TstButtonA(w);
}

// do_kick1 / do_kick2 (GAME.S): the block and superkick
// traps run first; the shared dk2 tail watches for a
// chained follow-up kick (plr_kicking, cnt >= 5, fresh B)
// which toggles kick_cnt for the next kick's height.
void DoKick1(EnemyWorld& w) {
  if (Tst4Block(w)) {
    SetBlock2(w);
    return;
  }
  if (Tst4Super(w)) {
    SetSuprkick(w);
    return;
  }
  AnSeqfrm(w, kKick1Seq);  // dk2
  SetClrKick(w);
  if (!w.plrKicking) return;
  if (w.punchkickCnt < 5) return;
  if (!TstDButtonB(w)) return;
  w.plrKicking = 0;
  w.kickAgain = 0xff;
  w.kickCnt = static_cast<uint8_t>(w.kickCnt ^ 1);
}
void DoKick2(EnemyWorld& w) {
  if (Tst4Block(w)) {
    SetBlock2(w);
    return;
  }
  if (Tst4Super(w)) {
    SetSuprkick(w);
    return;
  }
  AnSeqfrm(w, kKick2Seq);  // dk2
  SetClrKick(w);
  if (!w.plrKicking) return;
  if (w.punchkickCnt < 5) return;
  if (!TstDButtonB(w)) return;
  w.plrKicking = 0;
  w.kickAgain = 0xff;
  w.kickCnt = static_cast<uint8_t>(w.kickCnt ^ 1);
}
// do_roundh (GAME.S): roundhouse — same traps, no chain.
void DoRoundh(EnemyWorld& w) {
  if (Tst4Block(w)) {
    SetBlock2(w);
    return;
  }
  if (Tst4Super(w)) {
    SetSuprkick(w);
    return;
  }
  AnSeqfrm(w, kRndhouseSeq);
  SetClrKick(w);
}
// do_suprkick (GAME.S:3443): run the superkick sequence;
// when it ends, drop the gabe_super bit.
void DoSuprkick(EnemyWorld& w) {
  AnSeqfrm(w, kSuprkickSeq);
  if (!w.attackFlg)
    w.gabeAction = static_cast<uint16_t>(w.gabeAction & ~kCbGabeSuper);
}

// set_block2 (GAME.S): the kick-trap entry to blocking —
// cancels the attack and stops the spin-kick sfx, then
// falls into set_block.
void SetBlock2(EnemyWorld& w) {
  w.attackFlg = 0;
  w.stopSfx1 = kSfxSpinKick;  // kill macro: deferred to vblank
  SetBlock(w);
}
// set_block (GAME.S:3748): enter blocking — refused while
// a weapon is out, on a ladder, or hand-over-hand.
void SetBlock(EnemyWorld& w) {
  if (w.knifeFlg || w.gunFlg || w.onLaddFlg || w.hohFlg) return;  // sbx
  w.blockFlg = 0xff;
  w.gabeAction = 0;
  w.gabeAction |= kCbGabeBlock;
}
// block (GAME.S:3760): while B and C are both held, face
// the pad and show the standing or crouched block frame.
// Releasing either ends it (via standard).
void Block(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (!TstButtonB(w) || !TstButtonC(w)) {
    w.blockFlg = 0;
    w.gabeAction = static_cast<uint16_t>(w.gabeAction & ~kCbGabeBlock);
    Standard(w);
    return;
  }
  if (Joy(w, kJoyLeft))
    SetHiBit(ob.stat[i], obstat::XFlip, true);
  else if (Joy(w, kJoyRight))
    SetHiBit(ob.stat[i], obstat::XFlip, false);
  PlrAnim(w, Joy(w, kJoyDown) ? kCbBlockCrchFrm : kCbBlockStndFrm);
}

// clr_knifegun (GAME.S:1458): holster both weapons. Note
// init_gun is SET here (st.b) — the next draw starts from
// the "already initialised" branch.
void ClrKnifegun(EnemyWorld& w) {
  w.gunFlg = 0;
  w.knifeFlg = 0;
  w.fireGun = 0;
  w.gunDrawn = 0;
  w.initGun = 0xff;
}

// tst_pickup (GAME.S:925): DETECT has flagged a proximity
// pickup (on_pickup + pickup_obx/oby/type are set there).
bool TstPickup(EnemyWorld& w) {
  if (!w.onPickup) return false;
  w.pickupFlg = 0xff;
  w.climbDex = 0;
  w.climbDel = 0;
  return true;
}
// pickup (GAME.S:941): play the pickup animation; at its
// third frame, find the flagged object by exact position
// and type and collect it.
void Pickup(EnemyWorld& w) {
  Objects& ob = w.ob;
  if (Anim3(w, kPupAnim)) {  // .fin
    w.gabeAction = static_cast<uint16_t>(w.gabeAction & ~kCbGabePickup);
    w.gabeAction |= kCbGabeObject;
    w.pickupFlg = 0;
    w.climbDex = 0;
    w.climbDel = 3;
    w.initGun = 0;
    w.fireGun = 0;
    w.gunDrawn = 0;
    return;
  }
  if (w.climbDel) return;
  if (w.climbDex != 3) return;
  for (int s = kMaxObjects - 1; s >= 0; --s) {
    if (s == w.plr) continue;
    if (!HiBit(ob.stat[s], obstat::On)) continue;
    if (ob.xpos[s] != w.pickupObx || ob.ypos[s] != w.pickupOby) continue;
    if (ob.type[s] != w.pickupType) continue;
    // .yes: collect it (stat2 is deliberately left alone).
    ob.stat[s] = 0;
    ob.stat1[s] = 0;
    SetSfx(w, kSfxPickup);
    if (w.pickupType == static_cast<int>(ActorType::GunPickup)) {
      w.gotGun = 0xff;
      w.gunFlg = 0xff;
      w.gotKnife = 0;
      if (!w.chopFlg) {  // .gun: on chopper levels, no ammo grant
        w.gunAmmo = 0xff;
        w.ammoCnt = kMaxAmmo;
        PrntAmmoc(w);
      }
    } else if (w.pickupType == static_cast<int>(ActorType::KnifePickup)) {
      w.knivesDropped = static_cast<uint8_t>(w.knivesDropped - 1);
      w.gotKnife = 0xff;
      w.knifeFlg = 0xff;
      w.gotGun = 0;
      w.gunAmmo = 0;
      w.gunFlg = 0;
      PrntGabex(w);
    } else {
      w.gotGun = 0;
      w.gotKnife = 0;
    }
    return;
  }
}

// tst_gun (GAME.S:1011).
bool TstGun(EnemyWorld& w) {
  if (!w.gotGun) return false;
  w.gunFlg = 0xff;
  w.climbDex = 0;
  w.climbDel = 0;
  w.gunDrawn = 0;
  return true;
}
// do_gun (GAME.S:1032): the gun cycle — draw (init_gun_anim
// then gun_anim), hold/fire, turn, or put away.
void DoGun(EnemyWorld& w) {
  if (w.fireGun) {
    DoGun2(w);
    return;
  }
  if (w.gunDrawn) {
    if (TstDButtonA(w)) {
      GSetFire(w);
      return;
    }
    if (PLftRte(w)) {
      DrawnTurn(w, false);
      return;
    }
    if (PUpDn(w)) GunAway(w);
    return;
  }
  if (!w.initGun) {  // .1: draw, first stage
    if (Anim3(w, kInitGunAnim)) {
      w.initGun = 0xff;
      w.gunDrawn = 0xff;
      w.fireTurn = 8;
    }
    return;
  }
  // .1a: draw, second stage — ends by firing.
  if (Anim3(w, kGunAnim)) GSetFire(w);
}
namespace {
// gset_fire (see the forward declaration above).
void GSetFire(EnemyWorld& w) {
  w.fireGun = 0xff;
  w.climbDex = 0;
  w.climbDel = 3;
  w.fireTurn = 8;
  w.gunDrawn = 0xff;
  w.gunReload = 0;
  SetBullet(w);
  if (w.chopFlg) {
    DoGun2(w);
    return;
  }
  w.ammoCnt = static_cast<uint8_t>(w.ammoCnt - 1);
  if (w.ammoCnt) {
    DoGun2(w);
    return;
  }
  // Last round: the gun is spent and put away.
  w.gunAmmo = 0;
  w.gotGun = 0;
  w.gunFlg = 0;
  w.gotKnife = 0;
  w.fireGun = 0;
  PrntGabex(w);
  w.stutter2 = 8;
  w.stutter = 8;
  PlrAnim(w, kCbStandFrm);
}
}  // namespace
// do_gun2 (GAME.S:1097): the firing animation. A fresh A
// press at frame 7+ arms the reload (and turns the player);
// at the end, reload refires, otherwise the gun is held
// (draw_gun_frm+1) and firing stops.
void DoGun2(EnemyWorld& w) {
  if (Anim1(w, kGunFireAnim)) {  // .fin
    if (!w.ammoCnt) {            // .xa
      w.fireGun = 0;
      return;
    }
    if (w.gunReload) {
      GSetFire(w);
      return;
    }
    PlrAnim(w, kCbDrawGunFrm + 1);
    w.fireGun = 0;
    return;
  }
  if (w.climbDex < 7) return;
  if (!TstDButtonA(w)) return;
  w.gunReload = 0xff;
  ChangeDir(w);
}
// set_bullet (GAME.S:1134): spawn the player's bullet
// (type Bullet1) ahead of the gun, direction from facing.
void SetBullet(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  SetSfx(w, kSfxMachineGun);
  const int s = GetFreeOb(w);
  if (s < 0) return;
  ob.frm[s] = 0;
  int x = ob.xpos[i];
  if (HiBit(ob.stat[i], obstat::XFlip)) {
    ob.stat1[s] = 0x0020;
    ob.stat[s] = 0x1302;
    x -= 0x1c;
  } else {
    ob.stat1[s] = 0x0000;
    ob.stat[s] = 0x1102;
    x += 0x14;
  }
  ob.xpos[s] = static_cast<int16_t>(x);
  ob.stat2[s] = 0x6060;
  if (w.chopFreak) {  // chopper levels: priority + z-tect
    SetLoBit(ob.stat2[s], obstat2_a::ZTect, true);
    SetHiBit(ob.stat[s], obstat::Prior, true);
  }
  ob.type[s] = static_cast<uint8_t>(ActorType::Bullet1);
  ob.types[s] = static_cast<uint16_t>(ActorType::Bullet1);
  ob.ypos[s] = static_cast<int16_t>(ob.ypos[i] - 0x31);
  ob.feet[s] = ob.feet[i];
  ob.wid[s] = 0x10;
  ob.hig[s] = 4;
  ob.wido[s] = 8;
  ob.higo[s] = 2;
  ob.tmp8[s] = ob.tmp8[i];
  SetHiByte(ob.tmp1[s], 0x28);  // bullet lifetime (nr8)
  ob.tmp2[s] = 0;
}

// tst_knife (GAME.S:1335).
bool TstKnife(EnemyWorld& w) {
  if (!w.gotKnife) return false;
  w.knifeFlg = 0xff;
  w.climbDex = 0;
  w.climbDel = 0;
  w.gunDrawn = 0;
  return true;
}
// do_knife (GAME.S:1355): the knife cycle. fire_gun is the
// shared weapon-state byte: negative (0xff) = slashing,
// 1 = throwing, 0 = drawn/idle.
void DoKnife(EnemyWorld& w) {
  if (static_cast<int8_t>(w.fireGun) < 0) {
    DoKnife2(w);
    return;
  }
  if (w.fireGun) {
    DoKnife3(w);
    return;
  }
  if (w.gunDrawn) {
    if (TstDButtonA(w)) {
      if (KSetFire(w)) DoKnife2(w);
      return;
    }
    if (PLftRte(w)) {
      DrawnTurn(w, true);
      return;
    }
    if (PUpDn(w)) KnifeAway(w);
    return;
  }
  if (w.initGun) {  // already initialised: fire at once
    if (KSetFire(w)) DoKnife2(w);
    return;
  }
  if (Anim3(w, kInitKnifeAnim)) {
    w.initGun = 0xff;
    w.gunDrawn = 0xff;
    w.fireTurn = 8;
  }
}
namespace {
// kset_fire (see the forward declaration above).
bool KSetFire(EnemyWorld& w) {
  w.climbDex = 0;
  w.climbDel = 7;
  if (TstButtonB(w)) {  // B held: throw instead of slash
    w.fireGun = 1;
    return false;
  }
  w.fireGun = 0xff;
  w.fireTurn = 8;
  w.gunDrawn = 0xff;
  w.gunReload = 0;
  return true;  // falls through into do_knife2
}
}  // namespace
// do_knife2 (GAME.S:1405): the slash. The strike box is
// live while climb_dex is 2..4 (attack_flg = -2 for the
// DETECT pass), the slash sfx plays at dex 1 and 3, and a
// fresh A press at dex 3+ arms the reload/turn.
void DoKnife2(EnemyWorld& w) {
  if (Anim7(w, kKnifeS1Anim)) {  // .fin
    if (w.gunReload) {
      if (KSetFire(w)) DoKnife2(w);
      return;
    }
    PlrAnim(w, kCbDrawKnifeFrm + 1);
    w.fireGun = 0;
    PlrDetEnd(w);
    w.attackFlg = 0;
    return;
  }
  if (!w.climbDel && (w.climbDex == 1 || w.climbDex == 3))
    SetSfx(w, kSfxKnifeSlash);
  if (w.climbDex >= 2 && w.climbDex <= 4) {
    w.attackFlg = static_cast<uint8_t>(-2);
    GetDetBase(w, w.plr, 0x34, 6, -0x3c, 0x34, 0x20);
  }
  if (w.climbDex >= 3 && TstDButtonA(w)) {
    w.gunReload = 0xff;
    ChangeDir(w);
  }
}
// do_knife3 (GAME.S:1444): the throw — at climb_dex 2 the
// knife leaves (set_knf); the knife is then gone.
void DoKnife3(EnemyWorld& w) {
  if (Anim7(w, kKnifeS3Anim)) {  // .fin
    w.fireGun = 0;
    w.gotKnife = 0;
    w.knifeFlg = 0;
    return;
  }
  if (w.climbDel) return;
  if (w.climbDex != 2) return;
  SetKnf(w);
}
// set_knf (GAME.S:1466): spawn the thrown knife (type
// Knife) ahead of the player. Unlike set_bullet it sets
// stat2 before the facing test and clears nothing else.
void SetKnf(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  const int s = GetFreeOb(w);
  if (s < 0) return;
  int x = ob.xpos[i];
  ob.stat2[s] = 0x4020;
  if (HiBit(ob.stat[i], obstat::XFlip)) {
    ob.stat1[s] = 0x0020;
    ob.stat[s] = 0x1302;
    x -= 0x1c;
  } else {
    ob.stat1[s] = 0x0000;
    ob.stat[s] = 0x1102;
    x += 0x14;
  }
  ob.xpos[s] = static_cast<int16_t>(x);
  ob.ypos[s] = static_cast<int16_t>(ob.ypos[i] - 0x35);
  ob.type[s] = static_cast<uint8_t>(ActorType::Knife);
  ob.types[s] = static_cast<uint16_t>(ActorType::Knife);
  ob.feet[s] = ob.feet[i];
  ob.wid[s] = 0x10;
  ob.hig[s] = 4;
  ob.wido[s] = 8;
  ob.higo[s] = 2;
  ob.tmp8[s] = ob.tmp8[i];
}

// weap_sfx (GAME.S:582): the shared weapon swing sound.
void WeapSfx(EnemyWorld& w) {
  (void)w;
  SetSfx(w, 19);  // sfx 19
}

// ---- Ground movement and in-air steering (GAME.S) ----
// Fragment for enemies.cpp: append INSIDE namespace
// openstallone, before its closing brace. Ports the
// player's ground walks (walk_rte/lft/up/dn), the mv_p_*
// player-mover family, the in-air steering (jf_lr/j_ud),
// the level-2 slope helpers, the VRAM edge-address
// calculators, and the lift-carry nudges (mv_p_l1/r1 and
// mv_p_ulft/dlft from NMES.S) that move_lift_x/y tail-
// branch into -- those four retire the MvPL1/MvPR1/
// MvPUlft/MvPDlft hooks declared in enemies.h.
//
// Register conventions of the originals, mapped the same
// way the already-ported MvPU/MvPD family maps them:
//   a1 = the player object (obxyfrm + plr), d0 = plr
//   d7 = speed argument  -> the explicit `spd` parameter
//   mv_plr_* (no speed in d7) read plr_x_spd / plr_y_spd
// The DETECT.S feet/sprite tests these routines call are
// tas-idiom predicates: bmi = "yes". Their bool hooks
// below return that yes value; each hook comment states
// what "yes" means for that test.

namespace {
// joy1 bit indices (CLIFHANG.S: up 0, down 1, left 2,
// right 3). The header's kJoy* constants carry the same
// values; a local helper keeps this fragment standalone.
inline constexpr int kPadUpM = 0, kPadDownM = 1, kPadLeftM = 2,
                     kPadRightM = 3;
bool JoyM(const EnemyWorld& w, int bit) { return (w.joy1 >> bit) & 1; }

// mod_feet2 (GAME.S): store `value` as the player's feet
// and refresh the feet phase bytes. mod_feet2 falls into
// mod_feet3 + get_feet_x, which is exactly what the
// already-ported GetFeetFeet computes from feet/xpos.
void ModFeet2Val(EnemyWorld& w, int i, int value) {
  w.ob.feet[i] = static_cast<int16_t>(value);
  GetFeetFeet(w, i);
}

// ybase (GAME.S): plane-A nametable row base addresses
// for the scrolling edge calculators. The table in the
// source is rotated: rows 14/15 wrap to $c000/$c100 (the
// straight $c000-first version above it is commented
// out). GAME.S, ybase dc.w block before mod_lr_addrs.
inline constexpr uint16_t kYBase[16] = {
    0xc200, 0xc300, 0xc400, 0xc500, 0xc600, 0xc700, 0xc800, 0xc900,
    0xca00, 0xcb00, 0xcc00, 0xcd00, 0xce00, 0xcf00, 0xc000, 0xc100};

inline constexpr uint16_t kGabeEdgeM = 2048;  // gabe_edge
inline constexpr int kMaxFallSpdM = 6;        // max_fall_spd
}  // namespace

// plr_lft_ok (GAME.S): can the player move left without
// the camera following? Yes when he is more than $92
// into the map from its left edge. The plr_stop /
// plr_right check in the source (.1) is DEAD CODE: the
// lock test that branched to it is commented out and the
// fall-through path branches over it, so it never runs.
bool PlrLftOk(EnemyWorld& w) {
  const int i = w.plr;
  if (i < 0) return false;
  const int16_t d1 =
      static_cast<int16_t>(w.ob.xpos[i] - w.mapXP);
  return d1 > 0x92;
}

// plr_rte_ok (GAME.S): mirror test, $80+$e8 into the map.
// Its .1 block (plr_stop / plr_left) is dead for the
// same reason as plr_lft_ok's.
bool PlrRteOk(EnemyWorld& w) {
  const int i = w.plr;
  if (i < 0) return false;
  const int16_t d1 =
      static_cast<int16_t>(w.ob.xpos[i] - w.mapXP);
  return d1 <= 0x80 + 0xe8 + (w.WideGameplay() ? 144 : 0);
}

// mv_p_l (GAME.S): move the player left by spd, gated on
// plr_lft_ok (re-tested here even when the caller just
// tested it -- the original tests twice on the
// mv_plr_lft fall-through path). Sets walk_l.
void MvPL(EnemyWorld& w, int i, int spd) {
  if (!PlrLftOk(w)) {
    ModXX(w);
    return;
  }
  w.ob.xpos[i] = static_cast<int16_t>(w.ob.xpos[i] - spd);
  w.walkL = 0xff;
  ModXX(w);
}

// mv_p_r (GAME.S): mirror of mv_p_l. Sets walk_r.
void MvPR(EnemyWorld& w, int i, int spd) {
  if (!PlrRteOk(w)) {
    ModXX(w);
    return;
  }
  w.ob.xpos[i] = static_cast<int16_t>(w.ob.xpos[i] + spd);
  w.walkR = 0xff;
  ModXX(w);
}

// mv_p_l2 (GAME.S): unchecked left move (no plr_lft_ok,
// no walk_l). Declared in enemies.h; defined here.
void MvPL2(EnemyWorld& w, int i, int spd) {
  w.ob.xpos[i] = static_cast<int16_t>(w.ob.xpos[i] - spd);
  ModXX(w);
}

// mv_p_r2 (GAME.S): unchecked right move. Declared in
// enemies.h; defined here.
void MvPR2(EnemyWorld& w, int i, int spd) {
  w.ob.xpos[i] = static_cast<int16_t>(w.ob.xpos[i] + spd);
  ModXX(w);
}

// mv_p_l2a (GAME.S): plr_lft_ok-gated left move, but
// unlike mv_p_l it does NOT set walk_l.
void MvPL2a(EnemyWorld& w, int i, int spd) {
  if (!PlrLftOk(w)) {
    ModXX(w);
    return;
  }
  w.ob.xpos[i] = static_cast<int16_t>(w.ob.xpos[i] - spd);
  ModXX(w);
}

// mv_p_r2a (GAME.S): plr_rte_ok-gated right move, no
// walk_r (used by the ladder shuffle in walk_rte).
void MvPR2a(EnemyWorld& w, int i, int spd) {
  if (!PlrRteOk(w)) {
    ModXX(w);
    return;
  }
  w.ob.xpos[i] = static_cast<int16_t>(w.ob.xpos[i] + spd);
  ModXX(w);
}

// mv_p_u1 (GAME.S): unchecked up move by spd. (mv_p_u /
// mv_p_d / mv_p_u2 / mv_p_d2 are already ported as
// MvPU/MvPD/MvPU2/MvPD2; mv_p_d is the plr_dn_ok-gated
// one, mv_p_d1 below is not.)
void MvPU1(EnemyWorld& w, int i, int spd) {
  w.ob.ypos[i] = static_cast<int16_t>(w.ob.ypos[i] - spd);
  ModYY(w);
}

// mv_p_d1 (GAME.S): unchecked down move by spd (the
// lift-carry down nudge; mv_plr_dn1 loads plr_y_spd
// first, the lift path loads it from the lift instead).
void MvPD1(EnemyWorld& w, int i, int spd) {
  w.ob.ypos[i] = static_cast<int16_t>(w.ob.ypos[i] + spd);
  ModYY(w);
}

// mv_plr_lft (GAME.S): face left and move left at
// plr_x_spd, gated on plr_lft_ok; falls through into
// mv_p_l, which tests plr_lft_ok a second time.
void MvPlrLft(EnemyWorld& w) {
  const int i = w.plr;
  if (i < 0) return;
  if (!PlrLftOk(w)) {
    ModXX(w);
    return;
  }
  const int spd = w.plrXSpd;
  SetHiBit(w.ob.stat[i], obstat::XFlip, true);
  MvPL(w, i, spd);
}

// mv_plr_rte (GAME.S): face right and move right at
// plr_x_spd, gated on plr_rte_ok (tested twice, as in
// the original fall-through into mv_p_r).
void MvPlrRte(EnemyWorld& w) {
  const int i = w.plr;
  if (i < 0) return;
  if (!PlrRteOk(w)) {
    ModXX(w);
    return;
  }
  const int spd = w.plrXSpd;
  SetHiBit(w.ob.stat[i], obstat::XFlip, false);
  MvPR(w, i, spd);
}

// mv_p_l1 (GAME.S, tail-called by NMES.S move_lift_x):
// the horizontal lift-carry nudge. Moves the PLAYER at
// plr_x_spd (move_lift_x stored the lift's x speed
// there). Unlike mv_p_l there is no plr_lft_ok test;
// instead there is an absolute screen-space stop at
// xpos <= $84 and the plr_stop/plr_right gate. Does not
// touch the player's flip (that is mv_plr_lft1, a
// different entry the lift code does not use).
void MvPL1(EnemyWorld& w, int /*lift*/) {
  const int i = w.plr;
  if (i < 0) return;
  if (w.plrStop && w.plrRight) return;  // mvx11: no mod_xx
  if (static_cast<int16_t>(w.ob.xpos[i]) <= 0x84) {
    ModXX(w);
    return;
  }
  w.ob.xpos[i] = static_cast<int16_t>(w.ob.xpos[i] - w.plrXSpd);
  w.walkL = 0xff;
  ModXX(w);
}

// mv_p_r1 (GAME.S, tail-called by NMES.S move_lift_x):
// the right lift-carry nudge. No position limit at all
// (asymmetric with mv_p_l1's $84 stop -- kept literal).
void MvPR1(EnemyWorld& w, int /*lift*/) {
  const int i = w.plr;
  if (i < 0) return;
  if (w.plrStop && w.plrLeft) return;  // mvx11: no mod_xx
  w.ob.xpos[i] = static_cast<int16_t>(w.ob.xpos[i] + w.plrXSpd);
  w.walkR = 0xff;
  ModXX(w);
}

// mv_p_ulft (NMES.S): the up lift-carry nudge. A wrapper
// that points the mover at the player and falls into
// mv_p_u1 with d7 = plr_y_spd (set by move_lift_y from
// the lift's y speed).
void MvPUlft(EnemyWorld& w, int /*lift*/) {
  const int i = w.plr;
  if (i < 0) return;
  MvPU1(w, i, w.plrYSpd);
}

// mv_p_dlft (NMES.S): the down lift-carry nudge. The
// player is only dragged down while his feet are above
// map_y_p + $128+$38; at or below that the lift moves
// without him.
void MvPDlft(EnemyWorld& w, int /*lift*/) {
  const int i = w.plr;
  if (i < 0) return;
  const int16_t d2 =
      static_cast<int16_t>(w.ob.feet[i] - w.mapYP);
  if (d2 >= 0x128 + 0x38) return;
  MvPD1(w, i, w.plrYSpd);
}

// tst_slope (GAME.S): level 2 is the slope level. While
// the player's x is left of $d00+$80 he is on the slope.
// On every other level the routine returns WITHOUT
// touching slope_flg, so a stale flag survives a level
// change (kept literal).
void TstSlope(EnemyWorld& w) {
  if (w.levnum != 2) return;
  const int i = w.plr;
  if (i < 0) return;
  w.slopeFlg = static_cast<int16_t>(w.ob.xpos[i]) < 0xd00 + 0x80
                   ? 0xff
                   : 0;
}

// double_spd (GAME.S): the z-speed doubler test used by
// j_ud. Yes on level 2 (the slope level), and on level
// $a while the bats are on.
bool DoubleSpd(EnemyWorld& w) {
  if (w.levnum == 2) return true;
  if (w.levnum == 0xa && w.batsOn) return true;
  return false;
}

// slope_up (GAME.S): the slope z-compensation for a
// leftward/uphill step of `spd`. slope_eor is a toggle:
// eor.b #1 flips it on every call and the routine only
// acts on the calls where it becomes 1, so slopes move
// the player every OTHER call. Blocked (tst_feet_up
// yes) aborts after the toggle.
void SlopeUp(EnemyWorld& w, int spd) {
  const int i = w.plr;
  if (i < 0) return;
  if (!w.slopeFlg) return;
  w.slopeEor = static_cast<uint8_t>(w.slopeEor ^ 1);
  if (w.slopeEor == 0) return;
  if (TstFeetUp(w)) return;
  w.plrYSpd = static_cast<int16_t>(spd);
  MvPU2(w, i, w.plrYSpd);  // mv_plr_up2
  ModFeet2Val(w, i, w.ob.feet[i] - w.plrYSpd);
}

// slope_dn (GAME.S): mirror of slope_up for a
// rightward/downhill step.
void SlopeDn(EnemyWorld& w, int spd) {
  const int i = w.plr;
  if (i < 0) return;
  if (!w.slopeFlg) return;
  w.slopeEor = static_cast<uint8_t>(w.slopeEor ^ 1);
  if (w.slopeEor == 0) return;
  if (TstFeetDn(w)) return;
  w.plrYSpd = static_cast<int16_t>(spd);
  MvPD2(w, i, w.plrYSpd);  // mv_plr_dn2
  ModFeet2Val(w, i, w.ob.feet[i] + w.plrYSpd);
}

// fall_edge (GAME.S): the teeter-fall. While the player
// tips off an edge he falls at the capped gravity rate
// and drifts sideways (away from the edge, by
// teeter_side) at walk_lr_spd. Over water he dies
// instead (set_waterdeath, then clr_mode1).
void FallEdge(EnemyWorld& w) {
  const int i = w.plr;
  if (i < 0) return;
  GetUndPlr(w, i);
  if (TstWater(w)) {
    SetWaterdeath(w);
    w.climbDex = 0;
    w.teeterFlg = 0;
    w.gabeAction =
        static_cast<uint16_t>(w.gabeAction & ~kGabeEdgeM);
    ClrMode1(w);
    return;
  }
  if (w.fallDex == 0) {
    w.fallDex = 4;
    if (w.plrYSpd != kMaxFallSpdM) w.plrYSpd += 1;
  }
  w.fallDex = static_cast<uint8_t>(w.fallDex - 1);
  MvPD2(w, i, w.plrYSpd);  // mv_plr_dn2
  const int d7 = w.walkLrSpd;
  if (w.teeterSide == 0)
    MvPR2(w, i, d7);
  else
    MvPL2(w, i, d7);
}

// j_ud (GAME.S): in-air z (up/down the screen) steering.
// Refreshes the under-player grid (via get_und_plr_old,
// whose feet-based sampling is identical to
// get_und_plr's), then moves the player and his feet
// anchor by walk_ud_spd -- doubled where double_spd
// says yes. The feet step recomputes the speed and the
// double_spd test from scratch, as the original does.
void J_Ud(EnemyWorld& w) {
  const int i = w.plr;
  if (i < 0) return;
  GetUndPlr(w, i);  // get_und_plr_old: same sampling
  if (JoyM(w, kPadUpM)) {
    if (TstFeetUp(w)) return;  // blocked above
    w.plrJmoved = 0xff;
    int d7 = w.walkUdSpd;
    if (DoubleSpd(w)) d7 = static_cast<int16_t>(d7 << 1);
    MvPU(w, i, d7);  // mv_p_u
    int d1 = w.walkUdSpd;
    if (DoubleSpd(w)) d1 = static_cast<int16_t>(d1 << 1);
    ModFeet2Val(w, i, w.ob.feet[i] - d1);
    return;
  }
  if (JoyM(w, kPadDownM)) {
    if (TstFeetDn(w)) return;  // blocked below
    if (PlrDnOk(w, i)) return;
    w.plrJmoved = 0xff;
    int d7 = w.walkUdSpd;
    if (DoubleSpd(w)) d7 = static_cast<int16_t>(d7 << 1);
    MvPD(w, i, d7);  // mv_p_d (re-tests plr_dn_ok)
    int d1 = w.walkUdSpd;
    if (DoubleSpd(w)) d1 = static_cast<int16_t>(d1 << 1);
    ModFeet2Val(w, i, w.ob.feet[i] + d1);
  }
}

// jf_lr (GAME.S): in-air x steering. Two regimes:
//  - run_flg set (a running jump): direction is the
//    player's FACING (xflip), speed is walk_lr_spd, or
//    3x walk_lr_spd while not falling; slope step 2.
//  - otherwise direction is the joypad, speed is 2x
//    walk_lr_spd; slope step 1.
// A blocked feet test zeroes plr_x_spd and returns.
// QUIRK (kept): in the non-run regime on level 2, if
// right is NOT pressed the code branches back to the
// right-move path anyway (.a -> .rt), so the player
// drifts right on level 2 with no input.
void JfLr(EnemyWorld& w) {
  const int i = w.plr;
  if (i < 0) return;
  if (w.pastFeet) return;
  if (w.runFlg) {
    if (HiBit(w.ob.stat[i], obstat::XFlip)) {
      // .jl: facing left
      if (TstFeetLeft(w)) {
        w.plrXSpd = 0;
        return;
      }
      int d7 = w.walkLrSpd;
      if (!w.fallFlg) d7 = static_cast<int16_t>((d7 << 1) + w.walkLrSpd);
      w.plrXSpd = static_cast<int16_t>(d7);
      w.plrJmoved = 0xff;
      MvPlrLft(w);
      SlopeUp(w, 2);
      return;
    }
    // .jr: facing right
    if (TstFeetRight(w)) {
      w.plrXSpd = 0;
      return;
    }
    int d7 = w.walkLrSpd;
    if (!w.fallFlg) d7 = static_cast<int16_t>((d7 << 1) + w.walkLrSpd);
    w.plrXSpd = static_cast<int16_t>(d7);
    w.plrJmoved = 0xff;
    MvPlrRte(w);
    SlopeDn(w, 2);
    return;
  }
  // .1: joypad-steered
  if (JoyM(w, kPadRightM) || w.levnum == 2) {
    // .rt (level 2 reaches here even with no right
    // input -- see the quirk note above)
    if (TstFeetRight(w)) {
      w.plrXSpd = 0;
      return;
    }
    const int d7 = static_cast<int16_t>(w.walkLrSpd << 1);
    w.plrXSpd = d7;
    w.plrJmoved = 0xff;
    MvPlrRte(w);
    SlopeDn(w, 1);
    return;
  }
  if (JoyM(w, kPadLeftM)) {
    if (TstFeetLeft(w)) {
      w.plrXSpd = 0;
      return;
    }
    const int d7 = static_cast<int16_t>(w.walkLrSpd << 1);
    w.plrXSpd = d7;
    w.plrJmoved = 0xff;
    MvPlrLft(w);
    SlopeUp(w, 1);
  }
}

// walk_rte (GAME.S): one frame of walking right.
// Branches, in order: hand-over-hand shuffle, ladder
// shuffle, the plain walk. The plain walk is gated by
// the camera window (plr_rte_ok's $168 limit is tested
// here directly), sprite-sprite blocking, the feet
// tests, plr_stop, edge and hole tests; then either the
// run branch (run_flg, or a fresh double-press within
// run_delay frames of standing) or the plain step.
// Both step paths end in the slope_dn tail with step 2
// (run) or 1 (walk).
void WalkRte(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (i < 0) return;
  if (w.hohFlg) {
    // .hoh: hand-over-hand shuffle right
    w.hohFlgr = static_cast<uint8_t>(w.hohFlgr - 1);
    if (TstHohRight(w)) {
      Standard(w);
      return;
    }
    HohShuf(w);
    w.plrXSpd = 1;
    if (w.climbSdel) return;
    const int d7 =
        (w.climbDex == 1 || w.climbDex == 3) ? 0xc : 3;
    SetHiBit(ob.stat[i], obstat::XFlip, false);
    MvPR2(w, i, d7);
    return;
  }
  if (w.onLaddFlg) {
    // .clmb: ladder shuffle right
    SetHiBit(ob.stat[i], obstat::XFlip, false);
    if (TstClimbRight(w)) {
      Standard(w);
      return;
    }
    if (!PlrRteOk(w)) return;
    ClimbShuf(w);
    if (w.climbSdel) return;
    if (w.climbDex == 0) return;
    MvPR2a(w, i, 8);
    return;
  }
  SaveRestart(w);
  // Local ".standard" exit: when up/down is also held
  // the walk animation plays without a step; otherwise
  // the player goes to the standard (idle) routine.
  auto localStandard = [&]() {
    if (!PUpDn(w)) {
      Standard(w);
      return;
    }
    AnimWalk(w);
  };
  // Wide mode: Gabe's right screen bound moves out
  // with the view (Tyler, 2026-12-04 — invisible walls
  // at the old 256px bound when the camera is locked).
  if (static_cast<int16_t>(ob.xpos[i] - w.mapXP) >
      0x80 + 0xe8 + (w.WideGameplay() ? 144 : 0)) {
    localStandard();
    return;
  }
  if (TstS2sRight(w, w.plr)) {
    // Blocked by another object: face right and stand.
    SetHiBit(ob.stat[i], obstat::XFlip, false);
    Standard(w);
    return;
  }
  if (TstFeetRight(w)) {
    localStandard();
    return;
  }
  if (w.plrStop) {
    localStandard();
    return;
  }
  if (TstEdge(w)) {
    localStandard();
    return;
  }
  if (TstHoles(w)) return;  // hole fall triggered
  if (w.runFlg || [&]() {
        // .z2: run trigger -- a right press already in
        // l_joy1, repeated within run_delay of standing,
        // and not on a lift.
        if (w.onLift) return false;
        if (w.standCnt > 5) return false;  // run_delay
        if (!((w.dJoy1 >> kPadRightM) & 1)) return false;
        if (!((w.lJoy1 >> kPadRightM) & 1)) return false;
        w.runFlg = 0xff;
        return true;
      }()) {
    // .run (force_run = 1, so the ava_flg2 check is in)
    if (!w.avaFlg2 && !w.campfireOn && !JoyM(w, kPadRightM)) {
      Standard(w);
      return;
    }
    // .y1
    int d1 = static_cast<int16_t>(w.walkLrSpd << 1);
    if (w.slopeFlg) d1 = static_cast<int16_t>(d1 + w.walkLrSpd);
    w.plrXSpd = d1;
    MvPlrRte(w);
    AnimWalk(w);
    SlopeDn(w, 2);
    return;
  }
  // .1: the plain step
  w.lJoy1 = static_cast<uint8_t>(w.joy1);
  w.standCnt = 0;
  w.plrXSpd = w.walkLrSpd;
  MvPlrRte(w);
  AnimWalk(w);
  SlopeDn(w, 1);
}

// walk_lft (GAME.S): mirror of walk_rte. Differences
// from the right walk, all kept: the camera gate is
// $92 (plr_lft_ok's limit), the sprite-block exit SETS
// xflip, the run branch is gated on bats_on2 instead of
// ava_flg2/campfire, releasing the direction CLEARS
// run_flg before standard (walk_rte does not), and the
// run step has NO slope 3x addition (walk_rte's run
// step is 3x walk_lr_spd on a slope; this one is 2x
// everywhere). Slope tail is slope_up.
void WalkLft(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (i < 0) return;
  if (w.hohFlg) {
    // .hoh: hand-over-hand shuffle left
    w.hohFlgl = static_cast<uint8_t>(w.hohFlgl - 1);
    if (TstHohLeft(w)) {
      Standard(w);
      return;
    }
    HohShuf(w);
    w.plrXSpd = 1;
    if (w.climbSdel) return;
    const int d7 =
        (w.climbDex == 1 || w.climbDex == 3) ? 0xc : 3;
    SetHiBit(ob.stat[i], obstat::XFlip, true);
    MvPL2(w, i, d7);
    return;
  }
  if (w.onLaddFlg) {
    // .clmb: ladder shuffle left
    SetHiBit(ob.stat[i], obstat::XFlip, true);
    if (TstClimbLeft(w)) {
      Standard(w);
      return;
    }
    if (!PlrLftOk(w)) return;
    ClimbShuf(w);
    if (w.climbSdel) return;
    if (w.climbDex == 0) return;
    MvPL2a(w, i, 8);
    return;
  }
  SaveRestart(w);
  auto localStandard = [&]() {
    if (!PUpDn(w)) {
      Standard(w);
      return;
    }
    AnimWalk(w);
  };
  if (static_cast<int16_t>(ob.xpos[i] - w.mapXP) <= 0x92) {
    localStandard();
    return;
  }
  if (TstS2sLeft(w, w.plr)) {
    SetHiBit(ob.stat[i], obstat::XFlip, true);
    Standard(w);
    return;
  }
  if (TstFeetLeft(w)) {
    localStandard();
    return;
  }
  if (w.plrStop) {
    localStandard();
    return;
  }
  if (TstEdge(w)) {
    localStandard();
    return;
  }
  if (TstHoles(w)) return;
  if (w.runFlg || [&]() {
        if (w.onLift) return false;
        if (w.standCnt > 5) return false;  // run_delay
        if (!((w.dJoy1 >> kPadLeftM) & 1)) return false;
        if (!((w.lJoy1 >> kPadLeftM) & 1)) return false;
        w.runFlg = 0xff;
        return true;
      }()) {
    // .run
    if (!w.batsOn2 && !JoyM(w, kPadLeftM)) {
      w.runFlg = 0;
      Standard(w);
      return;
    }
    // .y1
    w.plrXSpd = static_cast<int16_t>(w.walkLrSpd << 1);
    MvPlrLft(w);
    AnimWalk(w);
    SlopeUp(w, 2);
    return;
  }
  // .1: the plain step
  w.lJoy1 = static_cast<uint8_t>(w.joy1);
  w.standCnt = 0;
  w.plrXSpd = w.walkLrSpd;
  MvPlrLft(w);
  AnimWalk(w);
  SlopeUp(w, 1);
}

// walk_up (GAME.S): one frame of walking up-screen (z).
// On level 7 the feet test is skipped while ypos <=
// $140 (the top stretch is open). A blocked step goes
// to standard unless a diagonal (left/right also held)
// is being pressed, in which case nothing happens.
void WalkUp(EnemyWorld& w) {
  const int i = w.plr;
  if (i < 0) return;
  SaveRestart(w);
  if (TstS2sUp(w, w.plr)) return;  // blocked by an object
  if (w.levnum == 7 &&
      static_cast<int16_t>(w.ob.ypos[i]) <= 0x140) {
    // .ab
    if (PLftRte(w)) return;
    Standard(w);
    return;
  }
  if (TstFeetUp(w)) {
    if (w.avaFlg2) return;
    if (PLftRte(w)) return;
    Standard(w);
    return;
  }
  // .1: the step (run doubles the z speed)
  int d1 = w.walkUdSpd;
  if (w.runFlg) d1 = static_cast<int16_t>(d1 + w.walkUdSpd);
  w.plrYSpd = static_cast<int16_t>(d1);
  MvPU(w, i, w.plrYSpd);  // mv_plr_up
  if (w.batsOn2) return;
  if (w.avaFlg2) return;
  if (PLftRte(w)) return;  // no walk anim on a diagonal
  AnimWalk(w);
}

// walk_dn (GAME.S): mirror of walk_up, without the
// level-7 exception.
void WalkDn(EnemyWorld& w) {
  const int i = w.plr;
  if (i < 0) return;
  SaveRestart(w);
  if (TstS2sDn(w, w.plr)) return;  // blocked by an object
  if (TstFeetDn(w)) {
    if (w.avaFlg2) return;
    if (PLftRte(w)) return;
    Standard(w);
    return;
  }
  // .1: the step (run doubles the z speed)
  int d1 = w.walkUdSpd;
  if (w.runFlg) d1 = static_cast<int16_t>(d1 + w.walkUdSpd);
  w.plrYSpd = static_cast<int16_t>(d1);
  MvPD(w, i, w.plrYSpd);  // mv_plr_dn
  if (w.batsOn2) return;
  if (w.avaFlg2) return;
  if (PLftRte(w)) return;  // no walk anim on a diagonal
  AnimWalk(w);
}

// mod_lr_addrs (GAME.S): the plane-A VRAM word addresses
// of the left and right scrolling edges (the columns the
// DMA edge blits write). Pure address arithmetic on
// map_x_p / map_y_p through the ybase row table, masked
// into the $c000 nametable page.
void ModLrAddrs(EnemyWorld& w) {
  const int yIdx = (w.mapYP & 0xff) >> 4;
  uint16_t d6 = kYBase[yIdx];
  uint16_t d5 = d6;
  const int xOff =
      ((w.mapXP & 0x1ff) >> 4) << 2;
  d6 = static_cast<uint16_t>((d6 + xOff) & 0xcfff);
  w.lEdgeAddr1 = d6;
  w.lEdgeAddr2 = static_cast<uint16_t>((d6 + 2) & 0xcfff);
  const int xOff2 =
      ((static_cast<uint16_t>(w.mapXP + (w.WideStream() ? 480 : 336)) &
        0x1ff) >>
       4)
      << 2;
  d5 = static_cast<uint16_t>((d5 + xOff2) & 0xcfff);
  w.rEdgeAddr1 = d5;
  w.rEdgeAddr2 = static_cast<uint16_t>((d5 + 2) & 0xcfff);
}

// mod_tb_addrs (GAME.S): the top and bottom scrolling
// edge addresses; the second address of each pair is a
// full nametable row (+128 words... in address units,
// +128) below the first.
void ModTbAddrs(EnemyWorld& w) {
  const int xOff = ((w.mapXP & 0x1ff) >> 4) << 2;
  uint16_t d6 = static_cast<uint16_t>(xOff);
  uint16_t d5 = static_cast<uint16_t>(xOff);
  const int yIdx = (w.mapYP & 0xff) >> 4;
  d6 = static_cast<uint16_t>((d6 + kYBase[yIdx]) & 0xcfff);
  w.tEdgeAddr1 = d6;
  w.tEdgeAddr2 = static_cast<uint16_t>((d6 + 128) & 0xcfff);
  const int yIdx2 =
      (static_cast<uint16_t>(w.mapYP + 240) & 0xff) >> 4;
  d5 = static_cast<uint16_t>((d5 + kYBase[yIdx2]) & 0xcfff);
  w.bEdgeAddr1 = d5;
  w.bEdgeAddr2 = static_cast<uint16_t>((d5 + 128) & 0xcfff);
}

// nr14: explosion. Plays once and turns off; on chopper
// levels it triggers rifle fire mid-animation.
void Nr14Explosion(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetLoBit(ob.stat[i], obstat_a::Null, false);
    ob.tmp1[i] = 0;
    SetNmeAnim2(w, i, kAnim_exp_anm, kAnimDel_exp_del);
  }
  DeclareType(w, i);
  w.spriteSet = kSprExp;
  NmeAnimater(w, i);
  if (static_cast<int8_t>(LoByte(ob.tmp7[i])) < 0) {
    ob.stat[i] = 0;
    ob.stat1[i] = 0;
    return;
  }
  if (!w.chopFreak && w.chopFlg && w.newNmeFrm && LoByte(ob.tmp7[i]) == 3)
    RfSet(w, i);
}


// =====================================================================
// BOSS BATCH — staged section for game/enemies.cpp
//
// Append everything below at the end of enemies.cpp, just before
// the final `}  // namespace openstallone`. It uses helpers from
// the anonymous namespaces above it in the file (HiByte/LoByte
// are in objects.h; SetHiByte/SetLoByte, SetArca and RokAnim /
// RokAnim2 are defined earlier in enemies.cpp).
//
// DISPATCH TABLE (kActorRout) replacements:
//   [26] nullptr -> Nr25Strongman   // nr25 strongman
//   [27] nullptr -> Nr26Boxer       // nr26 boxer
//   [28] nullptr -> Nr27Judoman     // nr27 judo man
//   [29] nullptr -> Nr28Qualen      // nr28 qualen BOSS
//   [30] nullptr -> Nr29Travers     // nr29 travers BOSS
//   [46] nullptr -> Nr30Rifleman2   // nr45 chopper rifleman:
//                                   //   the source is `bra nr30`
//   [47] nullptr -> Nr46Chopdyn     // nr46 chopper dynamite
//   [48] nullptr -> Nr47Strngboss   // nr47 strongman BOSS
//   [49] nullptr -> Nr48Kfuboss     // nr48 kungfu BOSS (kynette)
//   [50] nullptr -> Nr49Boxboss     // nr49 boxer BOSS
//
// SCOPE NOTE (differs from the original task text): in the real
// nme_rout table the routine number is the type index minus one
// in this range, so the strongman/kungfu/boxer BOSSES are
// nr47/nr48/nr49 at types 48/49/50 — not nr46/47/48 at types
// 46/47/48. Type 46 is nr45 (a pure alias of nr30) and type 47
// is nr46, the chopper dynamite thrower, ported here too
// because it sits in the same block. See BOSS_NOTES.md.
// =====================================================================

namespace {
// Sprite-table selectors for the boss families: the *_bit
// routines in the source just point nme_handles at the family's
// tables; here they pick the spriteSet the draw hook reads.
void StrAnim(EnemyWorld& w, int i) {
  w.spriteSet = kSprStr;
  NmeAnimater(w, i);
}
void StrAnim2(EnemyWorld& w, int i, const int16_t* anm) {
  w.spriteSet = kSprStr;
  Nme1Frame(w, i, anm);
}
void BoxAnim(EnemyWorld& w, int i) {
  w.spriteSet = kSprBox;
  NmeAnimater(w, i);
}
void BoxAnim2(EnemyWorld& w, int i, const int16_t* anm) {
  w.spriteSet = kSprBox;
  Nme1Frame(w, i, anm);
}
void JudAnim(EnemyWorld& w, int i) {
  w.spriteSet = kSprJud;
  NmeAnimater(w, i);
}
void JudAnim2(EnemyWorld& w, int i, const int16_t* anm) {
  w.spriteSet = kSprJud;
  Nme1Frame(w, i, anm);
}
void QuaAnim(EnemyWorld& w, int i) {
  w.spriteSet = kSprQua;
  NmeAnimater(w, i);
}
void QuaAnim2(EnemyWorld& w, int i, const int16_t* anm) {
  w.spriteSet = kSprQua;
  Nme1Frame(w, i, anm);
}
void TraAnim(EnemyWorld& w, int i) {
  w.spriteSet = kSprTra;
  NmeAnimater(w, i);
}
void TraAnim2(EnemyWorld& w, int i, const int16_t* anm) {
  w.spriteSet = kSprTra;
  Nme1Frame(w, i, anm);
}

// True once the current sequence has run out (ob_tmp7a < 0).
bool SeqDone(const EnemyWorld& w, int i) {
  return static_cast<int8_t>(LoByte(w.ob.tmp7[i])) < 0;
}
}  // namespace

// ---- Grab/throw family (NMES.S grab_*, DETECT.S wham) ----
// The strongman/boxer/judo/travers grab moves all funnel
// through these. grab_range/grab_sideok signalled through the
// tas idiom in the source; here they return bool (true = the
// a_yes path).

// gc2: release the grab state.
void Gc2(EnemyWorld& w) {
  w.throwFlg = 0;
  w.thrownFlg = 0;
}

// grab_clr: reset the AI record, and release the grab state
// unless a throw is still in flight.
void GrabClr(EnemyWorld& w, int i) {
  NmeCcc(w, i);
  if (w.throwFlg == 0) Gc2(w);
}

// grab_range: can this enemy grab the player right now? On
// success it also ends the player's detection box (plrdet_end,
// GAME.S:3696 — identical in shape to nme_detendd0), clears
// the enemy's Hit bit and zeroes the record's hitdn.
bool GrabRange(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (w.throwFlg != 0 || w.jumpFlg != 0 || w.fallFlg != 0 ||
      w.invincible != 0)
    return false;
  const int plr = w.plr;
  if (plr < 0 || HiBit(ob.stat[plr], obstat::Ouch)) return false;
  if (!InZLimits(w, i)) return false;
  if (!InXLimits3(w, i)) return false;
  SetHiBit(ob.stat[i], obstat1::Hit, false);
  NmeDataFor(w, i).SetByte(nme_rec::kHitDn, 0);
  NmeDetEndD0(w, plr);  // plrdet_end
  return true;
}

// grab_sideok: "yes" when the player is close to either screen
// edge — the grab moves treat that as NOT ok (they would throw
// the player off-screen), so callers fail when this is true.
bool GrabSideok(EnemyWorld& w) {
  const int sx = w.ob.xpos[w.plr] - w.mapXP;
  return sx >= 0x80 + 0xe8 - 0x20 + (w.WideGameplay() ? 144 : 0) ||
         sx <= 0x92 + 0x20;
}

// equal_feet: the grabbed player shares the enemy's feet line.
void EqualFeet(EnemyWorld& w, int i) {
  w.ob.feet[w.plr] = w.ob.feet[i];
}

// set_plr_wham (DETECT.S:1802): put the player into the
// "whammed" state the player routine animates from.
void SetPlrWham(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int p = w.plr;
  SetHiBit(ob.stat[p], obstat::Ouch, true);
  SetLoByte(ob.tmp5[p], 1);   // do whammy
  ob.tmp6[p] = 0;
  SetLoByte(ob.tmp4[p], 4);
  SetHiByte(ob.tmp5[p], 8);
}

// sub_plr_nrgd1 (DETECT.S:1942): apply grab damage to the
// player. Lethal damage sets the player's Dead bit and plays
// the death yell. Returns the tas result (damage >= 8); the
// grab callers ignore it, as in the source.
bool SubPlrNrgD1(EnemyWorld& w, int dmg) {
  Objects& ob = w.ob;
  if (dmg >= w.plrNrg) {
    SetHiBit(ob.stat[w.plr], obstat::Dead, true);
    w.plrEnergy = 0;
    SetSfx(w, kSfxDieYell);
    return true;
  }
  w.plrEnergy = static_cast<int16_t>(w.plrEnergy - dmg);
  return dmg >= 8;
}

// anim_plr_nme (NMES.S:9379): move the grabbed player to the
// held position and show the throw frame (plr_anim is the
// player batch's hook).
void AnimPlrNme(EnemyWorld& w) {
  Objects& ob = w.ob;
  ob.xpos[w.plr] = w.throwX;
  ob.ypos[w.plr] = w.throwY;
  PlrAnim(w, w.throwFrm);
}

namespace {
// The shared tail of every grab/throw control routine (the
// .last blocks in str_break / box_headbutt / jud_over /
// jud_spin / tra_headb): position the held player from the
// move's xyf table at the current sequence index. `base` is
// the facing correction the .rte/.lft paths apply (0x20 for
// str/box/tra, 0x28 for jud_over, 0 for jud_spin).
void PositionThrownPlr(EnemyWorld& w, int i, const int16_t* xyf,
                       int base) {
  Objects& ob = w.ob;
  const int idx = LoByte(ob.tmp7[i]);
  int d2 = xyf[idx * 4];
  const int d3 = xyf[idx * 4 + 1];
  int d4 = ob.xpos[i];
  int d5 = ob.ypos[i];
  const bool plrFlip = HiBit(ob.stat[w.plr], obstat::XFlip);
  if (!HiBit(ob.stat[i], obstat::XFlip)) {  // .rte
    if (plrFlip) d2 += base;
    d2 -= base;
    d4 += d2;
  } else {  // .lft
    if (plrFlip) d2 -= base;
    d4 -= d2;
  }
  d5 -= d3;
  w.throwX = static_cast<int16_t>(d4);
  w.throwY = static_cast<int16_t>(d5);
  w.throwFrm = xyf[idx * 4 + 2];
  AnimPlrNme(w);
}

// One frame of a grab/throw control routine, after the caller
// has stepped its animation and handled the sequence-end case.
// At the trigger frame (on a new frame) the throw lands:
// wham the player, apply damage, set the player's tmp4 high
// byte, and either finish with a positional shove (str_break's
// breakStyle) or drop into the held-position tail. On other
// frames the player is simply repositioned while throw_flg
// holds. invertXHit is jud_spin's reversed XHit sense.
void ThrowFrame(EnemyWorld& w, int i, const int16_t* xyf, int base,
                int trigger, int dmg, bool invertXHit,
                bool breakStyle) {
  Objects& ob = w.ob;
  const int p = w.plr;
  if (LoByte(ob.tmp7[i]) == trigger && w.newNmeFrm) {
    w.throwFlg = 0;
    if (!breakStyle) w.thrownFlg = 0xff;
    SetPlrWham(w);
    SubPlrNrgD1(w, dmg);
    SetHiByte(ob.tmp4[p], 0xff);
    ob.ypos[p] = static_cast<int16_t>(ob.ypos[p] + 0x10);
    const bool flip = HiBit(ob.stat[i], obstat::XFlip);
    SetLoBit(ob.stat[p], obstat_a::XHit, invertXHit ? !flip : flip);
    if (breakStyle) {
      // str_break only: shove the player and finish when both
      // face the same way; otherwise fall into the tail.
      const bool plrFlip = HiBit(ob.stat[p], obstat::XFlip);
      if (plrFlip && flip) {
        ob.xpos[p] = static_cast<int16_t>(ob.xpos[p] - 0x18);
        return;
      }
      if (!plrFlip && !flip) {
        ob.xpos[p] = static_cast<int16_t>(ob.xpos[p] + 8);
        return;
      }
    } else {
      ob.ypos[p] = static_cast<int16_t>(ob.ypos[p] - 8);
    }
    PositionThrownPlr(w, i, xyf, base);
    return;
  }
  if (w.throwFlg == 0) return;
  PositionThrownPlr(w, i, xyf, base);
}
}  // namespace

// home_z2 (NMES.S:8629): walk the feet toward the target in
// ob_tmp3 (travers stores the player's feet there). True when
// within +/-4 of the target, or when a probe bails (which also
// sets nme_wbail, as in the source). Uses the ouup/oudn hooks.
bool HomeZ2(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  const int target = ob.tmp3[i];
  const int feet = ob.feet[i];
  const int wspd = NmeDataFor(w, i).Word(nme_rec::kKfuWspd);
  if (target + 4 < feet) {  // .up
    if (OuUp(w, i, -1, 2)) {
      w.nmeWbail = true;
      return true;
    }
    KfuYmove(w, i, -wspd);
    return false;
  }
  if (target - 4 > feet) {  // .dn
    if (OuDn(w, i, 0, 4)) {
      w.nmeWbail = true;
      return true;
    }
    KfuYmove(w, i, wspd);
    return false;
  }
  return true;
}

// qua_xmove / qua_xmove_f (NMES.S:9003): qualen's movers —
// kfu_xmove without the background probes, screen bounds
// 0x92 / 0x168, result read back through nme_wbail.
namespace {
bool QuaMlft(EnemyWorld& w, int i, int d7) {
  Objects& ob = w.ob;
  if (ob.xpos[i] - w.mapXP <= 0x92) {
    w.nmeWbail = true;
    return true;
  }
  ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] - d7);
  w.nmeWbail = false;
  return false;
}
bool QuaMrte(EnemyWorld& w, int i, int d7) {
  Objects& ob = w.ob;
  if (ob.xpos[i] - w.mapXP >
      0x80 + 0xe8 + (w.WideGameplay() ? 144 : 0)) {
    w.nmeWbail = true;
    return true;
  }
  ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] + d7);
  w.nmeWbail = false;
  return false;
}
}  // namespace
void QuaXmove(EnemyWorld& w, int i, int d7) {
  if (HiBit(w.ob.stat[i], obstat::XFlip))
    QuaMlft(w, i, d7);
  else
    QuaMrte(w, i, d7);
}
void QuaXmoveF(EnemyWorld& w, int i, int d7) {
  if (HiBit(w.ob.stat[i], obstat::XFlip))
    QuaMrte(w, i, d7);
  else
    QuaMlft(w, i, d7);
}

// set_ds2 (NMES.S:2220): the tail of set_dynstk with the arc
// chosen by the caller instead of the distance bucket — nr46
// feeds it chop_tt entries. The body below mirrors SetDynstk
// (enemies.cpp, nr12 section) from the arc load on; SetArca is
// the dynaman section's helper, defined earlier in this file.
// One divergence from the source: the z-speed separation is
// measured against the player, where the original reads a
// register (d6) that set_dynstk's own flow sets to plr but
// nr46's flow leaves stale — see BOSS_NOTES.md.
void SetDs2(EnemyWorld& w, int i, int arcWordBase) {
  Objects& ob = w.ob;
  const int s = GetFreeOb(w);
  if (s < 0) return;
  const int plr = w.plr;
  const int arcY = kN12Arcs[arcWordBase];
  const int arcSpd = kN12Arcs[arcWordBase + 1];
  int arcZ = kN12Arcs[arcWordBase + 2];
  if (!HiBit(ob.stat[i], obstat::XFlip)) arcZ &= 0xff00;
  SetArca(w, s, arcSpd, arcY, arcZ);
  ob.types[s] = static_cast<uint16_t>(ActorType::Dynamite);
  ob.type[s] = static_cast<uint8_t>(ActorType::Dynamite);
  int x = ob.xpos[i];
  if (w.chopFlg || HiBit(ob.stat[i], obstat::XFlip)) {
    ob.stat[s] = 0x1302;
    SetLoByte(ob.stat1[s], 0x6a);
    SetHiByte(ob.stat2[s], 0x30);
    x -= 0x28;
  } else {
    ob.stat[s] = 0x1102;
    SetLoByte(ob.stat1[s], 0x4a);
    SetHiByte(ob.stat2[s], 0x30);
    x += 0x28;
  }
  SetHiByte(ob.stat1[s], 0x08);
  SetLoByte(ob.stat2[s], 0x20);
  // .s1 block (NMES.S:2259-2280) is skipped on the chopper
  // path: no z-speed, stat2 or, or YMoveDir writes there.
  if (!w.chopFlg) {
    int dz = static_cast<int>(ob.feet[plr]) - ob.feet[i];
    if (dz < 0) dz = -dz;
    dz >>= 3;
    const int zspd = kDynZSpd[dz < 16 ? dz : 15];
    SetHiByte(ob.stat2[s], static_cast<uint8_t>(HiByte(ob.stat2[s]) | 1));
    if (GetAbovBelo(w, i))
      SetLoBit(ob.stat1[s], obstat1_a::YMoveDir, false);
    else
      SetLoBit(ob.stat1[s], obstat1_a::YMoveDir, true);
    SetLoByte(ob.tmp6[s], static_cast<uint8_t>(zspd));
  }
  if (w.chopFlg) x += w.mapXP + w.pixXB;
  ob.xpos[s] = static_cast<int16_t>(x);
  int y;
  if (w.chopFreak) {
    ob.feet[s] = static_cast<int16_t>((0xe7 * 8) + 0x80);
    y = ob.ypos[i] - 0x18 + w.mapYP - w.pixYB;
  } else {
    ob.feet[s] = static_cast<int16_t>(ob.ypos[i] - 1);
    y = ob.feet[s] - 0x18;
    if (w.chopFlg) y += w.mapYP - w.pixYB;
  }
  ob.ypos[s] = static_cast<int16_t>(y);
  SetHiByte(ob.tmp8[s], static_cast<uint8_t>(-6));
  SetLoByte(ob.tmp8[s], static_cast<uint8_t>(-12));
  ob.wid[s] = 8;
  ob.hig[s] = 8;
  ob.wido[s] = 4;
  ob.higo[s] = 4;
  ob.ram[s] = ob.ram[i];
  NmeDetEndD0(w, s);
  Get1stFrm(w, s);
}

// ---- nr25: strongman ----
// A hybrid: stand/hit/ko/dead/fall run on the ROCKMAN sprite
// tables (rok_anim, set_type a_rockman), while dive/swing/
// charge/break run on the strongman's own (str_anim). The walk
// anim for walk_to is the charge sequence.
namespace {
// str_* state codes (NMES.S:4455).
constexpr int kStrBreakc = 1, kStrSwingc = 2, kStrDivec = 3,
              kStrBlockc = 4, kStrHitc = 5, kStrKoc = 6,
              kStrDeadc = 7, kStrFallc = 8, kStrChargec = 9;
// str_throw_xyf (NMES.S dc.w table): held-player offsets per
// sequence index {x, y, frm, pad}; throw1_frm = 94.
constexpr int16_t kStrThrowXyf[6][4] = {
    {0, 0, 0, 0},       {0x38, -8, 94, 0}, {0x2c, 0x28, 94, 0},
    {0x4, 0x30, 94, 0}, {0x24, 0x24, 94, 0}, {0x20, 0, 94, 0}};

void StrStand(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetType(w, i, static_cast<int>(ActorType::Rockman));
  if (ob.frm[i] != 16)  // rok stnd frame
    RokAnim2(w, i, kAnim_str_stnd_anm);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
}
// s_str_hit / s_str_ko: shared setter tails (s_str_ko is also
// the boxer's kolo tail — box_koc == str_koc == 6).
void SStrHit(EnemyWorld& w, int i, const int16_t* anm,
             const uint8_t* del) {
  SetNmeAnim2(w, i, anm, del);
  SetLoByte(w.ob.tmp1[i], kStrHitc);
  NmeDetEndD0(w, i);
  MakeFace(w, i);
  Gc2(w);
}
void SStrKo(EnemyWorld& w, int i, const int16_t* anm,
            const uint8_t* del) {
  SetNmeAnim2(w, i, anm, del);
  SetLoByte(w.ob.tmp1[i], kStrKoc);
  SetHiByte(w.ob.tmp2[i], 0);
  NmeDetEndD0(w, i);
  MakeFace(w, i);
  Gc2(w);
}
void SetStrHitlo(EnemyWorld& w, int i) {
  SetSfx(w, kSfxLightBody);
  SStrHit(w, i, kAnim_rok_hitlo_anm, kAnimDel_rok_hitlo_del);
}
void SetStrHithi(EnemyWorld& w, int i) {
  SetSfx(w, kSfxLightHead);
  SStrHit(w, i, kAnim_rok_hithi_anm, kAnimDel_rok_hithi_del);
}
void SetStrKolo(EnemyWorld& w, int i) {
  SetSfx(w, kSfxStrongBody);
  SStrKo(w, i, kAnim_rok_kolo_anm, kAnimDel_rok_kolo_del);
}
void SetStrKohi(EnemyWorld& w, int i) {
  SetSfx(w, kSfxStrongHead);
  SStrKo(w, i, kAnim_rok_kohi_anm, kAnimDel_rok_kohi_del);
}
void SetStrFall(EnemyWorld& w, int i) {
  NmeDataFor(w, i).SetWord(nme_rec::kKfuDex, 0);
  SetLoByte(w.ob.tmp1[i], kStrFallc);
  NmeDetEndD0(w, i);
}
void SetStrDead(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_rok_dead_anm, kAnimDel_rok_dead_del);
  SetLoByte(w.ob.tmp1[i], kStrDeadc);
  NmeDetEndD0(w, i);
  Gc2(w);
  SetNmeInv(w, i);
  SetSfx(w, kSfxHitGround);
}
// str_hurt_c: only the dive is uninterruptible.
bool StrHurtC(const EnemyWorld& w, int i) {
  return LoByte(w.ob.tmp1[i]) == kStrDivec;
}
void StrHurt(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetHiBit(ob.stat[i], obstat::Ouch, false);
  const bool dead = HiBit(ob.stat[i], obstat::Dead);
  const int thr = w.bossOn ? 4 : 8;
  const bool ko = dead || StrHurtC(w, i) || HiByte(ob.tmp5[i]) >= thr;
  if (HiByte(ob.tmp4[i]) == 0) {  // head hit
    if (ko)
      SetStrKohi(w, i);
    else
      SetStrHithi(w, i);
  } else {  // body hit
    if (ko)
      SetStrKolo(w, i);
    else
      SetStrHitlo(w, i);
  }
}
void StrHit(EnemyWorld& w, int i) {
  SetType(w, i, static_cast<int>(ActorType::Rockman));
  RokAnim(w, i);
  if (!SeqDone(w, i)) return;
  SetHiBit(w.ob.stat1[i], obstat1::Hit, false);
  NmeClrClr(w, i);
}
void StrKo(EnemyWorld& w, int i) {
  SetType(w, i, static_cast<int>(ActorType::Rockman));
  RokAnim(w, i);
  // NOTE: the strongman's KO flies on kfu_kotab; the other
  // humanoids use knf_kotab. Faithful to the source.
  if (KfuParaG(w, i, kKfuKotab)) {
    SetStrFall(w, i);
    return;
  }
  KfuMove2A(w, i, 1);  // ko_xspd
}
void StrFall(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetType(w, i, static_cast<int>(ActorType::Rockman));
  if (ob.feet[i] <= ob.ypos[i]) {
    ob.ypos[i] = ob.feet[i];
    SetStrDead(w, i);
    return;
  }
  NmeRecord& rec = NmeDataFor(w, i);
  rec.SetByte(nme_rec::kKfuDel,
              static_cast<uint8_t>((rec.Byte(nme_rec::kKfuDel) + 1) & 3));
  if (rec.Byte(nme_rec::kKfuDel) == 0)
    rec.SetByte(nme_rec::kKfuDex,
                static_cast<uint8_t>(rec.Byte(nme_rec::kKfuDex) + 1));
  KfuYmove2(w, i, rec.Byte(nme_rec::kKfuDex));
  KfuMove2A(w, i, 1);
  RokAnim(w, i);
}
void StrDead(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetType(w, i, static_cast<int>(ActorType::Rockman));
  RokAnim(w, i);
  if (!SeqDone(w, i)) return;
  if (!HiBit(ob.stat[i], obstat::Dead)) {  // str_getup
    NmeClrClr(w, i);
    SetHiBit(ob.stat1[i], obstat1::Hit, false);
    NmeClr(w, i);
    return;
  }
  MakeNmeDie(w, i);
}
void StrDive(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetType(w, i, static_cast<int>(ActorType::Strongman));
  StrAnim(w, i);
  if (SeqDone(w, i)) {
    ob.ypos[i] = ob.feet[i];
    NmeClr(w, i);
    StrStand(w, i);
    return;
  }
  if (LoByte(ob.tmp7[i]) >= 2 && HiByte(ob.tmp3[i]) == 0) {
    if (KfuPara(w, i)) SetHiByte(ob.tmp3[i], 0xff);
    KfuXmove(w, i, 2);
  }
  // dbox -$18,-$40,$40,$20 / d3=$10 / ndt_16
  NmeDetBase(w, i, 0x10, -0x18, -0x40, 0x40, 0x20, -19);  // ndt_16 strongman dive
}
void StrSwing(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetType(w, i, static_cast<int>(ActorType::Strongman));
  StrAnim(w, i);
  if (SeqDone(w, i)) {
    NmeClr(w, i);
    StrStand(w, i);
    return;
  }
  if (!w.newNmeFrm) return;
  if (LoByte(ob.tmp7[i]) == 3) {
    KfuXmove(w, i, 24);
    return;
  }
  if (LoByte(ob.tmp7[i]) == 5) KfuXmoveF(w, i, 24);
}
void StrBlock(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  BlockDown(w, i);
  SetType(w, i, static_cast<int>(ActorType::Rockman));
  RokAnim(w, i);
  if (!SeqDone(w, i)) return;
  SetLoBit(ob.stat1[i], obstat1_a::Blocked, false);
  NmeClr(w, i);
  StrStand(w, i);
}
void StrCharge(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetType(w, i, static_cast<int>(ActorType::Strongman));
  StrAnim(w, i);
  const int d7 = NmeDataFor(w, i).Word(nme_rec::kKfuWspd) + 1;
  KfuXmove(w, i, d7);
  bool fin = w.nmeWbail;
  if (!fin) {
    // dbox -$10,-$48,$10,$38 / d3=0 / ndt_30
    NmeDetBase(w, i, 0, -0x10, -0x48, 0x10, 0x38, -33);  // ndt_30 strongman charge
    const int sx = ob.xpos[i] - w.mapXP;
    if (HiBit(ob.stat[i], obstat::XFlip))
      fin = sx <= 0x92;
    else
      fin = sx >= 0x80 + 0xe8 + (w.WideGameplay() ? 144 : 0);
  }
  if (!fin) return;
  SetLoBit(ob.stat1[i], obstat1_a::InvulSpe, false);
  NmeClr(w, i);
  NmeDetEndD0(w, i);
  MakeFace(w, i);
  StrStand(w, i);
}
void StrBreak(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetType(w, i, static_cast<int>(ActorType::Rockman));
  if (HiByte(ob.tmp1[i]) == 0) {
    if (KfuPara(w, i)) SetHiByte(ob.tmp1[i], 0xff);
  }
  RokAnim(w, i);
  if (SeqDone(w, i)) {
    NmeClr(w, i);
    return;
  }
  ThrowFrame(w, i, &kStrThrowXyf[0][0], 0x20, 5, kDmgStrBreak,
             false, true);
}
void SetStrBreak(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!GrabRange(w, i) || GrabSideok(w)) {
    GrabClr(w, i);
    StrStand(w, i);
    return;
  }
  SetSfx(w, kSfxStgBreak);
  ob.tmp2[i] = 0;
  SetHiByte(ob.tmp1[i], 0);
  w.throwFlg = 0xff;
  ClrMode1(w);  // jsr clr_mode1 (GAME.S player state)
  SetNmeAnim2(w, i, kAnim_str_brek_anm, kAnimDel_str_brek_del);
  SetLoByte(ob.tmp1[i], kStrBreakc);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
  EqualFeet(w, i);
  StrBreak(w, i);
}
void SetStrSwing(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_str_swng_anm, kAnimDel_str_swng_del);
  SetLoByte(w.ob.tmp1[i], kStrSwingc);
  MakeFace(w, i);
  DeclareType(w, i);
  NmeDetEndD0(w, i);
  SetSfx(w, kSfxStgSwing);
  StrSwing(w, i);
}
void SetStrDive(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  ob.tmp2[i] = 0;
  SetHiByte(ob.tmp3[i], 0);
  SetNmeAnim2(w, i, kAnim_str_dive_anm, kAnimDel_str_dive_del);
  SetLoByte(ob.tmp1[i], kStrDivec);
  MakeFace(w, i);
  DeclareType(w, i);
  NmeDetEndD0(w, i);
  SetSfx(w, kSfxStgDive);
  StrDive(w, i);
}
void SetStrCharge(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetLoBit(ob.stat1[i], obstat1_a::InvulSpe, true);
  SetNmeAnim2(w, i, kAnim_str_chrg2_anm, kAnimDel_str_chrg2_del);
  SetLoByte(ob.tmp1[i], kStrChargec);
  MakeFace(w, i);
  DeclareType(w, i);
  NmeDetEndD0(w, i);
  SetHiByte(ob.tmp3[i], 0x40);
  SetSfx(w, kSfxStgChrg);
  StrCharge(w, i);
}
void SetStrBlock(EnemyWorld& w, int i) {
  SetLoBit(w.ob.stat1[i], obstat1_a::Blocked, true);
  SetNmeAnim2(w, i, kAnim_str_blok_anm, kAnimDel_str_blok_del);
  SetLoByte(w.ob.tmp1[i], kStrBlockc);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
  SetSfx(w, kSfxStgBlok);
}
// s_str_ai: the shared driver (delay / chk_joy / walk /
// control), with the strongman's post-walk declare_type.
void SStrAi(EnemyWorld& w, int i) {
  if (w.onLaddFlg) {
    StrStand(w, i);
    return;
  }
  NmeRecord& rec = NmeDataFor(w, i);
  bool joyPath = false;
  if (rec.Byte(nme_rec::kDelay) != 0) {
    rec.SetByte(nme_rec::kDelay,
                static_cast<uint8_t>(rec.Byte(nme_rec::kDelay) - 1));
    if (rec.Byte(nme_rec::kDelay) != 0) return;
    joyPath = true;
  } else if (rec.Byte(nme_rec::kChkJoy) != 0) {
    joyPath = true;
  }
  if (joyPath) {
    AiJoytable(w, i);
    if (w.nmeJoy == -1) return;
    if (w.nmeJoy == 0) {
      NmeClrBit(rec);
      if (!NmeAiControl(w, i, rec.aiTable)) {
        StrStand(w, i);
        return;
      }
    }
  } else if (rec.Byte(nme_rec::kWflg) == 0) {
    if (!NmeAiControl(w, i, rec.aiTable)) {
      StrStand(w, i);
      return;
    }
  } else {
    rec.SetByte(nme_rec::kAttking, 0xff);
    w.aiTableVec = rec.aiTable;
    w.aiWalkAnm = kAnim_str_chrg_anm;
    w.aiWalkDel = kAnimDel_str_chrg_del;
    w.aiAnmRout = &StrAnim;
    // The strongman alone re-declares its type after a
    // completed walk (bsr declare_type on the fall-through).
    if (!WalkTo(w, i)) {
      DeclareType(w, i);
      return;
    }
  }
  if (w.nmeJoy == -1 || w.nmeJoy == 0) {
    StrStand(w, i);
    return;
  }
  rec.SetByte(nme_rec::kAttking, 0xff);
  if ((w.nmeJoy >> kJoyButA) & 1) {
    SetStrBreak(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyButB) & 1) {
    SetStrSwing(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyButC) & 1) {
    SetStrDive(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyUp) & 1) {
    SetStrBlock(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyLeft) & 1) {
    SetStrCharge(w, i);
    return;
  }
  StrStand(w, i);
}
// nr25a: everything after the init block (shared with nr47).
void Nr25Main(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (HiBit(ob.stat[i], obstat::Ouch)) {
    StrHurt(w, i);
    return;
  }
  switch (LoByte(ob.tmp1[i])) {
    case kStrBreakc: StrBreak(w, i); return;
    case kStrSwingc: StrSwing(w, i); return;
    case kStrDivec: StrDive(w, i); return;
    case kStrBlockc: StrBlock(w, i); return;
    case kStrHitc: StrHit(w, i); return;
    case kStrKoc: StrKo(w, i); return;
    case kStrDeadc: StrDead(w, i); return;
    case kStrFallc: StrFall(w, i); return;
    case kStrChargec: StrCharge(w, i); return;
    default: SStrAi(w, i); return;
  }
}
void StrInit(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetHiBit(ob.stat[i], obstat::Set, true);
  SetShadow(w, i);
  ob.tmp2[i] = 0;
  ob.tmp3[i] = 0;
  SetLoByte(ob.tmp7[i], 0xff);
  SetHiByte(ob.tmp7[i], 0);
  NmeRecord& rec = NmeDataFor(w, i);
  rec.SetWord(nme_rec::kKfuWspd, 2);  // walk speed
  ob.wid[i] = 0x20;
  ob.hig[i] = 0x48;
  ob.wido[i] = 8;
  ob.higo[i] = 4;
  GetAiTableEntries(w, i, kAiCont_AI_CONTSTRNGMAN);
  SetType(w, i, static_cast<int>(ActorType::Rockman));
  RokAnim2(w, i, kAnim_str_stnd_anm);
}
}  // namespace

// nr25: strongman.
void Nr25Strongman(EnemyWorld& w, int i) {
  if (!HiBit(w.ob.stat[i], obstat::Set)) {
    StrInit(w, i);
    return;
  }
  Nr25Main(w, i);
}

// ---- nr26: boxer ----
// The punch is a four-stage combo: tmp1's high byte counts
// 0..3 and indexes the pnch_anm table; the combo only chains
// while the player keeps getting hit (plr_been_hit).
namespace {
// box_* state codes (NMES.S:5013).
constexpr int kBoxHeadbc = 1, kBoxPunchc = 2, kBoxComboc = 3,
              kBoxBlockc = 4, kBoxHitc = 5, kBoxKoc = 6,
              kBoxDeadc = 7;
// box_headb_xyf (NMES.S dc.w table); throw1_frm = 94.
constexpr int16_t kBoxHeadbXyf[3][4] = {
    {0x20, 8, 94, 0}, {0x20, 4, 94, 0}, {0x1a, 4, 94, 0}};
// pnch_anm / pnch_del (NMES.S dc.l tables).
const int16_t* const kBoxPnchAnm[4] = {
    kAnim_box_pnch1_anm, kAnim_box_pnch2_anm, kAnim_box_pnch3_anm,
    kAnim_box_pnch4_anm};
const uint8_t* const kBoxPnchDel[4] = {
    kAnimDel_box_pnch1_del, kAnimDel_box_pnch2_del,
    kAnimDel_box_pnch3_del, kAnimDel_box_pnch4_del};
constexpr int kBoxPnchSfx[4] = {kSfxBoxPunch1, kSfxBoxPunch2,
                                kSfxBoxPunch3, kSfxBoxPunch4};

void BoxStand(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (ob.frm[i] != 0) BoxAnim2(w, i, kAnim_box_stnd_anm);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
}
// s_box1: the shared tail (anim2 + face + detend).
void SBox1(EnemyWorld& w, int i, const int16_t* anm,
           const uint8_t* del) {
  SetNmeAnim2(w, i, anm, del);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
}
void SBoxHit(EnemyWorld& w, int i, const int16_t* anm,
             const uint8_t* del) {
  SetNmeAnim2(w, i, anm, del);
  SetLoByte(w.ob.tmp1[i], kBoxHitc);
  NmeDetEndD0(w, i);
  MakeFace(w, i);
  Gc2(w);
}
void SetBoxHitlo(EnemyWorld& w, int i) {
  SetSfx(w, kSfxLightBody);
  SBoxHit(w, i, kAnim_box_hitlo_anm, kAnimDel_box_hitlo_del);
}
void SetBoxHithi(EnemyWorld& w, int i) {
  SetSfx(w, kSfxLightHead);
  SBoxHit(w, i, kAnim_box_hithi_anm, kAnimDel_box_hithi_del);
}
void SetBoxKolo(EnemyWorld& w, int i) {
  SetSfx(w, kSfxStrongBody);
  // The source branches into the STRONGMAN's ko tail here
  // (bra s_str_ko) — state 6 is box_koc too, so it lines up.
  SStrKo(w, i, kAnim_box_kolo_anm, kAnimDel_box_kolo_del);
}
void SetBoxKohi(EnemyWorld& w, int i) {
  SetSfx(w, kSfxStrongHead);
  // s_box_ko + s_box1: the anim2 runs TWICE (the tail reloads
  // it), unlike kolo's single pass through s_str_ko.
  SetNmeAnim2(w, i, kAnim_box_kohi_anm, kAnimDel_box_kohi_del);
  SetLoByte(w.ob.tmp1[i], kBoxKoc);
  SetHiByte(w.ob.tmp2[i], 0);
  Gc2(w);
  SBox1(w, i, kAnim_box_kohi_anm, kAnimDel_box_kohi_del);
}
void SetBoxDead(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_box_dead_anm, kAnimDel_box_dead_del);
  SetLoByte(w.ob.tmp1[i], kBoxDeadc);
  NmeDetEndD0(w, i);
  Gc2(w);
  SetNmeInv(w, i);
  SetSfx(w, kSfxHitGround);
}
void BoxHurt(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetHiBit(ob.stat[i], obstat::Ouch, false);
  const bool dead = HiBit(ob.stat[i], obstat::Dead);
  const int thr = w.bossOn ? 4 : 8;
  const bool ko = dead || HiByte(ob.tmp5[i]) >= thr;
  if (HiByte(ob.tmp4[i]) == 0) {  // head hit
    if (ko)
      SetBoxKohi(w, i);
    else
      SetBoxHithi(w, i);
  } else {  // body hit
    if (ko)
      SetBoxKolo(w, i);
    else
      SetBoxHitlo(w, i);
  }
}
void BoxHit(EnemyWorld& w, int i) {
  BoxAnim(w, i);
  if (!SeqDone(w, i)) return;
  SetHiBit(w.ob.stat1[i], obstat1::Hit, false);
  NmeClrClr(w, i);
}
void BoxKo(EnemyWorld& w, int i) {
  BoxAnim(w, i);
  if (KfuParaG(w, i, kKnfKotab)) {
    SetBoxDead(w, i);
    return;
  }
  KfuMove2A(w, i, 1);  // ko_xspd
}
void BoxDead(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  BoxAnim(w, i);
  if (!SeqDone(w, i)) return;
  if (!HiBit(ob.stat[i], obstat::Dead)) {  // box_getup
    NmeClrClr(w, i);
    SetHiBit(ob.stat1[i], obstat1::Hit, false);
    NmeClr(w, i);
    return;
  }
  MakeNmeDie(w, i);
}
void BoxHeadbutt(EnemyWorld& w, int i) {
  BoxAnim(w, i);
  if (SeqDone(w, i)) {
    NmeClr(w, i);
    return;
  }
  ThrowFrame(w, i, &kBoxHeadbXyf[0][0], 0x20, 2, kDmgBoxHeadb,
             false, false);
}
void SetBoxHeadb(EnemyWorld& w, int i) {
  if (!GrabRange(w, i)) {
    GrabClr(w, i);
    BoxStand(w, i);
    return;
  }
  SetSfx(w, kSfxHeadbutt);
  SetLoByte(w.ob.tmp1[i], kBoxHeadbc);
  w.throwFlg = 0xff;
  SetNmeAnim2(w, i, kAnim_box_headb_anm, kAnimDel_box_headb_del);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
  EqualFeet(w, i);
  SetSfx(w, kSfxBoxHeadb);
  BoxHeadbutt(w, i);
}
void SetBoxPunch(EnemyWorld& w, int i) {
  const int ph = HiByte(w.ob.tmp1[i]);  // combo stage 0..3
  SetSfx(w, kBoxPnchSfx[ph]);
  SetLoByte(w.ob.tmp1[i], kBoxPunchc);
  w.plrBeenHit = 0;
  SBox1(w, i, kBoxPnchAnm[ph], kBoxPnchDel[ph]);
}
void BoxPunchFin(EnemyWorld& w, int i) {
  BoxAnim2(w, i, kAnim_box_stnd_anm);
  NmeDetEndD0(w, i);
  w.ob.tmp1[i] = 0;
  NmeCcc(w, i);
}
void BoxPunch(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (HiBit(ob.stat[w.plr], obstat::Ouch)) w.plrBeenHit = 0xff;
  BoxAnim(w, i);
  if (SeqDone(w, i)) {
    if (w.plrBeenHit == 0) {
      BoxPunchFin(w, i);
      return;
    }
    w.plrBeenHit = 0;
    SetHiByte(ob.tmp1[i],
              static_cast<uint8_t>(HiByte(ob.tmp1[i]) + 1));
    if (HiByte(ob.tmp1[i]) == 4) {
      BoxPunchFin(w, i);
      return;
    }
    SetBoxPunch(w, i);
    return;
  }
  if (!w.newNmeFrm) return;
  if (HiByte(ob.tmp1[i]) != 3) return;
  if (LoByte(ob.tmp7[i]) == 3) {
    KfuXmove(w, i, 24 - 6);
    return;
  }
  if (LoByte(ob.tmp7[i]) == 5) KfuXmoveF(w, i, 24 - 6);
}
void SetBoxCombo(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], kBoxComboc);
  SetSfx(w, kSfxBoxCombo);
  SBox1(w, i, kAnim_box_cmbo_anm, kAnimDel_box_cmbo_del);
}
void BoxCombo(EnemyWorld& w, int i) {
  BoxAnim(w, i);
  if (SeqDone(w, i)) {
    NmeClr(w, i);
    return;
  }
  if (!w.newNmeFrm) return;
  KfuXmove(w, i, LoByte(w.ob.tmp7[i]) == 3 ? 8 : 1);
}
void SetBoxBlock(EnemyWorld& w, int i) {
  SetLoBit(w.ob.stat1[i], obstat1_a::Blocked, true);
  SetLoByte(w.ob.tmp1[i], kBoxBlockc);
  SetSfx(w, kSfxBoxBlok);
  SBox1(w, i, kAnim_box_blok_anm, kAnimDel_box_blok_del);
}
void BoxBlock(EnemyWorld& w, int i) {
  BlockDown(w, i);
  BoxAnim(w, i);
  if (!SeqDone(w, i)) return;
  SetLoBit(w.ob.stat1[i], obstat1_a::Blocked, false);
  NmeClr(w, i);
}
// s_box_ai: the shared driver.
void SBoxAi(EnemyWorld& w, int i) {
  if (w.onLaddFlg) {
    BoxStand(w, i);
    return;
  }
  NmeRecord& rec = NmeDataFor(w, i);
  bool joyPath = false;
  if (rec.Byte(nme_rec::kDelay) != 0) {
    rec.SetByte(nme_rec::kDelay,
                static_cast<uint8_t>(rec.Byte(nme_rec::kDelay) - 1));
    if (rec.Byte(nme_rec::kDelay) != 0) return;
    joyPath = true;
  } else if (rec.Byte(nme_rec::kChkJoy) != 0) {
    joyPath = true;
  }
  if (joyPath) {
    AiJoytable(w, i);
    if (w.nmeJoy == -1) return;
    if (w.nmeJoy == 0) {
      NmeClrBit(rec);
      if (!NmeAiControl(w, i, rec.aiTable)) {
        BoxStand(w, i);
        return;
      }
    }
  } else if (rec.Byte(nme_rec::kWflg) == 0) {
    if (!NmeAiControl(w, i, rec.aiTable)) {
      BoxStand(w, i);
      return;
    }
  } else {
    rec.SetByte(nme_rec::kAttking, 0xff);
    w.aiTableVec = rec.aiTable;
    w.aiWalkAnm = kAnim_box_walk_anm;
    w.aiWalkDel = kAnimDel_box_walk_del;
    w.aiAnmRout = &BoxAnim;
    if (!WalkTo(w, i)) return;
  }
  if (w.nmeJoy == -1 || w.nmeJoy == 0) {
    BoxStand(w, i);
    return;
  }
  rec.SetByte(nme_rec::kAttking, 0xff);
  if ((w.nmeJoy >> kJoyButA) & 1) {
    SetBoxHeadb(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyButB) & 1) {
    SetBoxPunch(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyButC) & 1) {
    SetBoxCombo(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyUp) & 1) {
    SetBoxBlock(w, i);
    return;
  }
  BoxStand(w, i);
}
// nr26a: everything after the init block (shared with nr49).
void Nr26Main(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (HiBit(ob.stat[i], obstat::Ouch)) {
    BoxHurt(w, i);
    return;
  }
  switch (LoByte(ob.tmp1[i])) {
    case kBoxHeadbc: BoxHeadbutt(w, i); return;
    case kBoxPunchc: BoxPunch(w, i); return;
    case kBoxComboc: BoxCombo(w, i); return;
    case kBoxBlockc: BoxBlock(w, i); return;
    case kBoxHitc: BoxHit(w, i); return;
    case kBoxKoc: BoxKo(w, i); return;
    case kBoxDeadc: BoxDead(w, i); return;
    default: SBoxAi(w, i); return;
  }
}
void BoxInit(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetHiBit(ob.stat[i], obstat::Set, true);
  SetShadow(w, i);
  ob.tmp2[i] = 0;
  ob.tmp3[i] = 0;
  SetLoByte(ob.tmp7[i], 0xff);
  SetHiByte(ob.tmp7[i], 0);
  NmeRecord& rec = NmeDataFor(w, i);
  rec.SetWord(nme_rec::kKfuWspd, 1);  // walk speed
  ob.wid[i] = 0x18;
  ob.hig[i] = 0x48;
  ob.wido[i] = 8;
  ob.higo[i] = 4;
  GetAiTableEntries(w, i, kAiCont_AI_CONTBOXER);
  BoxAnim2(w, i, kAnim_box_stnd_anm);
}
}  // namespace

// nr26: boxer.
void Nr26Boxer(EnemyWorld& w, int i) {
  DeclareType(w, i);
  if (!HiBit(w.ob.stat[i], obstat::Set)) {
    BoxInit(w, i);
    return;
  }
  Nr26Main(w, i);
}

// ---- nr27: judo man ----
// Two grab/throw moves (overhead throw, spin throw) plus a
// block. Its hurt path has no boss_on threshold switch — the
// KO count is always 8 — and no hurt_c airborne check.
namespace {
// jud_* state codes (NMES.S:5428).
constexpr int kJudOverc = 1, kJudSpinc = 2, kJudBlockc = 3,
              kJudHitc = 4, kJudKoc = 5, kJudDeadc = 6;
// jud_over_xyf (NMES.S dc.w table); throw1_frm = 94,
// throw3_frm = 96.
constexpr int16_t kJudOverXyf[5][4] = {
    {0, 0, 0, 0},          {0x36, 4, 94, 0}, {0x18, 0x10, 94, 0},
    {0xd, 0x14, 94, 0},    {0x30, 0, 96, 0}};
// jud_spin_xyf; wham_frm = 43, throw2_frm = 95.
constexpr int16_t kJudSpinXyf[10][4] = {
    {0, 0, 0, 0},       {0x2c, 0xa, 94, 0}, {0x1a, 0, 45, 0},
    {0x2c, 0xa, 94, 0}, {0x1a, 0, 45, 0},   {0x2c, 0xa, 94, 0},
    {0x1a, 0, 45, 0},   {0x2a, 0xc, 94, 0}, {0x10, 0x18, 94, 0},
    {-0x18, 12, 95, 0}};

void JudStand(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (ob.frm[i] != 4) JudAnim2(w, i, kAnim_jud_stnd_anm);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
}
// s_jud1: the shared tail (anim2 + face + detend).
void SJud1(EnemyWorld& w, int i, const int16_t* anm,
           const uint8_t* del) {
  SetNmeAnim2(w, i, anm, del);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
}
// s_jud_hit: shared with TRAVERS' hitlo (see SetTraHitlo) —
// it writes the literal state code 4 (jud_hitc), which for
// travers dispatches tra_kickc. Preserved deliberately.
void SJudHit(EnemyWorld& w, int i, const int16_t* anm,
             const uint8_t* del) {
  SetNmeAnim2(w, i, anm, del);
  SetLoByte(w.ob.tmp1[i], kJudHitc);
  NmeDetEndD0(w, i);
  MakeFace(w, i);
  Gc2(w);
}
void SetJudHitlo(EnemyWorld& w, int i) {
  SetSfx(w, kSfxLightBody);
  SJudHit(w, i, kAnim_jud_hitlo_anm, kAnimDel_jud_hitlo_del);
}
void SetJudHithi(EnemyWorld& w, int i) {
  SetSfx(w, kSfxLightHead);
  SJudHit(w, i, kAnim_jud_hithi_anm, kAnimDel_jud_hithi_del);
}
// s_jud_ko + s_jud1: the anim2 runs twice, as in the source.
void SJudKo(EnemyWorld& w, int i, const int16_t* anm,
            const uint8_t* del, int state) {
  SetNmeAnim2(w, i, anm, del);
  SetLoByte(w.ob.tmp1[i], static_cast<uint8_t>(state));
  SetHiByte(w.ob.tmp2[i], 0);
  Gc2(w);
  SJud1(w, i, anm, del);
}
void SetJudKolo(EnemyWorld& w, int i) {
  SetSfx(w, kSfxStrongBody);
  SJudKo(w, i, kAnim_jud_kolo_anm, kAnimDel_jud_kolo_del, kJudKoc);
}
void SetJudKohi(EnemyWorld& w, int i) {
  SetSfx(w, kSfxStrongHead);
  SJudKo(w, i, kAnim_jud_kohi_anm, kAnimDel_jud_kohi_del, kJudKoc);
}
void SetJudDead(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_jud_dead_anm, kAnimDel_jud_dead_del);
  SetLoByte(w.ob.tmp1[i], kJudDeadc);
  NmeDetEndD0(w, i);
  Gc2(w);
  SetNmeInv(w, i);
  SetSfx(w, kSfxHitGround);
}
void JudHurt(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetHiBit(ob.stat[i], obstat::Ouch, false);
  const bool dead = HiBit(ob.stat[i], obstat::Dead);
  const bool ko = dead || HiByte(ob.tmp5[i]) >= 8;  // no boss_on
  if (HiByte(ob.tmp4[i]) == 0) {                    // head hit
    if (ko)
      SetJudKohi(w, i);
    else
      SetJudHithi(w, i);
  } else {  // body hit
    if (ko)
      SetJudKolo(w, i);
    else
      SetJudHitlo(w, i);
  }
}
void JudHit(EnemyWorld& w, int i) {
  JudAnim(w, i);
  if (!SeqDone(w, i)) return;
  SetHiBit(w.ob.stat1[i], obstat1::Hit, false);
  NmeClrClr(w, i);
}
void JudKo(EnemyWorld& w, int i) {
  JudAnim(w, i);
  if (KfuParaG(w, i, kKnfKotab)) {
    SetJudDead(w, i);
    return;
  }
  KfuMove2A(w, i, 1);  // ko_xspd
}
void JudDead(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  JudAnim(w, i);
  if (!SeqDone(w, i)) return;
  if (!HiBit(ob.stat[i], obstat::Dead)) {  // jud_getup
    NmeClrClr(w, i);
    SetHiBit(ob.stat1[i], obstat1::Hit, false);
    NmeClr(w, i);
    return;
  }
  MakeNmeDie(w, i);
}
void JudOver(EnemyWorld& w, int i) {
  JudAnim(w, i);
  if (SeqDone(w, i)) {
    NmeClr(w, i);
    return;
  }
  ThrowFrame(w, i, &kJudOverXyf[0][0], 0x28, 4, kDmgJudOver, false,
             false);
}
void SetJudOver(EnemyWorld& w, int i) {
  if (!GrabRange(w, i)) {
    GrabClr(w, i);
    JudStand(w, i);
    return;
  }
  SetSfx(w, kSfxOverhead);
  SetLoByte(w.ob.tmp1[i], kJudOverc);
  w.throwFlg = 0xff;
  SetNmeAnim2(w, i, kAnim_jud_over_anm, kAnimDel_jud_over_del);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
  EqualFeet(w, i);
  JudOver(w, i);
}
void JudSpin(EnemyWorld& w, int i) {
  JudAnim(w, i);
  if (SeqDone(w, i)) {
    NmeClr(w, i);
    return;
  }
  // jud_spin's held-position tail has no facing base offset,
  // and its throw frame sets the player's XHit inverted.
  ThrowFrame(w, i, &kJudSpinXyf[0][0], 0, 9, kDmgJudSpin, true,
             false);
}
void SetJudSpin(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!GrabRange(w, i) || GrabSideok(w)) {
    GrabClr(w, i);
    JudStand(w, i);
    return;
  }
  SetSfx(w, kSfxSpinThrow);
  SetLoByte(ob.tmp1[i], kJudSpinc);
  w.throwFlg = 0xff;
  SetNmeAnim2(w, i, kAnim_jud_spin_anm, kAnimDel_jud_spin_del);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
  EqualFeet(w, i);
  // The spin starts by flipping the player to face the judo
  // man's facing (plr flip := NOT nme flip).
  SetHiBit(ob.stat[w.plr], obstat::XFlip,
           !HiBit(ob.stat[i], obstat::XFlip));
  JudSpin(w, i);
}
void SetJudBlock(EnemyWorld& w, int i) {
  SetLoBit(w.ob.stat1[i], obstat1_a::Blocked, true);
  SetLoByte(w.ob.tmp1[i], kJudBlockc);
  SetSfx(w, kSfxJudBlok);
  SJud1(w, i, kAnim_jud_blok_anm, kAnimDel_jud_blok_del);
}
void JudBlock(EnemyWorld& w, int i) {
  BlockDown(w, i);
  JudAnim(w, i);
  if (!SeqDone(w, i)) return;
  SetLoBit(w.ob.stat1[i], obstat1_a::Blocked, false);
  NmeClr(w, i);
}
// s_jud_ai: the shared driver.
void SJudAi(EnemyWorld& w, int i) {
  if (w.onLaddFlg) {
    JudStand(w, i);
    return;
  }
  NmeRecord& rec = NmeDataFor(w, i);
  bool joyPath = false;
  if (rec.Byte(nme_rec::kDelay) != 0) {
    rec.SetByte(nme_rec::kDelay,
                static_cast<uint8_t>(rec.Byte(nme_rec::kDelay) - 1));
    if (rec.Byte(nme_rec::kDelay) != 0) return;
    joyPath = true;
  } else if (rec.Byte(nme_rec::kChkJoy) != 0) {
    joyPath = true;
  }
  if (joyPath) {
    AiJoytable(w, i);
    if (w.nmeJoy == -1) return;
    if (w.nmeJoy == 0) {
      NmeClrBit(rec);
      if (!NmeAiControl(w, i, rec.aiTable)) {
        JudStand(w, i);
        return;
      }
    }
  } else if (rec.Byte(nme_rec::kWflg) == 0) {
    if (!NmeAiControl(w, i, rec.aiTable)) {
      JudStand(w, i);
      return;
    }
  } else {
    rec.SetByte(nme_rec::kAttking, 0xff);
    w.aiTableVec = rec.aiTable;
    w.aiWalkAnm = kAnim_jud_walk_anm;
    w.aiWalkDel = kAnimDel_jud_walk_del;
    w.aiAnmRout = &JudAnim;
    if (!WalkTo(w, i)) return;
  }
  if (w.nmeJoy == -1 || w.nmeJoy == 0) {
    JudStand(w, i);
    return;
  }
  rec.SetByte(nme_rec::kAttking, 0xff);
  if ((w.nmeJoy >> kJoyButA) & 1) {
    SetJudOver(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyButB) & 1) {
    SetJudSpin(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyButC) & 1) {
    SetJudBlock(w, i);
    return;
  }
  JudStand(w, i);
}
}  // namespace

// nr27: judo man.
void Nr27Judoman(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  DeclareType(w, i);
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetShadow(w, i);
    ob.tmp2[i] = 0;
    ob.tmp3[i] = 0;
    SetLoByte(ob.tmp7[i], 0xff);
    SetHiByte(ob.tmp7[i], 0);
    NmeRecord& rec = NmeDataFor(w, i);
    rec.SetWord(nme_rec::kKfuWspd, 1);  // walk speed
    ob.wid[i] = 0x14;
    ob.hig[i] = 0x34;
    ob.wido[i] = 8;
    ob.higo[i] = 4;
    GetAiTableEntries(w, i, kAiCont_AI_CONTJUDOMAN);
    JudAnim2(w, i, kAnim_jud_stnd_anm);
    return;
  }
  if (HiBit(ob.stat[i], obstat::Ouch)) {
    JudHurt(w, i);
    return;
  }
  switch (LoByte(ob.tmp1[i])) {
    case kJudOverc: JudOver(w, i); return;
    case kJudSpinc: JudSpin(w, i); return;
    case kJudBlockc: JudBlock(w, i); return;
    case kJudHitc: JudHit(w, i); return;
    case kJudKoc: JudKo(w, i); return;
    case kJudDeadc: JudDead(w, i); return;
    default: SJudAi(w, i); return;
  }
}

// ---- nr28: qualen (boss) ----
// The first true boss: init latches boss_on, the panel count
// and the phase globals. It never walks — its AI driver clears
// wflg and goes straight to nme_ai_control — and it has no
// getup: a KO starts the death fall (qua_fall) that ends the
// level. Its hit reaction has two strengths per zone (the
// "2" anims are heavy hits that still don't KO), and its KO
// setters are silent (no sfx, no gc2 anywhere in this block).
namespace {
// qua_* state codes (NMES.S:5848).
constexpr int kQuaSlashc = 1, kQuaForwrdc = 2, kQuaBakwrdc = 3,
              kQuaJumpc = 4, kQuaHitc = 5, kQuaKoc = 6;
// qua_jumptab (NMES.S dc.b table, local to qua_jump; -128 is
// the kfu_para_g end marker).
constexpr int8_t kQuaJumptab[37] = {
    -6, -6, -4, -4, -4, -4, -4, -3, -3, -2, -2, -2, -1, -1, -1,
    -1, 0,  0,  0,  0,  1,  1,  1,  1,  2,  2,  2,  3,  3,  4,
    4,  4,  4,  4,  6,  6,  -128};

void QuaStand(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  // The .stand path runs nme_clr every frame before posing.
  NmeClr(w, i);
  if (ob.frm[i] != 0) QuaAnim2(w, i, kAnim_qua_stnd_anm);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
}
// s_qua1: the shared tail (anim2 + face + detend).
void SQua1(EnemyWorld& w, int i, const int16_t* anm,
           const uint8_t* del) {
  SetNmeAnim2(w, i, anm, del);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
}
void SQuaHit(EnemyWorld& w, int i, const int16_t* anm,
             const uint8_t* del) {
  SetNmeAnim2(w, i, anm, del);
  SetLoByte(w.ob.tmp1[i], kQuaHitc);
  NmeDetEndD0(w, i);
  MakeFace(w, i);
}
void SetQuaHitlo1(EnemyWorld& w, int i) {
  SetSfx(w, kSfxLightBody);
  SQuaHit(w, i, kAnim_qua_hitl1_anm, kAnimDel_qua_hitl1_del);
}
void SetQuaHitlo2(EnemyWorld& w, int i) {
  SetSfx(w, kSfxStrongBody);
  SQuaHit(w, i, kAnim_qua_hitl2_anm, kAnimDel_qua_hitl2_del);
}
void SetQuaHithi1(EnemyWorld& w, int i) {
  SetSfx(w, kSfxLightHead);
  SQuaHit(w, i, kAnim_qua_hith1_anm, kAnimDel_qua_hith1_del);
}
void SetQuaHithi2(EnemyWorld& w, int i) {
  SetSfx(w, kSfxStrongHead);
  SQuaHit(w, i, kAnim_qua_hith2_anm, kAnimDel_qua_hith2_del);
}
// s_qua_ko + s_qua1: the anim2 runs twice, as in the source.
void SQuaKo(EnemyWorld& w, int i, const int16_t* anm,
            const uint8_t* del) {
  SetNmeAnim2(w, i, anm, del);
  SetLoByte(w.ob.tmp1[i], kQuaKoc);
  SetHiByte(w.ob.tmp2[i], 0);
  SQua1(w, i, anm, del);
}
void SetQuaKolo(EnemyWorld& w, int i) {
  SQuaKo(w, i, kAnim_qua_kolo_anm, kAnimDel_qua_kolo_del);
}
void SetQuaKohi(EnemyWorld& w, int i) {
  SQuaKo(w, i, kAnim_qua_kohi_anm, kAnimDel_qua_kohi_del);
}
void QuaHurt(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetHiBit(ob.stat[i], obstat::Ouch, false);
  const bool dead = HiBit(ob.stat[i], obstat::Dead);
  const int thr = w.bossOn ? 4 : 8;
  const bool heavy = HiByte(ob.tmp5[i]) >= thr;
  if (HiByte(ob.tmp4[i]) == 0) {  // head hit
    if (dead)
      SetQuaKohi(w, i);
    else if (heavy)
      SetQuaHithi2(w, i);
    else
      SetQuaHithi1(w, i);
  } else {  // body hit
    if (dead)
      SetQuaKolo(w, i);
    else if (heavy)
      SetQuaHitlo2(w, i);
    else
      SetQuaHitlo1(w, i);
  }
}
void SetQuaSlash(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], kQuaSlashc);
  SetSfx(w, kSfxQuaSlash);
  SQua1(w, i, kAnim_qua_slsh_anm, kAnimDel_qua_slsh_del);
}
void SetQuaForwrd(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], kQuaForwrdc);
  SetSfx(w, kSfxQuaFrwrd);
  SQua1(w, i, kAnim_qua_stab_anm, kAnimDel_qua_stab_del);
}
void SetQuaBakwrd(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], kQuaBakwrdc);
  SetSfx(w, kSfxQuaBkwrd);
  SQua1(w, i, kAnim_qua_stab_anm, kAnimDel_qua_stab_del);
}
void SetQuaJump(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  ob.tmp2[i] = 0;
  SetHiByte(ob.tmp1[i], 0);
  SetLoByte(ob.tmp1[i], kQuaJumpc);
  w.quaSlshFlg = 0;
  SetSfx(w, kSfxQuaJump);
  SQua1(w, i, kAnim_qua_jump_anm, kAnimDel_qua_jump_del);
}
void QuaHit(EnemyWorld& w, int i) {
  QuaAnim(w, i);
  if (!SeqDone(w, i)) return;
  SetHiBit(w.ob.stat1[i], obstat1::Hit, false);
  NmeClr(w, i);  // NOTE: nme_clr, not nme_clrclr
}
// qua_fall: the death plunge. The dex/del counters live in
// tmp3's low/high bytes here (the reverse of the kfu record
// packing) — faithful to the source.
void QuaFall(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (ob.ypos[i] >= 0x1e0) {
    BossClr(w);
    ChangeLev(w);
    return;
  }
  SetHiByte(ob.tmp3[i],
            static_cast<uint8_t>((HiByte(ob.tmp3[i]) + 1) & 3));
  if (HiByte(ob.tmp3[i]) == 0)
    SetLoByte(ob.tmp3[i],
              static_cast<uint8_t>(LoByte(ob.tmp3[i]) + 1));
  KfuYmove2(w, i, LoByte(ob.tmp3[i]));
}
void QuaKo(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  KfuMove2A(w, i, 1);  // ko_xspd
  if (w.qualenDead != 0) {
    QuaFall(w, i);
    return;
  }
  QuaAnim(w, i);
  if (KfuParaG(w, i, kKnfKotab)) {
    w.qualenDead = 0xff;
    SetHiByte(ob.tmp3[i], 0);
    SetLoByte(ob.tmp3[i], 4);
    SetLoBit(ob.stat[i], obstat_a::Shadow, false);
    QuaFall(w, i);
  }
}
void QuaJump(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  QuaAnim(w, i);
  if (SeqDone(w, i)) {
    NmeClr(w, i);
    return;
  }
  if (LoByte(ob.tmp7[i]) < 4) return;
  if (HiByte(ob.tmp1[i]) != 0) return;
  SetHiBit(ob.stat1[i], obstat1::Invul, true);
  if (KfuParaG(w, i, kQuaJumptab)) {
    SetHiBit(ob.stat1[i], obstat1::Invul, false);
    SetHiByte(ob.tmp1[i], 0xff);
  }
  KfuXmove(w, i, 3);
  if (LoByte(ob.tmp7[i]) == 5) {
    if (w.quaSlshFlg == 0) {
      w.quaSlshFlg = 0xff;
      SetSfx(w, kSfxQuaJumps);
    }
    // dbox 0,-$60,$26,$38 / d3=$26 / ndt_23
    NmeDetBase(w, i, 0x26, 0, -0x60, 0x26, 0x38, -26);  // ndt_23 qualen jump slash
  } else {
    NmeDetEndD0(w, i);
  }
}
void QuaSlash(EnemyWorld& w, int i) {
  QuaAnim(w, i);
  if (w.newNmeFrm && LoByte(w.ob.tmp7[i]) == 6)
    SetSfx(w, kSfxQuaSlash1);
  if (SeqDone(w, i)) NmeClr(w, i);
}
void QuaForwrd(EnemyWorld& w, int i) {
  QuaAnim(w, i);
  if (SeqDone(w, i)) {
    NmeClr(w, i);
    return;
  }
  if (!w.newNmeFrm) return;
  if (LoByte(w.ob.tmp7[i]) != 2) return;
  QuaXmove(w, i, 0xa);
}
void QuaBakwrd(EnemyWorld& w, int i) {
  QuaAnim(w, i);
  if (SeqDone(w, i)) {
    NmeClr(w, i);
    return;
  }
  if (!w.newNmeFrm) return;
  if (LoByte(w.ob.tmp7[i]) != 2) return;
  QuaXmoveF(w, i, 0xa);
  if (!w.nmeWbail) return;
  // Bailed against the screen edge: step forward and end.
  QuaXmove(w, i, 0xa);
  NmeClr(w, i);
}
// s_qua_ai: no walk_to — wflg is cleared and control goes
// straight to nme_ai_control. No attking flag in .act2.
void SQuaAi(EnemyWorld& w, int i) {
  NmeRecord& rec = NmeDataFor(w, i);
  bool joyPath = false;
  if (rec.Byte(nme_rec::kDelay) != 0) {
    rec.SetByte(nme_rec::kDelay,
                static_cast<uint8_t>(rec.Byte(nme_rec::kDelay) - 1));
    if (rec.Byte(nme_rec::kDelay) != 0) return;
    joyPath = true;
  } else if (rec.Byte(nme_rec::kChkJoy) != 0) {
    joyPath = true;
  }
  if (joyPath) {
    AiJoytable(w, i);
    if (w.nmeJoy == -1) return;
    if (w.nmeJoy != 0) {
      // .act2 (directly from the joytable)
      if ((w.nmeJoy >> kJoyButA) & 1) {
        SetQuaSlash(w, i);
        return;
      }
      if ((w.nmeJoy >> kJoyButB) & 1) {
        SetQuaJump(w, i);
        return;
      }
      if ((w.nmeJoy >> kJoyLeft) & 1) {
        SetQuaForwrd(w, i);
        return;
      }
      if ((w.nmeJoy >> kJoyRight) & 1) {
        SetQuaBakwrd(w, i);
        return;
      }
      QuaStand(w, i);
      return;
    }
    NmeClrBit(rec);
  }
  rec.SetByte(nme_rec::kWflg, 0);
  if (!NmeAiControl(w, i, rec.aiTable)) {
    QuaStand(w, i);
    return;
  }
  if (w.nmeJoy == -1 || w.nmeJoy == 0) {
    QuaStand(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyButA) & 1) {
    SetQuaSlash(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyButB) & 1) {
    SetQuaJump(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyLeft) & 1) {
    SetQuaForwrd(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyRight) & 1) {
    SetQuaBakwrd(w, i);
    return;
  }
  QuaStand(w, i);
}
}  // namespace

// nr28: qualen, the first boss.
void Nr28Qualen(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetShadow(w, i);
    ob.tmp2[i] = 0;
    ob.tmp3[i] = 0;
    SetLoByte(ob.tmp7[i], 0xff);
    SetHiByte(ob.tmp7[i], 0);
    ob.wid[i] = 0x2c;
    ob.hig[i] = 0x38;
    ob.wido[i] = -4;  // negative width offset, as shipped
    ob.higo[i] = 4;
    GetAiTableEntries(w, i, kAiCont_AI_CONTQUALEN);
    DeclareType(w, i);
    QuaAnim2(w, i, kAnim_qua_stnd_anm);
    w.nmePanState = 1;
    // Port (Tyler, 2026-12-04): the boss bar starts
    // full red. The original zeroes it at face load
    // and only fills it after the first hit.
    w.nmeEnergy = ob.nrg[i];
    w.lastNrgOb = static_cast<int16_t>(i);
    w.lastNrgType = ob.type[i];
    w.setNmeNrg = 0xff;
    w.nmeNumber = 4;
    w.bossPhase = 0;
    w.qualenDead = 0;
    w.bossOn = true;
    return;
  }
  if (HiBit(ob.stat[i], obstat::Ouch)) {
    QuaHurt(w, i);
    return;
  }
  switch (LoByte(ob.tmp1[i])) {
    case kQuaSlashc: QuaSlash(w, i); return;
    case kQuaForwrdc: QuaForwrd(w, i); return;
    case kQuaBakwrdc: QuaBakwrd(w, i); return;
    case kQuaJumpc: QuaJump(w, i); return;
    case kQuaHitc: QuaHit(w, i); return;
    case kQuaKoc: QuaKo(w, i); return;
    default: SQuaAi(w, i); return;
  }
}

// ---- nr29: travers (boss) ----
// Two enemies in one: with varia != 0 it is a full-AI fighter
// like the other humanoids; with varia == 0 (state 0) it is
// "dumb" — it stands and fires uzi bursts (tra_dumb), walking
// home in z between bursts. Every getup in dumb mode counts
// travers_hit; the third getup bumps varia (stat low byte
// += 0x10), graduating it to the smart form. The varia byte
// is re-read into tmp1's high byte every frame.
namespace {
// tra_* state codes (NMES.S:6189).
constexpr int kTraBlockc = 1, kTraHeadbc = 2, kTraPunchc = 3,
              kTraKickc = 4, kTraJumpc = 5, kTraHitc = 6,
              kTraKoc = 7, kTraDeadc = 8, kTraFallc = 9;
// tra_headb_xyf (NMES.S dc.w table); throw1_frm = 94.
constexpr int16_t kTraHeadbXyf[3][4] = {
    {0, 0, 0, 0}, {0x28, 0xc, 94, 0}, {0x36, 0x4, 94, 0}};

void TraStand(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (ob.frm[i] != 0) TraAnim2(w, i, kAnim_tra_stnd_anm);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
}
// s_tra1: the shared tail (anim2 + face + detend).
void STra1(EnemyWorld& w, int i, const int16_t* anm,
           const uint8_t* del) {
  SetNmeAnim2(w, i, anm, del);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
}
void STraHit(EnemyWorld& w, int i, const int16_t* anm,
             const uint8_t* del) {
  SetNmeAnim2(w, i, anm, del);
  SetLoByte(w.ob.tmp1[i], kTraHitc);
  NmeDetEndD0(w, i);
  MakeFace(w, i);
}
void SetTraHitlo(EnemyWorld& w, int i) {
  SetSfx(w, kSfxLightBody);
  // ORIGINAL BUG, preserved: set_tra_hitlo branches into
  // judo's s_jud_hit, which writes state code 4 (jud_hitc).
  // For travers that is tra_kickc, so a light body hit makes
  // travers run the tra_kick control routine (with the hitlo
  // animation) next frame — and it calls gc2, which no other
  // travers setter does.
  SJudHit(w, i, kAnim_tra_hitlo_anm, kAnimDel_tra_hitlo_del);
}
void SetTraHithi(EnemyWorld& w, int i) {
  SetSfx(w, kSfxLightHead);
  STraHit(w, i, kAnim_tra_hithi_anm, kAnimDel_tra_hithi_del);
}
// s_tra_ko + s_jud1: the anim2 runs twice, as in the source.
void STraKo(EnemyWorld& w, int i, const int16_t* anm,
            const uint8_t* del) {
  SetNmeAnim2(w, i, anm, del);
  SetLoByte(w.ob.tmp1[i], kTraKoc);
  SetHiByte(w.ob.tmp2[i], 0);
  SJud1(w, i, anm, del);
}
void SetTraKodm(EnemyWorld& w, int i) {
  SetSfx(w, kSfxStrongBody);
  STraKo(w, i, kAnim_tra_kodm_anm, kAnimDel_tra_kodm_del);
}
void SetTraKolo(EnemyWorld& w, int i) {
  SetSfx(w, kSfxStrongBody);
  STraKo(w, i, kAnim_tra_kolo_anm, kAnimDel_tra_kolo_del);
}
void SetTraKohi(EnemyWorld& w, int i) {
  SetSfx(w, kSfxStrongHead);
  STraKo(w, i, kAnim_tra_kohi_anm, kAnimDel_tra_kohi_del);
}
void SetTraDead(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_tra_dead_anm, kAnimDel_tra_dead_del);
  SetLoByte(w.ob.tmp1[i], kTraDeadc);
  NmeDetEndD0(w, i);
  SetNmeInv(w, i);
  SetSfx(w, kSfxHitGround);
}
// tra_hurt_c: only the jump is uninterruptible.
bool TraHurtC(const EnemyWorld& w, int i) {
  return LoByte(w.ob.tmp1[i]) == kTraJumpc;
}
void TraHurt(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  SetHiBit(ob.stat[i], obstat::Ouch, false);
  // The dumb (varia 0) form always takes the kodm KO.
  if (HiByte(ob.tmp1[i]) == 0) {
    SetTraKodm(w, i);
    return;
  }
  const bool dead = HiBit(ob.stat[i], obstat::Dead);
  const int thr = w.bossOn ? 4 : 8;
  const bool ko = dead || TraHurtC(w, i) || HiByte(ob.tmp5[i]) >= thr;
  if (HiByte(ob.tmp4[i]) == 0) {  // head hit
    if (ko)
      SetTraKohi(w, i);
    else
      SetTraHithi(w, i);
  } else {  // body hit
    if (ko)
      SetTraKolo(w, i);
    else
      SetTraHitlo(w, i);
  }
}
void TraHit(EnemyWorld& w, int i) {
  TraAnim(w, i);
  if (!SeqDone(w, i)) return;
  SetHiBit(w.ob.stat1[i], obstat1::Hit, false);
  NmeClrClr(w, i);
}
void TraKo(EnemyWorld& w, int i) {
  TraAnim(w, i);
  if (KfuParaG(w, i, kKfuKotab)) {
    // set_tra_fall
    NmeDataFor(w, i).SetWord(nme_rec::kKfuDex, 0);
    SetLoByte(w.ob.tmp1[i], kTraFallc);
    NmeDetEndD0(w, i);
    return;
  }
  KfuMove2A(w, i, 1);  // ko_xspd
}
void TraFall(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (ob.feet[i] <= ob.ypos[i]) {
    ob.ypos[i] = ob.feet[i];
    // Both varia paths end at set_tra_dead in the source
    // (the varia-0 path's set_gun call is commented out).
    SetTraDead(w, i);
    return;
  }
  NmeRecord& rec = NmeDataFor(w, i);
  rec.SetByte(nme_rec::kKfuDel,
              static_cast<uint8_t>((rec.Byte(nme_rec::kKfuDel) + 1) & 3));
  if (rec.Byte(nme_rec::kKfuDel) == 0)
    rec.SetByte(nme_rec::kKfuDex,
                static_cast<uint8_t>(rec.Byte(nme_rec::kKfuDex) + 1));
  KfuYmove2(w, i, rec.Byte(nme_rec::kKfuDex));
  KfuMove2A(w, i, 1);
  TraAnim(w, i);
}
void TraDead(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  TraAnim(w, i);
  if (!SeqDone(w, i)) return;
  if (HiBit(ob.stat[i], obstat::Dead)) {
    MakeNmeDie(w, i);
    return;
  }
  // tra_getup
  NmeClrClr(w, i);
  SetHiBit(ob.stat1[i], obstat1::Hit, false);
  if (HiByte(ob.tmp1[i]) == 0) {
    // Dumb form: walk home next, and count the getup — the
    // third one bumps varia (+0x10 on stat2's low byte).
    SetLoByte(ob.tmp2[i], 0xff);
    ob.tmp3[i] = static_cast<uint16_t>(ob.feet[w.plr]);
    SetNmeAnim2(w, i, kAnim_tra_walk_anm, kAnimDel_tra_walk_del);
    w.traversHit = static_cast<uint8_t>(w.traversHit + 1);
    if (w.traversHit == 3)
      SetLoByte(ob.stat[i],
                static_cast<uint8_t>(LoByte(ob.stat[i]) + 0x10));
  }
  NmeClr(w, i);
}
void TraBlock(EnemyWorld& w, int i) {
  BlockDown(w, i);
  TraAnim(w, i);
  if (!SeqDone(w, i)) return;
  SetLoBit(w.ob.stat1[i], obstat1_a::Blocked, false);
  NmeClr(w, i);
}
void SetTraBlock(EnemyWorld& w, int i) {
  SetLoBit(w.ob.stat1[i], obstat1_a::Blocked, true);
  SetNmeAnim2(w, i, kAnim_tra_blok_anm, kAnimDel_tra_blok_del);
  SetLoByte(w.ob.tmp1[i], kTraBlockc);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
  SetSfx(w, kSfxTraBlok);
}
void TraHeadb(EnemyWorld& w, int i) {
  TraAnim(w, i);
  if (SeqDone(w, i)) {
    NmeClr(w, i);
    return;
  }
  ThrowFrame(w, i, &kTraHeadbXyf[0][0], 0x20, 2, kDmgTraHeadb,
             false, false);
}
void SetTraHeadb(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!GrabRange(w, i) || GrabSideok(w)) {
    GrabClr(w, i);
    TraStand(w, i);
    return;
  }
  ob.tmp2[i] = 0;
  w.throwFlg = 0xff;
  SetNmeAnim2(w, i, kAnim_tra_hedb_anm, kAnimDel_tra_hedb_del);
  SetLoByte(ob.tmp1[i], kTraHeadbc);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
  EqualFeet(w, i);
  SetSfx(w, kSfxTraButt);
  TraHeadb(w, i);
}
void SetTraPunch(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], kTraPunchc);
  SetSfx(w, kSfxTraPunch);
  STra1(w, i, kAnim_tra_pnch_anm, kAnimDel_tra_pnch_del);
}
void SetTraKick(EnemyWorld& w, int i) {
  // ORIGINAL BUG, preserved: set_tra_kick writes tra_punchc,
  // not tra_kickc, so the kick anim runs under the punch
  // control routine (which just plays it out). The tra_kick
  // handler below is only reached via the state-4 write in
  // SetTraHitlo.
  SetLoByte(w.ob.tmp1[i], kTraPunchc);
  SetSfx(w, kSfxTraKick);
  STra1(w, i, kAnim_tra_kick_anm, kAnimDel_tra_kick_del);
}
void SetTraJump(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  ob.tmp2[i] = 0;
  SetHiByte(ob.tmp3[i], 0);
  SetLoByte(ob.tmp1[i], kTraJumpc);
  SetSfx(w, kSfxTraJump);
  STra1(w, i, kAnim_tra_jump_anm, kAnimDel_tra_jump_del);
}
void TraJump(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  TraAnim(w, i);
  if (SeqDone(w, i)) {
    NmeClr(w, i);
    return;
  }
  if (LoByte(ob.tmp7[i]) < 2) return;
  if (HiByte(ob.tmp3[i]) != 0) return;
  if (KfuPara(w, i)) SetHiByte(ob.tmp3[i], 0xff);
  KfuXmove(w, i, 2);
  if (LoByte(ob.tmp7[i]) == 3) {
    // dbox 0,-$2c,$2e,$20 / d3=$2e / ndt_26
    NmeDetBase(w, i, 0x2e, 0, -0x2c, 0x2e, 0x20, -29);  // ndt_26 travers jump kick
  } else {
    NmeDetEndD0(w, i);
  }
}
void TraPunch(EnemyWorld& w, int i) {
  TraAnim(w, i);
  if (SeqDone(w, i)) NmeClr(w, i);
}
void TraKick(EnemyWorld& w, int i) {
  TraAnim(w, i);
  if (SeqDone(w, i)) {
    NmeClr(w, i);
    return;
  }
  if (!w.newNmeFrm) return;
  if (LoByte(w.ob.tmp7[i]) != 1) return;
  KfuXmove(w, i, 0xa);
}
// tra_dumb: the varia-0 gun mode. tmp2's high byte is the
// burst counter (fre1/fre3/fre5/fre3), its low byte the
// walking-home flag; tmp3 holds the home feet target.
void TraDumb(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (LoByte(ob.tmp2[i]) != 0) {  // walking home
    TraAnim(w, i);
    if (!HomeZ2(w, i)) return;
    ob.tmp2[i] = 0;
    SetLoByte(ob.tmp7[i], 0xff);
  }
  MakeFace(w, i);
  const int ph = HiByte(ob.tmp2[i]);
  const int16_t* anm;
  const uint8_t* del;
  if (ph == 2) {
    anm = kAnim_tra_fre5_anm;
    del = kAnimDel_tra_fre5_del;
  } else if (ph == 1 || ph == 3) {
    anm = kAnim_tra_fre3_anm;
    del = kAnimDel_tra_fre3_del;
  } else {
    anm = kAnim_tra_fre1_anm;
    del = kAnimDel_tra_fre1_del;
  }
  SetNmeAnim(w, i, anm, del);
  TraAnim(w, i);
  if (SeqDone(w, i)) {
    SetHiByte(ob.tmp2[i],
              static_cast<uint8_t>(HiByte(ob.tmp2[i]) + 1));
    if (HiByte(ob.tmp2[i]) == 3) {
      SetLoByte(ob.tmp2[i], 0xff);
      ob.tmp3[i] = static_cast<uint16_t>(ob.feet[w.plr]);
      SetNmeAnim2(w, i, kAnim_tra_walk_anm,
                  kAnimDel_tra_walk_del);
    }
    return;
  }
  if (!w.newNmeFrm) return;
  if (LoByte(ob.tmp7[i]) != 1) return;
  SetUziBullet(w, i);
}
// s_tra_ai: the smart (varia != 0) driver.
void STraAi(EnemyWorld& w, int i) {
  if (w.onLaddFlg) {
    TraStand(w, i);
    return;
  }
  NmeRecord& rec = NmeDataFor(w, i);
  bool joyPath = false;
  if (rec.Byte(nme_rec::kDelay) != 0) {
    rec.SetByte(nme_rec::kDelay,
                static_cast<uint8_t>(rec.Byte(nme_rec::kDelay) - 1));
    if (rec.Byte(nme_rec::kDelay) != 0) return;
    joyPath = true;
  } else if (rec.Byte(nme_rec::kChkJoy) != 0) {
    joyPath = true;
  }
  if (joyPath) {
    AiJoytable(w, i);
    if (w.nmeJoy == -1) return;
    if (w.nmeJoy == 0) {
      NmeClrBit(rec);
      if (!NmeAiControl(w, i, rec.aiTable)) {
        TraStand(w, i);
        return;
      }
    }
  } else if (rec.Byte(nme_rec::kWflg) == 0) {
    if (!NmeAiControl(w, i, rec.aiTable)) {
      TraStand(w, i);
      return;
    }
  } else {
    rec.SetByte(nme_rec::kAttking, 0xff);
    w.aiTableVec = rec.aiTable;
    w.aiWalkAnm = kAnim_tra_walk_anm;
    w.aiWalkDel = kAnimDel_tra_walk_del;
    w.aiAnmRout = &TraAnim;
    if (!WalkTo(w, i)) return;
  }
  if (w.nmeJoy == -1 || w.nmeJoy == 0) {
    TraStand(w, i);
    return;
  }
  rec.SetByte(nme_rec::kAttking, 0xff);
  if ((w.nmeJoy >> kJoyButA) & 1) {
    SetTraHeadb(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyButB) & 1) {
    SetTraPunch(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyButC) & 1) {
    SetTraKick(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyUp) & 1) {
    SetTraJump(w, i);
    return;
  }
  if ((w.nmeJoy >> kJoyLeft) & 1) {
    SetTraBlock(w, i);
    return;
  }
  TraStand(w, i);
}
}  // namespace

// nr29: travers, the second boss.
void Nr29Travers(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  DeclareType(w, i);
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetShadow(w, i);
    ob.tmp2[i] = 0;
    ob.tmp3[i] = 0;
    NmeRecord& rec = NmeDataFor(w, i);
    rec.SetWord(nme_rec::kKfuWspd, 1);  // walk speed
    ob.wid[i] = 0x2c;
    ob.hig[i] = 0x38;
    ob.wido[i] = -4;  // negative width offset, as shipped
    ob.higo[i] = 4;
    GetAiTableEntries(w, i, kAiCont_AI_CONTTRAVERS);
    TraAnim2(w, i, kAnim_tra_stnd_anm);
    w.traversHit = 0;
    w.nmePanState = 1;
    // Port (Tyler, 2026-12-04): the boss bar starts
    // full red. The original zeroes it at face load
    // and only fills it after the first hit.
    w.nmeEnergy = ob.nrg[i];
    w.lastNrgOb = static_cast<int16_t>(i);
    w.lastNrgType = ob.type[i];
    w.setNmeNrg = 0xff;
    w.nmeNumber = 3;
    w.bossOn = true;
    w.musicNumber = kMusicBoss;  // music macro: dispatcher starts it
    return;
  }
  // The varia is re-read into tmp1's high byte every frame.
  SetHiByte(ob.tmp1[i], static_cast<uint8_t>(GetVaria(w, i)));
  if (HiBit(ob.stat[i], obstat::Ouch)) {
    TraHurt(w, i);
    return;
  }
  switch (LoByte(ob.tmp1[i])) {
    case kTraBlockc: TraBlock(w, i); return;
    case kTraHeadbc: TraHeadb(w, i); return;
    case kTraPunchc: TraPunch(w, i); return;
    case kTraKickc: TraKick(w, i); return;
    case kTraJumpc: TraJump(w, i); return;
    case kTraHitc: TraHit(w, i); return;
    case kTraKoc: TraKo(w, i); return;
    case kTraDeadc: TraDead(w, i); return;
    case kTraFallc: TraFall(w, i); return;
    default:
      if (w.onLaddFlg) {  // s_tra_ai tests the ladder before dumb/smart
        TraStand(w, i);
        return;
      }
      if (HiByte(ob.tmp1[i]) == 0)
        TraDumb(w, i);
      else
        STraAi(w, i);
      return;
  }
}

// ---- nr46: chopper dynamite thrower ----
// (Type 47; NOT a boss — it shares the block with them.)
// Idles invisible (Null) until nr40 sets chop_throw, then
// cycles a 5-frame throw: frame 3 spawns the dynamite —
// set_dynstk on chopper-freak levels, set_ds2 with a chop_tt
// arc otherwise — and frame 5 ends the throw.
namespace {
// chop_tt (NMES.S dc.b): rte,mid,lft throw arc byte-offsets
// into n12arcs, indexed by chop_throw.
constexpr int8_t kChopTt[4] = {0, 6, 18 - 6, 30};
}  // namespace

void Nr46Chopdyn(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    ob.tmp1[i] = 0;
    return;
  }
  if (w.chopThrow == 0) {
    SetLoBit(ob.stat[i], obstat_a::Null, true);
    return;
  }
  // tmp1's high byte is the 8-frame divider, its low byte
  // the throw frame counter.
  SetHiByte(ob.tmp1[i],
            static_cast<uint8_t>((HiByte(ob.tmp1[i]) + 1) & 7));
  if (HiByte(ob.tmp1[i]) != 0) return;
  SetLoBit(ob.stat[i], obstat_a::Null, false);
  GetFrm(w, i, LoByte(ob.tmp1[i]));
  SetLoByte(ob.tmp1[i],
            static_cast<uint8_t>(LoByte(ob.tmp1[i]) + 1));
  if (LoByte(ob.tmp1[i]) == 3) {
    // The source checks get_free_ob here and passes the slot
    // on; the port's spawners find their own slot, with the
    // same net effect.
    if (GetFreeOb(w) < 0) return;
    if (w.chopFreak) {
      SetDynstk(w, i);
      return;
    }
    SetDs2(w, i, kChopTt[w.chopThrow] / 2);
    return;
  }
  if (LoByte(ob.tmp1[i]) == 5) {
    w.chopThrow = 0;
    w.chopIdleCnt = 1;
    SetHiBit(ob.stat[i], obstat::Set, false);
  }
}

// ---- The boss wrappers (nr47/nr48/nr49) ----
// Each is its base actor plus a boss init (panel, boss_on,
// boss music) and — for strongman and kungfu — an nrg phase
// gate: as ob_nrg falls past max_nrg/3 steps, boss_phase
// rises and the AI table is re-read at the bumped varia, so
// the boss literally selects its next AI table mid-fight.
// The boxer boss has the phase globals set at init but its
// nr49 wrapper never gates on them (quirk, preserved).
namespace {
// The phase gate shared by nr47/nr48: true when the frame
// should run the base routine (after applying any bump).
bool BossPhaseGate(EnemyWorld& w, int i,
                   const AiEntry* const* table) {
  Objects& ob = w.ob;
  if (w.bossPhase == 0) {
    if (ob.nrg[i] > kMaxNrg - kNrgThrd) return true;
  } else if (w.bossPhase == 1) {
    if (ob.nrg[i] > kMaxNrg - kNrgThrd - kNrgThrd) return true;
  } else {
    return true;
  }
  w.bossPhase = static_cast<uint8_t>(w.bossPhase + 1);
  // add.b #%00010000,ob_stat_a: varia += 1 (stat low byte,
  // the field GetVaria reads).
  SetLoByte(ob.stat[i],
            static_cast<uint8_t>(LoByte(ob.stat[i]) + 0x10));
  GetAiTableEntries(w, i, table);
  return true;
}
}  // namespace

// nr47: strongman BOSS (type 48). Init is nr25's plus the
// boss globals; every later frame is nr25a behind the gate.
void Nr47Strngboss(EnemyWorld& w, int i) {
  if (!HiBit(w.ob.stat[i], obstat::Set)) {
    StrInit(w, i);
    w.nmePanState = 1;
    // Port (Tyler, 2026-12-04): the boss bar starts
    // full red. The original zeroes it at face load
    // and only fills it after the first hit.
    w.nmeEnergy = w.ob.nrg[i];
    w.lastNrgOb = static_cast<int16_t>(i);
    w.lastNrgType = w.ob.type[i];
    w.setNmeNrg = 0xff;
    w.nmeNumber = 0;
    w.bossPhase = 0;
    w.bossOn = true;
    w.musicNumber = kMusicBoss;  // music macro: dispatcher starts it
    return;
  }
  BossPhaseGate(w, i, kAiCont_AI_CONTSTRNGMAN);
  Nr25Main(w, i);
}

// nr48: kungfu BOSS (type 49) — "kynette". Init is nr3's
// plus the boss globals and a one-time-ever palette swap;
// later frames are nr3a behind the gate (Nr3KungFu with the
// Set bit already set runs exactly the nr3a path).
void Nr48Kfuboss(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  DeclareType(w, i);
  if (!HiBit(ob.stat[i], obstat::Set)) {
    SetHiBit(ob.stat[i], obstat::Set, true);
    SetShadow(w, i);
    ob.tmp2[i] = 0;
    ob.tmp3[i] = 0;
    SetLoByte(ob.tmp7[i], 0xff);
    SetHiByte(ob.tmp7[i], 0);
    NmeRecord& rec = NmeDataFor(w, i);
    rec.SetWord(nme_rec::kKfuWspd, 1);  // walk speed
    GetAiTableEntries(w, i, kAiCont_AI_CONTKUNGFU);
    ob.wid[i] = 0x18;
    ob.hig[i] = 0x30;
    ob.wido[i] = 8;
    ob.higo[i] = 4;
    KfuAnim2(w, i, kAnim_kfu_stnd_anm);
    w.nmePanState = 1;
    // Port (Tyler, 2026-12-04): the boss bar starts
    // full red. The original zeroes it at face load
    // and only fills it after the first hit.
    w.nmeEnergy = ob.nrg[i];
    w.lastNrgOb = static_cast<int16_t>(i);
    w.lastNrgType = ob.type[i];
    w.setNmeNrg = 0xff;
    w.nmeNumber = 1;
    w.bossPhase = 0;
    w.bossOn = true;
    w.musicNumber = kMusicBoss;  // music macro: dispatcher starts it
    if (w.kynetteFlg == 0) {
      w.kynetteFlg = 0xff;
      SetKynettePaletteLive(w);  // kyn_pal -> pal4, once ever
    }
    return;
  }
  BossPhaseGate(w, i, kAiCont_AI_CONTKUNGFU);
  Nr3KungFu(w, i);
}

// nr49: boxer BOSS (type 50). The init is gated on the player
// not being on a ladder: until then the Set bit stays clear
// and the init re-runs (shadow only when tmp1's high byte is
// nonzero — spawn data). Later frames are nr26a directly;
// there is NO phase gate here.
void Nr49Boxboss(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  DeclareType(w, i);
  if (!HiBit(ob.stat[i], obstat::Set)) {
    if (HiByte(ob.tmp1[i]) != 0) SetShadow(w, i);
    ob.tmp2[i] = 0;
    ob.tmp3[i] = 0;
    if (!w.onLaddFlg) {
      SetHiBit(ob.stat[i], obstat::Set, true);
      SetLoByte(ob.tmp7[i], 0xff);
      SetHiByte(ob.tmp7[i], 0);
      NmeRecord& rec = NmeDataFor(w, i);
      rec.SetWord(nme_rec::kKfuWspd, 1);  // walk speed
      ob.wid[i] = 0x18;
      ob.hig[i] = 0x48;
      ob.wido[i] = 8;
      ob.higo[i] = 4;
      GetAiTableEntries(w, i, kAiCont_AI_CONTBOXER);
      w.nmePanState = 1;
    // Port (Tyler, 2026-12-04): the boss bar starts
    // full red. The original zeroes it at face load
    // and only fills it after the first hit.
    w.nmeEnergy = ob.nrg[i];
    w.lastNrgOb = static_cast<int16_t>(i);
    w.lastNrgType = ob.type[i];
    w.setNmeNrg = 0xff;
      w.nmeNumber = 2;
      w.bossPhase = 0;
      w.bossOn = true;
      w.musicNumber = kMusicBoss;  // music macro: dispatcher starts it
    }
    BoxAnim2(w, i, kAnim_box_stnd_anm);
    return;
  }
  Nr26Main(w, i);
}

// =====================================================================
// DETECT.S — sprite/background and sprite/sprite detection.
//
// Cliffhanger's collision file. Two halves:
//
//  * Player vs background: get_und_plr* fills the und_plr grid
//    (6 rows x 5 cols of collision-attribute bytes around the
//    player) from the level's map_buff through detect_tab, and
//    the tst_* family pattern-matches that grid — feet stops,
//    ladder climbs, hand-over-hand rails, holes, water, teeters.
//
//  * Sprite vs sprite: every object has a body box (get_x/get_y
//    over obwh/obwho/obxyoff) and a feet-z band (get_feetz). The
//    three loops — plr_2_nme_body (blocking + pickups),
//    plr_2_nme_hit (the player's strike box vs enemies),
//    nme_2_plr_hit (enemy strike boxes vs the player) and
//    prj_2_nme_hit (the player's projectiles) — walk all 16
//    objects, and the sub_*_nrg routines price the damage from
//    attack_flg / the nme_hit_vals table.
//
// The originals signal through the tas yes/no idiom; here the
// tests return bool (true = the tas-yes / bmi outcome), matching
// the established port convention. Register pairs in the source
// (d2/d3 = x range, d4/d5 = y range, d6/d7 = z range) become
// out-parameters. Original bugs are preserved and flagged in
// comments; see NOTES.md for the catalogue.
// =====================================================================

namespace {
// The und_plr cell the centre of the player's feet sits over:
// und_bot+2. Most landing tests key off it alone.
inline int UndBot2(const EnemyWorld& w) { return w.undPlr[kUndBot + 2]; }

// Shared tail of get_und_plr / get_und_plr_old / get_und_plr2
// (gup1): the sample origin is (x - pxdmod, y - pydmod - $40),
// gua2 clamps it into the map, then 6 rows of 5 cells are read
// through detect_tab. Row stride is map_wide, as in the port's
// GetUndPlr (the original walks mapline_tab; the level data
// decode keeps the rows uniform).
void FillUndPlr(EnemyWorld& w, int x, int y) {
  if (w.mapBuff == nullptr || w.detectTab == nullptr ||
      w.mapWideBytes <= 0) {
    for (int k = 0; k < 30; ++k) w.undPlr[k] = kAttrFullSafe;
    return;
  }
  int cx = x - 0x10 - 0x80;  // pxdmod, then gua2's -$80
  if (cx < 0) cx = 0;
  const int colByte = (cx >> 4) << 1;
  int cy = y - 0xc - 0x40 - 0x80;  // pydmod + $40, then -$80
  if (cy < 0) cy = 0;
  const int row0 = cy >> 4;
  for (int r = 0; r < 6; ++r) {
    for (int c = 0; c < 5; ++c) {
      const int off = (row0 + r) * w.mapWideBytes + colByte + c * 2;
      const uint16_t cell = static_cast<uint16_t>(
          (w.mapBuff[off] << 8) | w.mapBuff[off + 1]);
      w.undPlr[r * 5 + c] = w.detectTab[cell >> 3];
    }
  }
}

// get_feet_x (GAME.S, already counted reimpl there): refresh
// the feet x phase bytes from the player's x position.
// tst_teeter calls it before its slide moves.
void DetGetFeetX(EnemyWorld& w) {
  const int x = w.ob.xpos[w.plr];
  w.feetXP1 = static_cast<int16_t>(x & 0xf);
  w.feetXP2 = static_cast<int16_t>((x + 8) & 0xf);
}

// teet1 / teet2 (DETECT.S): the shared teeter entries used by
// tst_teeter and the half/full stop tests. teet1 faces the
// player right (teeter_side clear), teet2 left (side set);
// both enter set_teeter and nudge the player 8px, then yes.
bool Teet1(EnemyWorld& w) {
  w.teeterSide = 0;
  SetTeeter(w);
  MvPR(w, w.plr, 8);
  return true;
}
bool Teet2(EnemyWorld& w) {
  w.teeterSide = 0xff;
  SetTeeter(w);
  MvPL(w, w.plr, 8);
  return true;
}

// p_facing (NMES.S, entered from DETECT.S sub_p_nrg): is the
// player facing object i? Re-derived from the source here
// because sub_p_nrg's blocking depends on the exact sense:
// player left of the enemy -> facing means NOT flipped;
// player right of it -> facing means flipped. (The existing
// PlrFacing returns the opposite sense; see NOTES.md.)
bool PFacing(const EnemyWorld& w, int i) {
  if (w.plr < 0) return false;
  const bool flip = HiBit(w.ob.stat[w.plr], obstat::XFlip);
  if (GetObX(w, w.plr) < GetObX(w, i)) return !flip;
  return flip;
}
}  // namespace

// gua2 (DETECT.S): the map_buff byte offset of the cell under
// pixel (x, y) — both coordinates are screen-modded (-$80) and
// clamped at zero, x in 16px cells (2 bytes each), y in 16px
// rows (mapline_tab in the original; uniform map_wide rows
// here, as in GetUndNme).
int Gua2(EnemyWorld& w, int x, int y) {
  int cx = x - 0x80;
  if (cx < 0) cx = 0;
  int cy = y - 0x80;
  if (cy < 0) cy = 0;
  const int colByte = (cx >> 4) << 1;
  const int row = cy >> 4;
  return row * w.mapWideBytes + colByte;
}

// get_und_addrs (DETECT.S): gua2 at object i's position.
int GetUndAddrs(EnemyWorld& w, int i) {
  return Gua2(w, w.ob.xpos[i], w.ob.ypos[i]);
}

// gundob (DETECT.S): the collision attribute of the cell
// under pixel (x, y), read through detect_tab.
int Gundob(EnemyWorld& w, int x, int y) {
  if (w.mapBuff == nullptr || w.detectTab == nullptr ||
      w.mapWideBytes <= 0)
    return kAttrFullSafe;
  const int off = Gua2(w, x, y);
  const uint16_t cell = static_cast<uint16_t>(
      (w.mapBuff[off] << 8) | w.mapBuff[off + 1]);
  return w.detectTab[cell >> 3];
}

// get_und_plr_old (DETECT.S): fill und_plr from object i's
// x position and FEET. (Despite the name this is identical
// input to get_und_plr — the "old" routine was never actually
// different; both load d1 = xpos, d2 = feet.)
void GetUndPlrOld(EnemyWorld& w, int i) {
  FillUndPlr(w, w.ob.xpos[i], w.ob.feet[i]);
}

// get_und_plr2 (DETECT.S): fill und_plr from object i's x/y
// position (used by the hand-over-hand tests, which want the
// grid around the sprite origin rather than the feet).
void GetUndPlr2(EnemyWorld& w, int i) {
  FillUndPlr(w, w.ob.xpos[i], w.ob.ypos[i]);
}

// set_xy_regs (DETECT.S): in the original this only loads the
// five block base pointers (obfeet/obxyfrm/obxyoff/obwh/obwho)
// into a1-a5. The port accesses the arrays directly, so there
// is nothing to set up; the function exists so the get_*
// family's entry structure survives.
void SetXYRegs(EnemyWorld&) {}

// get_x (DETECT.S): object i's body-box x range.
// x1 = |xpos - (unsigned byte)xoff - $80| + wido, x2 = x1 + wid.
// The offset byte is zero-extended (moveq #0 + move.b) — an
// xoff of -8 subtracts 248, as shipped — and a negative
// intermediate is negated (the bpl/neg pair), not clamped.
void GetX(EnemyWorld& w, int i, int& x1, int& x2) {
  Objects& ob = w.ob;
  int d2 = ob.xpos[i];
  d2 -= static_cast<uint8_t>(ob.xoff[i]);
  d2 -= 0x80;
  if (d2 < 0) d2 = -d2;
  d2 += ob.wido[i];
  x1 = d2;
  x2 = d2 + ob.wid[i];
}

// get_y (DETECT.S): object i's body-box y range, same shape
// as get_x over ypos/yoff/higo/hig.
void GetY(EnemyWorld& w, int i, int& y1, int& y2) {
  Objects& ob = w.ob;
  int d4 = ob.ypos[i];
  d4 -= static_cast<uint8_t>(ob.yoff[i]);
  d4 -= 0x80;
  if (d4 < 0) d4 = -d4;
  d4 += ob.higo[i];
  y1 = d4;
  y2 = d4 + ob.hig[i];
}

// get_xy (DETECT.S): get_y then get_x (the original falls
// through from get_y into get_x).
void GetXY(EnemyWorld& w, int i, int& x1, int& x2, int& y1, int& y2) {
  GetY(w, i, y1, y2);
  GetX(w, i, x1, x2);
}

// get_x_ob (DETECT.S): the compare-loops' x range. Unlike
// get_x, the offset is a BYTE subtract (sub.b): only the low
// byte of the running value changes, and there is no negate.
// x1 = (xpos - $80 - xoff) + wido, x2 = x1 + wid.
void GetXOb(EnemyWorld& w, int i, int& x1, int& x2) {
  Objects& ob = w.ob;
  uint16_t d3 = static_cast<uint16_t>(ob.xpos[i] - 0x80);
  d3 = static_cast<uint16_t>(
      (d3 & 0xff00) | ((d3 - static_cast<uint8_t>(ob.xoff[i])) & 0xff));
  int v = static_cast<int16_t>(d3);
  v += ob.wido[i];
  x1 = v;
  x2 = v + ob.wid[i];
}

// get_y_ob (DETECT.S): get_x_ob's y twin.
void GetYOb(EnemyWorld& w, int i, int& y1, int& y2) {
  Objects& ob = w.ob;
  uint16_t d3 = static_cast<uint16_t>(ob.ypos[i] - 0x80);
  d3 = static_cast<uint16_t>(
      (d3 & 0xff00) | ((d3 - static_cast<uint8_t>(ob.yoff[i])) & 0xff));
  int v = static_cast<int16_t>(d3);
  v += ob.higo[i];
  y1 = v;
  y2 = v + ob.hig[i];
}

// get_plr_bodyxy / get_plr_bodyx / get_plr_bodyy (DETECT.S):
// the player's body box. bodyy returns the y pair in the
// x-pair's registers in the original (d4/d5 moved to d2/d3);
// here it simply fills the y outs.
void GetPlrBodyXY(EnemyWorld& w, int& x1, int& x2, int& y1, int& y2) {
  GetXY(w, w.plr, x1, x2, y1, y2);
}
void GetPlrBodyX(EnemyWorld& w, int& x1, int& x2) {
  GetX(w, w.plr, x1, x2);
}
void GetPlrBodyY(EnemyWorld& w, int& y1, int& y2) {
  GetY(w, w.plr, y1, y2);
}

// get_nme_bodyxy / get_nme_bodyx / get_nme_bodyy (DETECT.S):
// object i's body box. bodyx moves the x pair into the y
// registers (d2/d3 -> d4/d5) in the original; the outs here
// are the x pair regardless — see NOTES.md.
void GetNmeBodyXY(EnemyWorld& w, int i, int& x1, int& x2, int& y1,
                  int& y2) {
  GetXY(w, i, x1, x2, y1, y2);
}
void GetNmeBodyX(EnemyWorld& w, int i, int& x1, int& x2) {
  GetX(w, i, x1, x2);
}
void GetNmeBodyY(EnemyWorld& w, int i, int& y1, int& y2) {
  GetY(w, i, y1, y2);
}

// get_feetz (DETECT.S): object i's feet-z band. The player
// gets a $86 screen mod, explosions a special $8a mod and a
// taller band, everything else $84. z2 = z1 + band height.
void GetFeetZ(EnemyWorld& w, int i, int& z1, int& z2) {
  Objects& ob = w.ob;
  int d6 = ob.feet[i];
  if (i == w.plr) {
    d6 -= 0x86;
    z1 = d6;
    z2 = d6 + 8;
    return;
  }
  if (ob.type[i] == static_cast<uint8_t>(ActorType::Explosion)) {
    d6 -= 0x84 + 6;
    z1 = d6;
    z2 = d6 + 0xa + 0xa;
    return;
  }
  d6 -= 0x84;
  z1 = d6;
  z2 = d6 + 8;
}

// get_plr_hitxy (DETECT.S): the player's strike box from
// obtectxy/obtectwh; "no" (false) when tectx is parked at -1.
// Note it never checks tecty — get_nme_hitxy checks both.
bool GetPlrHitXY(EnemyWorld& w, int& x1, int& x2, int& y1, int& y2) {
  Objects& ob = w.ob;
  const int p = w.plr;
  if (ob.tectx[p] == -1) return false;
  x1 = ob.tectx[p];
  y1 = ob.tecty[p];
  x2 = x1 + ob.tectw[p];
  y2 = y1 + ob.tecth[p];
  return true;
}

// get_nme_hitxy (DETECT.S): object i's strike box; "no" when
// either tect coordinate is parked at -1.
bool GetNmeHitXY(EnemyWorld& w, int i, int& x1, int& x2, int& y1,
                 int& y2) {
  Objects& ob = w.ob;
  if (ob.tectx[i] == -1) return false;
  if (ob.tecty[i] == -1) return false;
  x1 = ob.tectx[i];
  y1 = ob.tecty[i];
  x2 = x1 + ob.tectw[i];
  y2 = y1 + ob.tecth[i];
  return true;
}

// ---------------------------------------------------------------------
// Player vs background: the und_plr tests.
// ---------------------------------------------------------------------

// tst_on_ladd1 (DETECT.S): a ladder top under the player's
// feet — feet_y_p1 must be past $b and the three mid3 cells
// ahead of centre all full_climb.
bool TstOnLadd1(EnemyWorld& w) {
  if (w.feetYP1 <= 0xb) return false;
  return w.undPlr[kUndMid3 + 1] == kAttrFullClimb &&
         w.undPlr[kUndMid3 + 2] == kAttrFullClimb &&
         w.undPlr[kUndMid3 + 3] == kAttrFullClimb;
}

// tst_on_ladd2 (DETECT.S): a ladder below — feet_y_p2 still
// in the first 4px and the three bot2 cells all full_climb.
bool TstOnLadd2(EnemyWorld& w) {
  if (w.feetYP2 >= 4) return false;
  return w.undPlr[kUndBot2 + 1] == kAttrFullClimb &&
         w.undPlr[kUndBot2 + 2] == kAttrFullClimb &&
         w.undPlr[kUndBot2 + 3] == kAttrFullClimb;
}

// tst_ignore (DETECT.S): the "not really there" attributes —
// empty, water, and the two up-stop ignores.
bool TstIgnore(EnemyWorld&, int attr) {
  return attr == kAttrIgnore || attr == kAttrFullWater ||
         attr == kAttrFullWtrStopU || attr == kAttrIgnoreStopU;
}

// tst_land (DETECT.S, with its tst_safe fall-through): the
// cell under the feet centre is landable unless it is a hole
// or one of the ignore attributes.
bool TstLand(EnemyWorld& w) {
  const int d1 = UndBot2(w);
  return d1 != kAttrFullHole && d1 != kAttrIgnore &&
         d1 != kAttrIgnoreStopU;
}

// tst_water (DETECT.S): the cell under the feet centre is
// water (or the water up-stop).
bool TstWater(EnemyWorld& w) {
  const int d1 = UndBot2(w);
  return d1 == kAttrFullWtrStopU || d1 == kAttrFullWater ||
         d1 == kAttrLhlfWater || d1 == kAttrRhlfWater;
}

// tst_obsticle (DETECT.S): tripping over a log/rock. Only
// when grounded (no jump/fall) and the feet-centre cell is
// log_rock. On a trip: the tripover sfx, log_rock_flg, the
// wham state, and obsticle_hit (max_nrg/3 = 18) damage via
// sub_plr_nrgd1.
// set_plr_wham leaves d1 = plr (sub_plr_nrgd1 preserves it),
// so the XHit write targets the player.
bool TstObsticle(EnemyWorld& w) {
  if (w.jumpFlg || w.fallFlg) return false;
  if (UndBot2(w) != kAttrLogRock) return false;
  SetSfx(w, 32);  // tripover_s
  w.logRockFlg = 0xff;
  SetPlrWham(w);
  SubPlrNrgD1(w, kMaxNrg / 3);  // obsticle_hit
  SetLoBit(w.ob.stat[w.plr], obstat_a::XHit,
           HiBit(w.ob.stat[w.plr], obstat::XFlip));
  return true;
}

// tst_full_stopr (DETECT.S): the full-stop set for the right
// foot cell, with the level-2 thlf exception, the climb
// exception off ladders, and the teeter fall-through when
// the way is "ignore"-class and the player is not hurt.
bool TstFullStopR(EnemyWorld& w, int attr) {
  Objects& ob = w.ob;
  const int p = w.plr;
  if (attr == kAttrFullStopR || attr == kAttrFullStopUR ||
      attr == kAttrFullStopDR || attr == kAttrFullStopDLR ||
      attr == kAttrFullStopULR)
    return true;
  if (w.levnum != 2 && attr == kAttrThlfStopUR) return true;  // thlf_stopur
  if (!w.onLaddFlg && attr == kAttrFullClimb) return true;
  if (!HiBit(ob.stat[p], obstat::Ouch)) {
    if (w.onLift) return false;
    if (w.jumpFlg) return false;
    if (w.fallFlg) return false;
  }
  if (!TstIgnore(w, attr)) return false;
  if (HiBit(ob.stat[p], obstat::Ouch)) return true;
  return Teet1(w);
}

// tst_half_stopr (DETECT.S): right half-stops, only in the
// right half of the cell (feet_x_p1 >= 8).
bool TstHalfStopR(EnemyWorld& w, int attr) {
  Objects& ob = w.ob;
  const int p = w.plr;
  if (w.feetXP1 < 8) return false;
  if (attr == kAttrRhlfStop || attr == kAttrRhlfStopUR ||
      attr == kAttrRhlfStopDR)
    return true;
  if (attr != kAttrLhlfSafe && attr != kAttrRhlfWater) return false;
  // .tt: the safe/water half cells only count when grounded.
  if (w.onLift) return false;
  if (w.jumpFlg) return false;
  if (w.fallFlg) return false;
  if (HiBit(ob.stat[p], obstat::Ouch)) return true;
  return Teet1(w);
}

// tst_feet_right (DETECT.S): rightward foot collision for
// this frame. Level 2 has a ledge-drop special case first;
// then (unless invincible) the obstacle trip test; then the
// full/half stop tests on und_bot+3.
bool TstFeetRight(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int p = w.plr;
  if (w.levnum == 2 && !HiBit(ob.stat[p], obstat::Ouch)) {
    const int a = UndBot2(w);
    if (a == kAttrThlfStopUR || a == kAttrThlfStop) {
      if (w.jumpFlg) ob.feet[p] = static_cast<int16_t>(ob.feet[p] + 4);
      MvPD2(w, p, 4);
    }
  }
  if (!w.invincible && TstObsticle(w)) return true;
  const int d1 = w.undPlr[kUndBot + 3];
  if (TstFullStopR(w, d1)) return true;
  if (TstHalfStopR(w, d1)) return true;
  return false;
}

// tst_full_stopl (DETECT.S): left twin of tst_full_stopr.
// Differences kept: thlf_stopul matches on every level, and
// the teeter tail is teet2.
bool TstFullStopL(EnemyWorld& w, int attr) {
  Objects& ob = w.ob;
  const int p = w.plr;
  if (attr == kAttrFullStopL || attr == kAttrFullStopUL ||
      attr == kAttrFullStopDL || attr == kAttrFullStopDLR ||
      attr == kAttrFullStopULR)
    return true;
  if (attr == kAttrThlfStopUL) return true;  // thlf_stopul
  if (!w.onLaddFlg && attr == kAttrFullClimb) return true;
  if (!HiBit(ob.stat[p], obstat::Ouch)) {
    if (w.onLift) return false;
    if (w.jumpFlg) return false;
    if (w.fallFlg) return false;
  }
  if (!TstIgnore(w, attr)) return false;
  if (HiBit(ob.stat[p], obstat::Ouch)) return true;
  return Teet2(w);
}

// tst_half_stopl (DETECT.S): left half-stops, only in the
// left half of the cell (feet_x_p1 < 8).
bool TstHalfStopL(EnemyWorld& w, int attr) {
  Objects& ob = w.ob;
  const int p = w.plr;
  if (w.feetXP1 >= 8) return false;
  if (attr == kAttrLhlfStop || attr == kAttrLhlfStopUL ||
      attr == kAttrLhlfStopDL)
    return true;
  if (attr != kAttrRhlfSafe && attr != kAttrLhlfWater) return false;
  if (w.onLift) return false;
  if (w.jumpFlg) return false;
  if (w.fallFlg) return false;
  if (HiBit(ob.stat[p], obstat::Ouch)) return true;
  return Teet2(w);
}

// tst_feet_left (DETECT.S): leftward foot collision —
// obstacle test (unless invincible), then full/half stops
// on und_bot+1.
bool TstFeetLeft(EnemyWorld& w) {
  if (!w.invincible && TstObsticle(w)) return true;
  const int d1 = w.undPlr[kUndBot + 1];
  if (TstFullStopL(w, d1)) return true;
  if (TstHalfStopL(w, d1)) return true;
  return false;
}

// tst_full_stopu1 (DETECT.S): one cell of the up-stop test.
bool TstFullStopU1(EnemyWorld& w, int attr) {
  if (attr == kAttrFullStopU || attr == kAttrFullWtrStopU ||
      attr == kAttrFullStopUR || attr == kAttrFullStopUL ||
      attr == kAttrIgnoreStopU || attr == kAttrFullStopUD)
    return true;
  if (!w.jumpFlg && !w.fallFlg &&
      !HiBit(w.ob.stat[w.plr], obstat::Ouch) && !w.invincible &&
      attr == kAttrLogRock)
    return true;
  if (!w.onLaddFlg && attr == kAttrFullClimb) return true;
  if (LockTest(w) && attr == kAttrFullClimb) return true;
  if (w.chopLanded && attr == kAttrFullClimb) return true;
  if (w.onLift) return false;
  if (w.jumpFlg) return false;
  if (w.fallFlg) return false;
  return TstIgnore(w, attr);
}

// tst_full_stopu (DETECT.S): head collision. feet_y_p1 must
// be past $b. The original calls tst_full_stopu1 on
// und_mid3+2 first and THROWS THE RESULT AWAY (the next
// move.b/bsr overwrites the flags); only +3 and +1 decide.
// The dead call is omitted here — it has no side effects.
bool TstFullStopU(EnemyWorld& w) {
  if (w.feetYP1 <= 0xb) return false;
  if (TstFullStopU1(w, w.undPlr[kUndMid3 + 3])) return true;
  if (TstFullStopU1(w, w.undPlr[kUndMid3 + 1])) return true;
  return false;
}

// tst_half_stopu (DETECT.S): head half-stops (thlf class),
// only in the top 8px of the cell, over the bot row.
bool TstHalfStopU(EnemyWorld& w) {
  if (w.feetYP1 >= 8) return false;
  auto thsu = [](int attr) {
    return attr == kAttrThlfStop || attr == kAttrThlfStopUL ||
           attr == kAttrThlfStopUR || attr == kAttrThlfWater;
  };
  if (thsu(w.undPlr[kUndBot + 2])) return true;
  if (thsu(w.undPlr[kUndBot + 3])) return true;
  if (thsu(w.undPlr[kUndBot + 1])) return true;
  return false;
}

// tst_feet_up (DETECT.S): upward collision = full stops,
// else half stops.
bool TstFeetUp(EnemyWorld& w) {
  if (TstFullStopU(w)) return true;
  return TstHalfStopU(w);
}

// tst_full_stopd1 (DETECT.S): one cell of the down-stop test.
bool TstFullStopD1(EnemyWorld& w, int attr) {
  if (attr == kAttrFullStopD || attr == kAttrFullStopDR ||
      attr == kAttrFullStopDL || attr == kAttrFullStopUD)
    return true;
  bool climbPath = false;
  if (w.jumpFlg || w.fallFlg) {
    climbPath = true;  // .a
  } else {
    if (!HiBit(w.ob.stat[w.plr], obstat::Ouch) && !w.invincible &&
        attr == kAttrLogRock)
      return true;
    if (LockTest(w)) climbPath = true;  // -> .a
  }
  if (climbPath && attr == kAttrFullClimb) return true;
  if (w.onLift) return false;
  if (w.jumpFlg) return false;
  return TstIgnore(w, attr);
}

// tst_full_stopd (DETECT.S): landing collision on the bot2
// row; feet_y_p2 must still be in the first 4px.
bool TstFullStopD(EnemyWorld& w) {
  if (w.feetYP2 >= 4) return false;
  if (TstFullStopD1(w, w.undPlr[kUndBot2 + 2])) return true;
  if (TstFullStopD1(w, w.undPlr[kUndBot2 + 3])) return true;
  if (TstFullStopD1(w, w.undPlr[kUndBot2 + 1])) return true;
  return false;
}

// tst_half_stopd (DETECT.S): landing half-stops (bhlf class)
// over the bot row; the +1 cell is only checked when
// feet_x_p1 <= $d.
bool TstHalfStopD(EnemyWorld& w) {
  if (w.feetYP1 >= 0xb) return false;
  auto thsd = [](int attr) {
    return attr == kAttrBhlfStop || attr == kAttrBhlfStopDL ||
           attr == kAttrBhlfStopDR || attr == kAttrBhlfWater;
  };
  if (thsd(w.undPlr[kUndBot + 2])) return true;
  if (thsd(w.undPlr[kUndBot + 3])) return true;
  if (w.feetXP1 > 0xd) return false;
  if (thsd(w.undPlr[kUndBot + 1])) return true;
  return false;
}

// tst_feet_dn (DETECT.S): downward collision = full stops,
// else half stops.
bool TstFeetDn(EnemyWorld& w) {
  if (TstFullStopD(w)) return true;
  return TstHalfStopD(w);
}

// tst_climb_left / tst_cl (DETECT.S): "yes" when the wall of
// climb cells to the left has a gap (any of the four cells
// is NOT full_climb). tst_climb_left additionally requires
// feet_x_p1 == 0; tst_cl is the swing routines' ungated twin.
bool TstCl(EnemyWorld& w) {
  return w.undPlr[kUndMid1] != kAttrFullClimb ||
         w.undPlr[kUndMid2] != kAttrFullClimb ||
         w.undPlr[kUndMid3] != kAttrFullClimb ||
         w.undPlr[kUndBot] != kAttrFullClimb;
}
bool TstClimbLeft(EnemyWorld& w) {
  if (w.feetXP1 != 0) return false;
  return TstCl(w);
}

// tst_climb_right / tst_cr (DETECT.S): the right-hand twins.
// climb_right checks the +3 column; cr checks the +4 column.
bool TstClimbRight(EnemyWorld& w) {
  return w.undPlr[kUndMid1 + 3] != kAttrFullClimb ||
         w.undPlr[kUndMid2 + 3] != kAttrFullClimb ||
         w.undPlr[kUndMid3 + 3] != kAttrFullClimb ||
         w.undPlr[kUndBot + 3] != kAttrFullClimb;
}
bool TstCr(EnemyWorld& w) {
  return w.undPlr[kUndMid1 + 4] != kAttrFullClimb ||
         w.undPlr[kUndMid2 + 4] != kAttrFullClimb ||
         w.undPlr[kUndMid3 + 4] != kAttrFullClimb ||
         w.undPlr[kUndBot + 4] != kAttrFullClimb;
}

// tst_swing_left (DETECT.S): can the hand-over-hand swing
// continue left? Test here; if not, shift the player one
// cell left, refill the grid, and test again. The grid is
// refilled at the real position on both exits.
bool TstSwingLeft(EnemyWorld& w) {
  if (TstCl(w)) return true;
  const int p = w.plr;
  const int16_t saved = w.ob.xpos[p];
  w.ob.xpos[p] = static_cast<int16_t>(saved - 0x10);
  GetUndPlr(w, p);
  w.ob.xpos[p] = saved;
  const bool yes = TstCl(w);
  GetUndPlr(w, p);
  return yes;
}

// tst_swing_right (DETECT.S): right-hand twin of
// tst_swing_left (shifts +$10).
bool TstSwingRight(EnemyWorld& w) {
  if (TstCr(w)) return true;
  const int p = w.plr;
  const int16_t saved = w.ob.xpos[p];
  w.ob.xpos[p] = static_cast<int16_t>(saved + 0x10);
  GetUndPlr(w, p);
  w.ob.xpos[p] = saved;
  const bool yes = TstCr(w);
  GetUndPlr(w, p);
  return yes;
}

namespace {
// The shared .tcd shape of tst_climb_up / tst_climb_down:
// "yes" when any checked cell of the row differs from d1 —
// centre first, then (unless feet_x_p1 == 0) both sides;
// at feet_x_p1 == 0 only the left cell is checked.
bool TcdRow(const EnemyWorld& w, int rowBase, int d1) {
  if (w.undPlr[rowBase + 2] != d1) return true;
  if (w.feetXP1 == 0) return w.undPlr[rowBase + 1] != d1;
  if (w.undPlr[rowBase + 1] != d1) return true;
  if (w.undPlr[rowBase + 3] != d1) return true;
  return false;
}
}  // namespace

// tst_climb_up (DETECT.S): two passes over the top row —
// first against full_safe, then (only if that said yes)
// against full_climb; the second pass decides.
bool TstClimbUp(EnemyWorld& w) {
  if (!TcdRow(w, kUndTop, kAttrFullSafe)) return false;
  return TcdRow(w, kUndTop, kAttrFullClimb);
}

// tst_climb_down (DETECT.S): tst_climb_up's twin over the
// bot2 row.
bool TstClimbDown(EnemyWorld& w) {
  if (!TcdRow(w, kUndBot2, kAttrFullSafe)) return false;
  return TcdRow(w, kUndBot2, kAttrFullClimb);
}

// tst_cfall_down (DETECT.S): "yes" when the bot row under
// the player is all full_safe (centre, left, and — unless
// feet_x_p1 == 0 — right).
bool TstCfallDown(EnemyWorld& w) {
  if (w.undPlr[kUndBot + 2] != kAttrFullSafe) return false;
  if (w.feetXP1 == 0) return w.undPlr[kUndBot + 1] == kAttrFullSafe;
  if (w.undPlr[kUndBot + 1] != kAttrFullSafe) return false;
  return w.undPlr[kUndBot + 3] == kAttrFullSafe;
}

// tst_hoh_left / tst_hoh_right (DETECT.S): refill the grid
// from the sprite origin (get_und_plr2) and test the top
// corner cell against hand_o_hand. The sense is inverted
// from what the names suggest: "yes" means the corner cell
// is NOT a hand-over-hand rail. Kept literal.
bool TstHohLeft(EnemyWorld& w) {
  GetUndPlr2(w, w.plr);
  return w.undPlr[kUndTop] != kAttrHandOHand;
}
bool TstHohRight(EnemyWorld& w) {
  GetUndPlr2(w, w.plr);
  return w.undPlr[kUndTop + 4] != kAttrHandOHand;
}

// tst_edge (DETECT.S): at a platform edge, pressing toward
// it — the cell ahead-below is ignore-class. Only grounded
// (no lift, no jump, no fall).
bool TstEdge(EnemyWorld& w) {
  if (w.onLift) return false;
  if (w.fallFlg) return false;
  if (w.jumpFlg) return false;
  if (w.joy1 & (1 << kJoyLeft))
    return TstIgnore(w, w.undPlr[kUndBot + 1]);
  if (w.joy1 & (1 << kJoyRight))
    return TstIgnore(w, w.undPlr[kUndBot + 3]);
  return false;
}

// tst_holes (DETECT.S): the gated entry to tst_holes2 —
// no holes test while on a lift or airborne.
bool TstHoles(EnemyWorld& w) {
  if (w.onLift) return false;
  if (w.fallFlg) return false;
  if (w.jumpFlg) return false;
  return TstHoles2(w);
}

// tst_holes2 (DETECT.S): the feet-centre cell is a full
// hole, and at least one neighbour cell is too — the player
// is centred over the gap (and slid 12px toward the second
// hole cell) and starts falling via make_fall2. When not
// already falling, make_fall2's fresh state stands; when
// falling, the fall speed is preserved minus 1 (the source
// reloads plr_y_spd around the call).
bool TstHoles2(EnemyWorld& w) {
  if (w.disabLeftright) return false;
  if (UndBot2(w) != kAttrFullHole) return false;
  if (w.undPlr[kUndBot + 3] == kAttrFullHole)
    MvPR(w, w.plr, 0xc);
  else if (w.undPlr[kUndBot + 1] == kAttrFullHole)
    MvPL(w, w.plr, 0xc);
  else
    return false;
  if (!w.fallFlg) {
    MakeFall2(w);
  } else {
    const int16_t spd = w.plrYSpd;
    MakeFall2(w);
    w.plrYSpd = static_cast<int16_t>(spd - 1);
  }
  return true;
}

// tst_teeter (DETECT.S): the player is standing at a
// platform edge and should start teetering. The cell under
// the feet centre selects the case: full_safe looks for an
// ignore/water cell to either side; the half-safe and
// half-water cells look on their open side only. Each hit
// slides the player by his in-cell phase and enters the
// matching teet tail.
bool TstTeeter(EnemyWorld& w) {
  const int a = UndBot2(w);
  if (a == kAttrFullSafe) {
    const int r = w.undPlr[kUndBot + 3];
    if (r == kAttrIgnore || r == kAttrFullWater) {
      DetGetFeetX(w);
      MvPL(w, w.plr, w.feetXP1);
      return Teet1(w);
    }
    const int l = w.undPlr[kUndBot + 1];
    if (l == kAttrIgnore || l == kAttrFullWater) {
      DetGetFeetX(w);
      MvPR(w, w.plr, w.feetXP1 ^ 0xf);
      return Teet2(w);
    }
    return false;
  }
  if (a == kAttrLhlfSafe || a == kAttrRhlfWater) {
    // .tst2: open side is right (+3).
    const int r = w.undPlr[kUndBot + 3];
    if (r != kAttrIgnore && r != kAttrFullWater) return false;
    DetGetFeetX(w);
    MvPL(w, w.plr, w.feetXP1 + 8);
    return Teet1(w);
  }
  if (a == kAttrRhlfSafe || a == kAttrLhlfWater) {
    // .tst3: open side is left (+1).
    const int l = w.undPlr[kUndBot + 1];
    if (l != kAttrIgnore && l != kAttrFullWater) return false;
    DetGetFeetX(w);
    MvPR(w, w.plr, (w.feetXP1 ^ 0xf) + 8);
    return Teet2(w);
  }
  return false;
}

// tst_s2s_* (DETECT.S): read back the block bits
// plr_2_nme_body planted in object i's stat1 (the sprite-to-
// sprite contact directions).
bool TstS2sLeft(EnemyWorld& w, int i) {
  return HiBit(w.ob.stat1[i], obstat1::BlockLeft);
}
bool TstS2sRight(EnemyWorld& w, int i) {
  return HiBit(w.ob.stat1[i], obstat1::BlockRight);
}
bool TstS2sUp(EnemyWorld& w, int i) {
  return HiBit(w.ob.stat1[i], obstat1::BlockUp);
}
bool TstS2sDn(EnemyWorld& w, int i) {
  return HiBit(w.ob.stat1[i], obstat1::BlockDown);
}

// test_4_plr (NMES.S): is the player standing on object i?
// X ranges (get_x) must overlap — the object's range widens
// by 8px each side while the player is running — and the
// player's y bottom band (y2-8 .. y2) must meet the object's
// y range.
bool Test4Plr(EnemyWorld& w, int i) {
  int px1, px2, ox1, ox2;
  GetX(w, w.plr, px1, px2);
  GetX(w, i, ox1, ox2);
  if (w.runFlg) {
    ox1 -= 8;
    ox2 += 8;
  }
  if (px1 > ox2) return false;
  if (px2 < ox1) return false;
  int py1, py2, oy1, oy2;
  GetY(w, w.plr, py1, py2);
  const int bandLo = py2 - 8;
  const int bandHi = py2;
  GetY(w, i, oy1, oy2);
  if (bandHi < oy1) return false;
  if (bandLo > oy2) return false;
  return true;
}

// tst_platform (GAME.S): find a lift object (stat1 Lift
// bit) whose box (get_xy) meets the player's body box —
// with the player's y range taken as the 8px band under
// ypos-4 (absolute-valued, like the source). The first
// match becomes the player's carrier.
bool TstPlatform(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int p = w.plr;
  {
    int bx1, bx2;
    GetX(w, p, bx1, bx2);
    w.pBodX1 = static_cast<int16_t>(bx1);
    w.pBodX2 = static_cast<int16_t>(bx2);
  }
  int d4 = ob.ypos[p] - 4 - 0x80;
  if (d4 < 0) d4 = -d4;
  w.pBodY1 = static_cast<int16_t>(d4);
  w.pBodY2 = static_cast<int16_t>(d4 + 8);
  for (int s = kMaxObjects - 1; s >= 0; --s) {
    if (!HiBit(ob.stat[s], obstat::On)) continue;
    if (!HiBit(ob.stat1[s], obstat1::Lift)) continue;
    int x1, x2, y1, y2;
    GetXY(w, s, x1, x2, y1, y2);
    if (x1 > w.pBodX2) continue;
    if (x2 < w.pBodX1) continue;
    if (y1 > w.pBodY2) continue;
    if (y2 < w.pBodY1) continue;
    SetHiBit(ob.stat1[s], obstat1::Carry, true);
    w.onLift = true;  // st on_lift
    return true;
  }
  return false;
}

// ---------------------------------------------------------------------
// Damage.
// ---------------------------------------------------------------------

namespace {
// nme_hit_vals (DETECT.S): the damage an enemy's strike
// costs the player, indexed by -hitval - 4 (hitval is the
// enemy record's negative detection id). The top two bits
// are the block class: 0 = unblockable, $40 = half damage
// when blocked facing, $80 = quarter, $c0 = fully blocked.
constexpr uint8_t kNmeHitVals[34] = {
    12 + 0x40, 8 + 0x40, 10 + 0x40, 4 + 0xc0, 6 + 0xc0,
    4 + 0xc0,  8 + 0x40, 10 + 0xc0, 4 + 0x40, 6 + 0xc0,
    6 + 0xc0,  16,       6,         8,        57,
    10 + 0x40, 6 + 0xc0, 6 + 0x40,  6 + 0xc0, 6,
    6,         12,       12,        8 + 0xc0, 12 + 0xc0,
    14,        4,        8,         10,       8,
    8,         8,        14,        8 + 0x40};

// dnrg (DETECT.S): apply damage d7 to enemy i and run the
// shared tail. During the chopper fight (chop_freak) every
// hit does 2; in boss fights damage halves. A kill plays
// dieyell, sets obdead and turns the object off via
// turn_ob_off — note ob_tmp5 (the last-hit damage) is only
// stored on the SURVIVING path. The tail always refreshes
// the nme_energy HUD fields.
bool Dnrg(EnemyWorld& w, int i, int dmgByte) {
  Objects& ob = w.ob;
  uint8_t d7 = static_cast<uint8_t>(dmgByte);
  if (w.chopFreak != 0)
    d7 = 2;
  else if (w.bossOn)
    d7 = static_cast<uint8_t>(d7 >> 1);
  // super_punch equ 0: no super-punch scaling in the ship.
  if (d7 >= ob.nrg[i]) {
    SetSfx(w, kSfxDieYell);
    SetHiBit(ob.stat[i], obstat::Dead, true);
    ob.nrg[i] = 0;
    TurnObOff(w, i);
  } else {
    ob.tmp5[i] = static_cast<uint16_t>(
        (ob.tmp5[i] & 0x00ff) | (static_cast<uint16_t>(d7) << 8));
    ob.nrg[i] = static_cast<uint8_t>(ob.nrg[i] - d7);
  }
  // .sn
  w.nmeEnergy = ob.nrg[i];
  if (w.lastNrgOb != i) {
    w.lastNrgOb = static_cast<int16_t>(i);
    w.lastNrgType = ob.type[i];
    w.setNmeNrg = 0xff;
  }
  return true;
}
}  // namespace

// sub_nme_nrg (DETECT.S): price the player's current attack
// (attack_flg) against enemy i. The super-kick test (11)
// runs BEFORE the blocked test. Damage by attack: super
// kick 16, jump kick (-1) 8, knife slash (-2) 10, bulldozer
// (-3) 8, jabs (<4) 3, super punch (4) 8, backhand (5) 8,
// kick lo (8) 4, kick hi (9) 8, roundhouse (10) 8. Anything
// else — and a blocked enemy — returns "no" (no damage).
bool SubNmeNrg(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  const int8_t atk = static_cast<int8_t>(w.attackFlg);
  if (atk == 11) return Dnrg(w, i, 16);  // super kick
  if (LoBit(ob.stat1[i], obstat1_a::Blocked)) return false;
  int dmg;
  if (atk == -1)
    dmg = 8;  // jump kick
  else if (atk == -2)
    dmg = 10;  // knife slash (DETECT.S .knife_slash)
  else if (atk == -3)
    dmg = 8;  // bulldozer
  else if (atk < 4)
    dmg = 3;  // jabs
  else if (atk == 4)
    dmg = 8;  // super punch
  else if (atk == 5)
    dmg = 8;  // backhand
  else if (atk == 8)
    dmg = 4;  // kick lo
  else if (atk == 9)
    dmg = 8;  // kick hi
  else if (atk == 10)
    dmg = 8;  // roundhouse
  else
    return false;
  return Dnrg(w, i, dmg);
}

// sub_nme_nrg1 (DETECT.S): fixed-damage entry — straight
// into dnrg, no blocked test. (The shipped projectiles
// pass 8; the port's bullet tuning passes more.)
bool SubNmeNrg1(EnemyWorld& w, int i, int dmg) {
  return Dnrg(w, i, dmg);
}

// sub_p_nrg (DETECT.S): an enemy (object i, the attacker)
// has hit the player — price it from the attacker's record
// hitval through nme_hit_vals and apply the blocking rules.
// lose_energy equ 0, so the energy pre-check is inert.
// Level 2 (the river) ignores blocking entirely. Otherwise:
// not blocking -> full hit; blocking but not facing the
// attacker -> full hit (nf_flg set); facing and blocking ->
// the hit's block class decides (0 full, $40 half, $80
// quarter, $c0 nothing). Returns sub_plr_nrg's result, or
// "no" for a fully blocked hit / a detect_eor debug world.
bool SubPNrg(EnemyWorld& w, int i) {
  if (w.detectEor != 0) return false;
  Objects& ob = w.ob;
  const int id = LoByte(ob.stat2[i]) & 0xf;
  const NmeRecord& rec = w.nme[id];
  const int16_t hitval =
      static_cast<int16_t>(rec.Word(nme_rec::kHitVal));
  const int idx = -hitval - 4;
  // The source indexes the table unchecked; the port guards
  // the read (values in play are -4..-37) without changing
  // any in-range behaviour.
  const uint8_t val =
      (idx >= 0 && idx < 34) ? kNmeHitVals[idx] : 0;
  uint8_t d7 = val;
  if (idx == 30 && w.batsOn) d7 = kMaxNrg + 1;  // bats hit
  const int blockFlag = d7 & 0xc0;
  d7 = static_cast<uint8_t>(d7 & 0x3f);
  w.nfFlg = 0;
  // Avalanche head (ndt_15, idx 14): the original's 57 is
  // max health (56) + 1 — contact kills outright. The
  // port's Easy/Story health tiers (112/168) would let
  // Gabe survive under the wall while it rolls on
  // (Tyler, 2026-12-04: white screen, Gabe not dead), so
  // the head stays lethal at every difficulty.
  if (idx == 14) return SubPlrNrg(w, 255);
  if (w.levnum == 2) return SubPlrNrg(w, d7);
  if (!(w.gabeAction & kCbGabeBlock)) return SubPlrNrg(w, d7);
  if (!PFacing(w, i)) {
    w.nfFlg = 0xff;
    return SubPlrNrg(w, d7);
  }
  switch (blockFlag) {
    case 0:
      w.nfFlg = 0xff;
      return SubPlrNrg(w, d7);
    case 0x40:
      return SubPlrNrg(w, d7 >> 1);
    case 0x80:
      return SubPlrNrg(w, d7 >> 2);
    default:  // $c0: blocked solid — the hit is zeroed
      return false;
  }
}

// set_deadly (DETECT.S): a deadly contact with object i —
// damage the player (d7 from the caller), then knock him
// into the ouch jump away from the object's facing. No
// routine in the package calls this; it is ported as found.
bool SetDeadly(EnemyWorld& w, int i, int dmg) {
  SubPlrNrg(w, dmg);
  if (!HiBit(w.ob.stat[i], obstat::XFlip)) return SetOuchLft(w);
  return SetOuchRte(w);
}

// set_ouch_lft / set_ouch_rte (DETECT.S): the ouch knockback
// direction flags, then the shared so2 tail — the mj2 jump
// with a fresh jump_dex.
bool SetOuchLft(EnemyWorld& w) {
  w.ouchLeft = 0xff;
  w.ouchRight = 0;
  Mj2(w);
  w.jumpDex = 0;
  return true;
}
bool SetOuchRte(EnemyWorld& w) {
  w.ouchLeft = 0;
  w.ouchRight = 0xff;
  Mj2(w);
  w.jumpDex = 0;
  return true;
}

// ---------------------------------------------------------------------
// Sprite vs sprite.
// ---------------------------------------------------------------------

namespace {
// The on-screen window test shared by the three loops: an
// object further than $82..$178 from map_x_p is skipped.
bool InWindow(const EnemyWorld& w, int i) {
  const int rel = w.ob.xpos[i] - w.mapXP;
  // Wide mode (sweep D1, 2026-12-05): player hits,
  // body contact, and pickups run across the full
  // wide view; the classic window left the strip
  // past screen 248 dead.
  return rel > 0x82 && rel < 0x178 + (w.WideGameplay() ? 144 : 0);
}
}  // namespace

// stopplrright (DETECT.S): the player is stopped on his
// right by enemy nme — the enemy gets BlockLeft, the player
// BlockRight (the bits name the side that is blocked).
void StopPlrRight(EnemyWorld& w, int nme) {
  SetHiBit(w.ob.stat1[nme], obstat1::BlockLeft, true);
  SetHiBit(w.ob.stat1[w.plr], obstat1::BlockRight, true);
}
// stopplrleft (DETECT.S).
void StopPlrLeft(EnemyWorld& w, int nme) {
  SetHiBit(w.ob.stat1[nme], obstat1::BlockRight, true);
  SetHiBit(w.ob.stat1[w.plr], obstat1::BlockLeft, true);
}
// stopplrup (DETECT.S): the player is stopped from above.
void StopPlrUp(EnemyWorld& w, int nme) {
  SetHiBit(w.ob.stat1[nme], obstat1::BlockDown, true);
  SetHiBit(w.ob.stat1[w.plr], obstat1::BlockUp, true);
}
// stopplrdown (DETECT.S): the player is stopped from below.
void StopPlrDown(EnemyWorld& w, int nme) {
  SetHiBit(w.ob.stat1[nme], obstat1::BlockUp, true);
  SetHiBit(w.ob.stat1[w.plr], obstat1::BlockDown, true);
}

// plr_2_nme_body (DETECT.S): body contact between the player
// and every other object. Clears all block bits first (plus
// a stray write — see below), stores the player's body box
// and feet-z band, then per object: pickups register
// on_pickup; solid objects stop the player on the side they
// overlap (up/down by z, left/right by x), gated by a
// narrowed z test.
void Plr2NmeBody(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int p = w.plr;
  for (int s = 0; s < kMaxObjects; ++s)
    ob.stat1[s] = static_cast<uint16_t>(ob.stat1[s] & 0x0fff);
  w.onPickup = 0;
  {
    int bx1, bx2, by1, by2;
    GetPlrBodyXY(w, bx1, bx2, by1, by2);
    w.pBodX1 = static_cast<int16_t>(bx1);
    w.pBodX2 = static_cast<int16_t>(bx2);
    w.pBodY1 = static_cast<int16_t>(by1);
    w.pBodY2 = static_cast<int16_t>(by2);
  }
  int pz1, pz2;
  GetFeetZ(w, p, pz1, pz2);
  w.pFeetZ1 = static_cast<int16_t>(pz1);
  w.pFeetZ2 = static_cast<int16_t>(pz2);
  for (int s = kMaxObjects - 1; s >= 0; --s) {  // original scans 15->0
    if (s == p) continue;
    if (!HiBit(ob.stat[s], obstat::On)) continue;
    const uint8_t type = ob.type[s];
    const bool isPickup =
        type == static_cast<uint8_t>(ActorType::GunPickup) ||
        type == static_cast<uint8_t>(ActorType::KnifePickup);
    if (!isPickup && LoBit(ob.stat1[s], obstat1_a::NoTect)) continue;
    int nx1, nx2, ny1, ny2;
    GetNmeBodyXY(w, s, nx1, nx2, ny1, ny2);
    if (!InWindow(w, s)) continue;
    if (nx2 < w.pBodX1) continue;
    if (nx1 > w.pBodX2) continue;
    int z1, z2;
    GetFeetZ(w, s, z1, z2);
    if (z2 < w.pFeetZ1) continue;
    if (z1 > w.pFeetZ2) continue;
    if (isPickup) {
      if (type == static_cast<uint8_t>(ActorType::GunPickup) &&
          w.gotGun)
        continue;
      if (type == static_cast<uint8_t>(ActorType::KnifePickup) &&
          w.gotKnife)
        continue;
      w.onPickup = 0xff;
      w.pickupObx = ob.xpos[s];
      w.pickupOby = ob.ypos[s];
      w.pickupType = type;
      continue;
    }
    // .ztest: above/below stops, by the un-narrowed band.
    if (z1 < w.pFeetZ1)
      StopPlrUp(w, s);
    else if (z2 > w.pFeetZ2)
      StopPlrDown(w, s);
    else
      StopPlrUp(w, s);  // .ov1 falls into .bot
    // .zt2: narrow the enemy band by 3 and re-test.
    z1 += 3;
    z2 -= 3;
    if (z1 < w.pFeetZ1) continue;
    if (z2 > w.pFeetZ2) continue;
    if (nx2 > w.pBodX2) {
      StopPlrRight(w, s);
    } else if (nx1 < w.pBodX1) {
      StopPlrLeft(w, s);
    } else {
      // Fully inside in x: the source falls through into
      // stopplrright. Kept.
      StopPlrRight(w, s);
    }
  }
}

// plr_2_nme_hit (DETECT.S): the player's strike box against
// every enemy. A landed hit marks the enemy (hitdn $40 in
// its record, obhit, tmp4 low = 4), prices it through
// sub_nme_nrg, and — only when that said yes — sets obouch
// and the XHit facing; the punch/kick bookkeeping and the
// head/body split (tmp4 high byte) follow attack_flg:
// head for <= 9 or > 11 (signed), body for 8, 10, 11.
void Plr2NmeHit(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int p = w.plr;
  int hx1, hx2, hy1, hy2;
  if (!GetPlrHitXY(w, hx1, hx2, hy1, hy2)) return;
  w.pHitX1 = static_cast<int16_t>(hx1);
  w.pHitX2 = static_cast<int16_t>(hx2);
  w.pHitY1 = static_cast<int16_t>(hy1);
  w.pHitY2 = static_cast<int16_t>(hy2);
  {
    int bx1, bx2;
    GetPlrBodyX(w, bx1, bx2);
    w.pBodX1 = static_cast<int16_t>(bx1);
    w.pBodX2 = static_cast<int16_t>(bx2);
  }
  int pz1, pz2;
  GetFeetZ(w, p, pz1, pz2);
  w.pFeetZ1 = static_cast<int16_t>(pz1);
  w.pFeetZ2 = static_cast<int16_t>(pz2);
  for (int s = kMaxObjects - 1; s >= 0; --s) {  // original scans 15->0
    if (s == p) continue;
    if (!HiBit(ob.stat[s], obstat::On)) continue;
    if (LoBit(ob.stat1[s], obstat1_a::NoTect)) continue;
    if (LoBit(ob.stat1[s], obstat1_a::Ignore)) continue;
    if (LoBit(ob.stat1[s], obstat1_a::InvulSpe)) continue;
    if (HiBit(ob.stat1[s], obstat1::Hit)) continue;
    if (HiBit(ob.stat1[s], obstat1::Invul)) continue;
    if (static_cast<uint8_t>(w.punchkickDex) > 4) continue;
    int z1, z2;
    GetFeetZ(w, s, z1, z2);
    if (z2 < w.pFeetZ1) continue;
    if (z1 > w.pFeetZ2) continue;
    int nx1, nx2, ny1, ny2;
    GetNmeBodyXY(w, s, nx1, nx2, ny1, ny2);
    if (w.chopFreak != 0) {
      const int dx = w.mapXP + w.pixXB;
      const int dy = w.mapYP - w.pixYB;
      nx1 += dx;
      nx2 += dx;
      ny1 += dy;
      ny2 += dy;
    }
    if (nx2 < w.pHitX1) continue;
    if (nx1 > w.pHitX2) continue;
    if (ny2 < w.pHitY1) continue;
    if (ny1 > w.pHitY2) continue;
    // .hit: the strike lands.
    ob.tmp4[s] = static_cast<uint16_t>(
        (ob.tmp4[s] & 0xff00) | 4);  // ob_tmp4a = 4
    NmeRecord& rec = NmeDataFor(w, s);
    rec.SetByte(nme_rec::kHitDn, kNmeHitClr);
    SetHiBit(ob.stat1[s], obstat1::Hit, true);
    if (SubNmeNrg(w, s))
      SetHiBit(ob.stat[s], obstat::Ouch, true);
    SetLoBit(ob.stat[s], obstat_a::XHit, !WhichSide(w, s));
    if (w.gabeAction & kCbGabePunch) {
      w.plrPunching = 8;
      w.plrKicking = 0;
    } else if (w.gabeAction & kCbGabeKick) {
      w.plrKicking = 0xff;
      w.plrPunching = 0;
      if (static_cast<int8_t>(w.attackFlg) == -1) {
        // Jump kick: clear the player's own strike box.
        w.disabTect = true;
        NmeDetEndD0(w, p);
      }
    }
    const int8_t atk = static_cast<int8_t>(w.attackFlg);
    const bool body = atk == 8 || atk == 10 || atk == 11;
    ob.tmp4[s] = static_cast<uint16_t>(
        (ob.tmp4[s] & 0x00ff) | (body ? 0xff00 : 0x0000));
  }
}

// nme_2_plr_hit (DETECT.S): enemy strike boxes against the
// player. The player is untouchable while already hit/ouch,
// throwing, on a campfire, climbing on/off, ladder-falling,
// teetering at -2, or invincible (except on level 2, and on
// level 10 while the bats are on). The FIRST hit lands and
// the routine returns: the player takes obhit, his strike
// box and punch state are cleared, the projectile that hit
// is retired by type (bullet2 has a ladder special case),
// sub_p_nrg prices it, and the wham/ouch state is set —
// with the head/body split written, as in the source, to
// object slot 0's tmp4 rather than the player's.
void Nme2PlrHit(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int p = w.plr;
  {
    int bx1, bx2, by1, by2;
    GetPlrBodyXY(w, bx1, bx2, by1, by2);
    w.pBodX1 = static_cast<int16_t>(bx1);
    w.pBodX2 = static_cast<int16_t>(bx2);
    w.pBodY1 = static_cast<int16_t>(by1);
    w.pBodY2 = static_cast<int16_t>(by2);
  }
  int pz1, pz2;
  GetFeetZ(w, p, pz1, pz2);
  w.pFeetZ1 = static_cast<int16_t>(pz1);
  w.pFeetZ2 = static_cast<int16_t>(pz2);
  if (HiBit(ob.stat1[p], obstat1::Hit)) return;
  if (HiBit(ob.stat[p], obstat::Ouch)) return;
  if (w.throwFlg) return;
  if (w.campfireOn) return;
  if (w.climbOffLadd) return;
  if (w.climbOnLadd) return;
  if (w.ladderFall) return;
  if (static_cast<int8_t>(w.teeterFlg) == -2) return;
  if (w.levnum != 2 && !(w.levnum == 10 && w.batsOn)) {
    if (w.invincible) return;
  }
  for (int s = kMaxObjects - 1; s >= 0; --s) {  // original scans 15->0
    if (s == p) continue;
    if (!HiBit(ob.stat[s], obstat::On)) continue;
    if (LoBit(ob.stat1[s], obstat1_a::NoTect)) continue;
    const uint8_t type = ob.type[s];
    if (type == static_cast<uint8_t>(ActorType::Knife)) continue;
    if (type == static_cast<uint8_t>(ActorType::Bullet1)) continue;
    if (!LoBit(ob.stat2[s], obstat2_a::ZTect)) {
      int z1, z2;
      GetFeetZ(w, s, z1, z2);
      if (z2 < w.pFeetZ1) continue;
      if (z1 > w.pFeetZ2) continue;
    }
    int hx1, hx2, hy1, hy2;
    if (!GetNmeHitXY(w, s, hx1, hx2, hy1, hy2)) continue;
    if (hx2 < w.pBodX1) continue;
    if (hx1 > w.pBodX2) continue;
    if (hy2 < w.pBodY1) continue;
    if (hy1 > w.pBodY2) continue;
    // .hitnme
    SetHiBit(ob.stat1[p], obstat1::Hit, true);
    ClrPunch(w);
    NmeDetEndD0(w, p);  // plrdet_end
    w.attackFlg = 0;
    ob.tmp4[p] = 0;
    ob.tmp5[p] = 0;
    ob.tmp6[p] = 0;
    // Retire the hitter by type.
    bool skipDamage = false;
    if (type == static_cast<uint8_t>(ActorType::Knife2) ||
        type == static_cast<uint8_t>(ActorType::Bullet3)) {
      SetHiBit(ob.stat[s], obstat::On, false);
    } else if (type == static_cast<uint8_t>(ActorType::Bullet2)) {
      if (w.levnum == 13) {
        SetHiBit(ob.stat[s], obstat::On, false);
      } else if (w.onLaddFlg) {
        SetHiBit(ob.stat[s], obstat::On, false);
      } else {
        // Not on a ladder: the hit state above stands but
        // the damage sequence is skipped entirely.
        skipDamage = true;
      }
    }
    if (skipDamage) continue;
    // .subp
    bool wham;
    if (SubPNrg(w, s))
      wham = true;
    else if (w.fallFlg)
      wham = true;
    else if (!w.jumpFlg)
      wham = false;
    else
      wham = true;
    if (wham) {
      ob.tmp5[p] = static_cast<uint16_t>(
          (ob.tmp5[p] & 0xff00) | 1);  // ob_tmp5a = 1
      ob.tmp6[p] = 0;
    }
    SetLoBit(ob.stat[p], obstat_a::XHit, !WhichSide(w, s));
    SetHiBit(ob.stat[p], obstat::Ouch, true);
    // .nmehit: retire the enemy's strike box (tectx is
    // written twice in the source; tecty is left alone).
    ob.tectx[s] = -1;
    ob.tectw[s] = static_cast<int8_t>(-1);
    ob.tecth[s] = static_cast<int8_t>(-1);
    ob.tectx[s] = -1;
    NmeDetEndD0(w, p);
    ob.tmp4[p] = static_cast<uint16_t>(
        (ob.tmp4[p] & 0xff00) | 2);  // ob_tmp4a = 2
    ob.tmp5[p] = static_cast<uint16_t>(
        (ob.tmp5[p] & 0x00ff) | (8 << 8));  // ob_tmp5 = 8
    // Head or body: compare the hit's top (plus half the
    // player's y offset) against the body top. The source
    // reloads obtmp456 WITHOUT the +d0, so this write lands
    // on slot 0 — in practice the player IS slot 0.
    const int d6 = static_cast<uint8_t>(ob.yoff[p]) >> 1;
    const int d4 = hy1 + d6 - 0x20;
    if (d4 > w.pBodY1)
      ob.tmp4[0] = static_cast<uint16_t>(ob.tmp4[0] & 0x00ff);
    else
      ob.tmp4[0] = static_cast<uint16_t>(
          (ob.tmp4[0] & 0x00ff) | 0xff00);
    return;
  }
}

// prj_2_nme_hit (DETECT.S): the player's own projectiles
// (bullet1, knife) against every enemy. Each live projectile
// becomes the "player" of a nested test (tstit): its body
// box and feet-z band go into the p_* scratch, and the first
// enemy it meets takes projectile damage via sub_nme_nrg1
// (whose result the source ignores — the ouch is set
// regardless), after which the projectile is consumed.
void Prj2NmeHit(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int p = w.plr;
  for (int j = kMaxObjects - 1; j >= 0; --j) {  // original scans 15->0
    if (!HiBit(ob.stat[j], obstat::On)) continue;
    const uint8_t jtype = ob.type[j];
    if (jtype != static_cast<uint8_t>(ActorType::Bullet1) &&
        jtype != static_cast<uint8_t>(ActorType::Knife))
      continue;
    // tstit
    w.nmeObnum = static_cast<int16_t>(j);
    {
      int bx1, bx2, by1, by2;
      GetNmeBodyXY(w, j, bx1, bx2, by1, by2);
      w.pBodX1 = static_cast<int16_t>(bx1);
      w.pBodX2 = static_cast<int16_t>(bx2);
      w.pBodY1 = static_cast<int16_t>(by1);
      w.pBodY2 = static_cast<int16_t>(by2);
    }
    if (!InWindow(w, j)) continue;
    int jz1, jz2;
    GetFeetZ(w, j, jz1, jz2);
    w.pFeetZ1 = static_cast<int16_t>(jz1);
    w.pFeetZ2 = static_cast<int16_t>(jz2);
    for (int s = kMaxObjects - 1; s >= 0; --s) {  // original scans 15->0
      if (s == j) continue;
      if (s == p) continue;
      if (!HiBit(ob.stat[s], obstat::On)) continue;
      if (LoBit(ob.stat1[s], obstat1_a::NoTect)) continue;
      if (HiBit(ob.stat1[s], obstat1::Hit)) continue;
      if (HiBit(ob.stat1[s], obstat1::Invul)) continue;
      if (LoBit(ob.stat1[s], obstat1_a::IsProj)) continue;
      const uint8_t type = ob.type[s];
      if (type == static_cast<uint8_t>(ActorType::Bullet1)) continue;
      if (type == static_cast<uint8_t>(ActorType::Knife)) continue;
      if (type == static_cast<uint8_t>(ActorType::GunPickup)) continue;
      if (type == static_cast<uint8_t>(ActorType::KnifePickup))
        continue;
      if (w.chopFreak == 0) {
        int z1, z2;
        GetFeetZ(w, s, z1, z2);
        if (z2 < w.pFeetZ1) continue;
        if (z1 > w.pFeetZ2) continue;
      }
      int nx1, nx2, ny1, ny2;
      GetNmeBodyXY(w, s, nx1, nx2, ny1, ny2);
      if (w.chopFreak != 0) {
        const int dx = w.mapXP + w.pixXB;
        const int dy = w.mapYP - w.pixYB;
        nx1 += dx;
        nx2 += dx;
        ny1 += dy;
        ny2 += dy;
      }
      if (nx2 < w.pBodX1) continue;
      if (nx1 > w.pBodX2) continue;
      if (ny2 < w.pBodY1) continue;
      if (ny1 > w.pBodY2) continue;
      // .tshit
      ob.tmp4[s] = static_cast<uint16_t>(
          (ob.tmp4[s] & 0xff00) | 4);  // ob_tmp4a = 4
      NmeRecord& rec = NmeDataFor(w, s);
      rec.SetByte(nme_rec::kHitDn, kNmeHitClr);
      SetHiBit(ob.stat1[s], obstat1::Hit, true);
      // Port tuning (Tyler, 2026-12-04): the gun's limited ammo
      // should count — bullets do 16 (double the shipped 8), and
      // 32 on Story. The thrown knife does the shipped 8,
      // doubled to 16 on Story against regular enemies
      // (bosses keep 8; Dnrg halves it from there).
      const int prjDmg =
          jtype == static_cast<uint8_t>(ActorType::Bullet1)
              ? (w.difficulty == 2 ? 32 : 16)
              : ((w.difficulty == 2 && !w.bossOn && w.chopFreak == 0)
                     ? 16
                     : 8);
      SubNmeNrg1(w, s, prjDmg);  // result ignored, as shipped
      SetLoBit(ob.stat[s], obstat_a::XHit, !WhichSide(w, s));
      SetHiBit(ob.stat[s], obstat::Ouch, true);
      ob.stat[j] = 0;
      ob.stat1[j] = 0;
      break;  // .nxt: continue the outer projectile loop
    }
  }
}

// =====================================================================
// GAME.S climbing, edges, and special states (agent batch).
//
// The ladder / hand-over-hand / teeter / campfire / water-death /
// bulldozer chains and the whole plr_hurt state machine. Faithful
// register-level port in the style of the rest of this file: named
// constants with source refs, original bugs preserved and noted.
//
// Source: GAME.S (Cliffhanger_Sega_Genesis_Project_Package). The
// `standard` routine is used by the original as a subroutine whose
// rts also pops the *caller's* frame when reached with `bmi standard`
// from a bsr-called sub-block (climb_diag's .cdd/.cud, climb_dna);
// here those sub-blocks call Standard(w) and return, and the outer
// wrapper performs climb_spd's second pass, which is exactly the
// observable behaviour. In bra-entered routines (climb_updn) the
// branch is a plain exit.
// =====================================================================

namespace {

// Frame numbers (CLIFHANG.S equates not already defined above).
inline constexpr int kBlockStndFrm = 37;   // block_stnd_frm
inline constexpr int kBlockCrchFrm = 39;   // block_crch_frm
inline constexpr int kFaceHitFrm = 41;     // face_hit_frm
inline constexpr int kBodyHitFrm = 42;     // body_hit_frm
inline constexpr int kWhamFrm = 43;        // wham_frm
inline constexpr int kClimbShuf1Frm = 53;  // climb_shuf1_frm
inline constexpr int kClimbShuf2Frm = 54;  // climb_shuf2_frm
inline constexpr int kClimbGetoffFrm = 55; // climb_getoff
inline constexpr int kClimbGetonFrm = 58;  // climb_geton
inline constexpr int kDangleFrm = 86;      // dangle_frm

// gabe_action bits not already defined above (CLIFHANG.S).
inline constexpr int kGabeBlockBit = 128;  // gabe_block
inline constexpr int kGabeHurtBit = 256;   // gabe_hurt
inline constexpr int kGabeEdgeBit = 2048;  // gabe_edge
inline constexpr int kGabeHangBit = 8192;  // gabe_hang

// Collision attributes (CLIFHANG.S) and misc equates.
inline constexpr int kFullSafe = 1;      // full_safe
inline constexpr int kFullClimb = 0x13;  // full_climb
inline constexpr int kHandOHand = 0x1e;  // hand_o_hand
inline constexpr int kPlrInvTime = 64;   // plr_inv_time
inline constexpr int kKoXSpd = 1;        // ko_xspd
inline constexpr int kMaxFallSpd = 6;    // max_fall_spd

// Animation sequences (GAME.S dc.b tables; -1 = end where present).
inline constexpr int8_t kBal1Anm[] = {70, 71, 70, 71, 70, 71, -1};  // bal1_anm
inline constexpr int8_t kBal2Anm[] = {73, 74, 73, 74, 73, 74, -1};  // bal2_anm
inline constexpr int8_t kCupAnim[] = {52, 49, 50, 51};              // cup_anim
inline constexpr int8_t kCdnAnim[] = {51, 50, 49, 52};              // cdn_anim
inline constexpr int8_t kCupAnimD[] = {51, 89, 90, 91};             // cup_anim_d
inline constexpr int8_t kCdnAnimD[] = {91, 90, 89, 51};             // cdn_anim_d
inline constexpr int8_t kCswgAnim[] = {92, 86, 93, 53};             // cswg_anim
// cfal_anim: the source table is 7 bytes followed by `even`, so the
// original can read the alignment pad byte at index 7 (climb_fall
// checks dex != 7 before falling through, so index 7 is only read if
// cfall_anim is called again with dex already 7). Modelled as 0.
inline constexpr int8_t kCfalAnim[] = {86, 87, 86, 87, 86, 87, 88, 0};
inline constexpr int8_t kCampfireAnm[] = {97, 97, 98, 99};  // campfire_anm
// hoh_ymod: hand-over-hand drop distance by feet phase (GAME.S).
inline constexpr int8_t kHohYmod[] = {11, 10, 9, 8, 7, 10, 9, 8,
                                      7,  10, 9, 8, 10, 10, 10, 7};

// mod_feet2 + mod_feet3 + get_feet_x (GAME.S): set the player's feet
// plane to an explicit value and recompute the sub-tile phases.
void ModFeet2(EnemyWorld& w, int v) {
  Objects& ob = w.ob;
  const int i = w.plr;
  ob.feet[i] = static_cast<int16_t>(v);
  w.feetYP1 = static_cast<int16_t>(v & 0xf);
  w.feetYP2 = static_cast<int16_t>((v + 8) & 0xf);
  w.feetXP1 = static_cast<int16_t>(ob.xpos[i] & 0xf);
  w.feetXP2 = static_cast<int16_t>((ob.xpos[i] + 8) & 0xf);
}

// gup1 + gua2 (DETECT.S): fill the und grid for an arbitrary anchor
// point, exactly as GetUndPlr does for (xpos, feet). climb_fall's
// floor probe re-anchors the grid below the player.
void FillUndGridAt(EnemyWorld& w, int x, int y) {
  if (w.mapBuff == nullptr || w.detectTab == nullptr ||
      w.mapWideBytes <= 0) {
    for (int k = 0; k < 30; ++k) w.undPlr[k] = 1;  // full_safe
    return;
  }
  int cx = x - 0x10 - 0x80;  // -pxdmod, then gua2's -$80
  if (cx < 0) cx = 0;
  const int colByte = (cx >> 4) << 1;
  int cy = y - 0xc - 0x40 - 0x80;  // -pydmod -$40, then -$80
  if (cy < 0) cy = 0;
  const int row0 = cy >> 4;
  for (int r = 0; r < 6; ++r) {
    for (int c = 0; c < 5; ++c) {
      const int off = (row0 + r) * w.mapWideBytes + colByte + c * 2;
      const uint16_t cell = static_cast<uint16_t>(
          (w.mapBuff[off] << 8) | w.mapBuff[off + 1]);
      w.undPlr[r * 5 + c] = w.detectTab[cell >> 3];
    }
  }
}

// dead_fin (GAME.S): the game-over / lose-a-life bookkeeping. The
// original branches here and never returns; callers in this port run
// it and then return their own tas result. max_lives is 0, so the
// lives decrement is assembled in.
void DeadFin(EnemyWorld& w) {
  // Story difficulty: unlimited lives (Tyler, 2026-12-04) — the
  // life is never spent, so game over never arrives by deaths.
  if (w.difficulty != 2)
    w.lives = static_cast<uint8_t>(w.lives - 1);
  w.nmiPhase = (w.lives == 0) ? 4 : 3;  // 4 = game over, 3 = lose life
  DarkFader(w);
}

// climb_upa (GAME.S): at the top of the ladder, arm the get-off.
void ClimbUpA(EnemyWorld& w) {
  if (w.undPlr[2] != kFullSafe) return;  // und_top+2
  w.climbOffLadd = 0xff;
  w.climbDel = 7;
  w.climbDex = 0;
}

// climb_dna (GAME.S): at the bottom of the ladder, step off onto
// solid ground below, dropping 4px at a time (5 passes).
void ClimbDnA(EnemyWorld& w) {
  const int i = w.plr;
  if (w.undPlr[27] == kFullClimb) return;  // und_bot2+2
  if (w.undPlr[26] == kFullClimb) return;  // und_bot2+1
  if (w.feetXP1 != 0 && w.undPlr[28] == kFullClimb) return;  // +3
  if (w.undPlr[27] != kFullSafe) return;
  int d5 = 4;
  for (;;) {
    if (w.undPlr[22] == kFullSafe) {  // und_bot+2
      w.onLaddFlg = false;
      w.ladderUpdn = 0;
      Standard(w);  // bmi standard: aborts climb_dna (see header note)
      return;
    }
    MvPD(w, i, 4);  // mv_p_d
    ModFeet(w, i);
    GetUndPlr(w, i);
    if (d5-- == 0) return;  // dbra: 5 passes total
  }
}

// climb_up's .cu step (GAME.S): one vertical climb step.
void ClimbUpStep(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  ClimbAnim(w, kCupAnim);
  if (w.climbDel == 0) {
    if (w.climbDex == 1) {
      MvPU2(w, i, 8);  // mv_p_u2
      SetHiBit(ob.stat[i], obstat::XFlip,
               !HiBit(ob.stat[i], obstat::XFlip));  // eor flip
    } else if (w.climbDex == 2) {
      MvPU2(w, i, 8);
    }
  }
  ClimbUpA(w);
}

// climb_up (GAME.S): the button-A second pass repeats the step.
void ClimbUp(EnemyWorld& w) {
  ClimbUpStep(w);
  if (w.climbSpd) ClimbUpStep(w);
}

// climb_dn's .cd step (GAME.S).
void ClimbDnStep(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  ClimbAnim(w, kCdnAnim);
  if (w.climbDel == 0) {
    if (w.climbDex == 0) {
      MvPD2(w, i, 8);  // mv_p_d2
    } else if (w.climbDex == 1) {
      MvPD2(w, i, 8);
      SetHiBit(ob.stat[i], obstat::XFlip,
               !HiBit(ob.stat[i], obstat::XFlip));
    }
  }
  ClimbDnA(w);
}

// climb_dn (GAME.S).
void ClimbDn(EnemyWorld& w) {
  ClimbDnStep(w);
  if (w.climbSpd) ClimbDnStep(w);
}

// climb_updn (GAME.S): straight up/down climb dispatch. Reached by
// bra from climb, so `bmi standard` here is a plain exit.
void ClimbUpDn(EnemyWorld& w) {
  if (w.walkingUp) {
    if (TstClimbUp(w)) {
      Standard(w);
      return;
    }
    ClimbUp(w);
    return;
  }
  if (TstClimbDown(w)) {
    Standard(w);
    return;
  }
  ClimbDn(w);
}

// climb_diag's .cdd step (GAME.S): diagonal climb, down.
void ClimbDiagDown(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (TstClimbDown(w)) {
    Standard(w);  // aborts .cdd; climb_diag's second-pass test follows
    return;
  }
  ClimbDnD(w);
  if (w.climbDel != 0) return;
  if (w.climbDex >= 3) {
    Cflp1(w);
    if (w.walkingLft) {
      MvPL2a(w, i, 8);  // mv_p_l2a
    } else {
      MvPR2a(w, i, 8);  // mv_p_r2a
    }
    return;
  }
  // .1aba: face the walking side. (The cmp #3 after this always
  // returns for dex < 3.)
  SetHiBit(ob.stat[i], obstat::XFlip, w.walkingLft != 0);
}

// climb_diag's .cud step (GAME.S): diagonal climb, up. Note the flip
// sense is INVERTED vs .cdd (original inconsistency, preserved).
void ClimbDiagUp(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (TstClimbUp(w)) {
    Standard(w);
    return;
  }
  ClimbUpD(w);
  if (w.climbDel != 0) return;
  if (w.climbDex == 1) {
    Cflp1(w);
    return;
  }
  SetHiBit(ob.stat[i], obstat::XFlip, w.walkingLft == 0);
  if (w.climbDex != 3) return;
  if (w.walkingLft) {
    MvPL2a(w, i, 8);
  } else {
    MvPR2a(w, i, 8);
  }
}

// climb_diag (GAME.S).
void ClimbDiag(EnemyWorld& w) {
  if (w.walkingUp) {
    ClimbDiagUp(w);
    if (w.climbSpd) ClimbDiagUp(w);
    return;
  }
  ClimbDiagDown(w);
  if (w.climbSpd) ClimbDiagDown(w);
}

// climb_fall (GAME.S): falling after being knocked off a ladder (or
// losing hand-over-hand). ladder_fall -1 = dangle (can re-grab with
// up), -2 = committed fall.
void ClimbFall(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (w.ladderFall != -2) {
    if (!w.climbSpd && !HiBit(ob.stat[i], obstat::Dead)) {
      CfallAnim(w, kCfalAnim);
      if (w.climbDex >= 3 && Joy(w, kJoyUp)) {
        // .ok: re-grab the ladder.
        SetLoBit(ob.stat[i], obstat_a::XHit, false);
        SetHiBit(ob.stat1[i], obstat1::Hit, false);
        SetHiBit(ob.stat[i], obstat::Ouch, false);
        w.ladderFall = 0;
        w.climbDex = 0;
        w.climbDel = 0;
        w.stutter2 = 16;
        w.gabeAction = static_cast<uint16_t>(w.gabeAction & ~kGabeHangBit);
        Standard(w);
        return;
      }
      if (w.climbDex != 7) return;
    }
    // .o1: the dangle gives way.
    w.ladderFall = -2;
    w.climbDex = 0;
    w.climbDel = 0;
    w.fallDex = 0;
    w.plrYSpd = 0;
    w.fallDistance = 0;
    w.fallFrom = ob.ypos[i];
    w.gabeAction = static_cast<uint16_t>(w.gabeAction & ~kGabeHangBit);
    w.gabeAction = static_cast<uint16_t>(w.gabeAction | kGabeFall);
    PlrAnim(w, kDangleFrm + 2);
  }
  // .cf1
  if (static_cast<int8_t>(w.climbDel) < 0) goto okb;
  if (w.climbDel == 0) {
    if (w.fallDistance > 0x40) {
      // .fin: probe for a floor in 0x10 steps below.
      int d7 = 0;
      for (;;) {
        FillUndGridAt(w, ob.xpos[i],
                      static_cast<int16_t>(ob.ypos[i] + d7));
        if (TstCfallDown(w)) {
          w.climbDel = 0xff;  // st.b: next frame goes .okb
          goto okb;
        }
        d7 += 0x10;
        if (d7 == 0x40) break;
      }
      // .nf: no floor nearby — keep falling, unscrolled.
      w.disabScroll = true;
      w.climbDel = 1;
      goto oka;
    }
  } else {
    goto oka;
  }
okb:
  GetUndPlr(w, i);
  if (TstCfallDown(w)) {
    w.ladderFall = 0;
    w.disabScroll = false;
    StopFall(w);
    if (!HiBit(ob.stat[i], obstat::Dead)) {
      SetLoBit(ob.stat[i], obstat_a::XHit, false);
      SetHiBit(ob.stat1[i], obstat1::Hit, false);
    } else {
      SetHiBit(ob.stat[i], obstat::Ouch, true);
    }
    return;
  }
oka:
  if (w.fallDex == 0) {
    w.fallDex = 4;
    if (w.plrYSpd != kMaxFallSpd) w.plrYSpd += 1;
  }
  w.fallDex = static_cast<uint8_t>(w.fallDex - 1);
  MvPD2(w, i, w.plrYSpd);  // mv_plr_dn2
  w.fallDistance = static_cast<int16_t>(w.fallDistance + w.plrYSpd);
}

}  // namespace

// canim2's callers (GAME.S): climb_anim steps at climb_del >= cspd
// (8); swing_anim only at exactly 8 — original asymmetry, preserved.
void ClimbAnim(EnemyWorld& w, const int8_t* seq) {
  w.climbDel = static_cast<uint8_t>(w.climbDel + 1);
  if (w.climbDel < 8) return;
  // canim2
  w.climbDel = 0;
  PlrAnim(w, seq[w.climbDex]);
  w.climbDex = static_cast<uint8_t>(w.climbDex + 1);
  if (!w.ladderSwing) w.climbDex = static_cast<uint8_t>(w.climbDex & 3);
}

void SwingAnim(EnemyWorld& w, const int8_t* seq) {
  w.climbDel = static_cast<uint8_t>(w.climbDel + 1);
  if (w.climbDel != 8) return;
  // canim2
  w.climbDel = 0;
  PlrAnim(w, seq[w.climbDex]);
  w.climbDex = static_cast<uint8_t>(w.climbDex + 1);
  if (!w.ladderSwing) w.climbDex = static_cast<uint8_t>(w.climbDex & 3);
}

// cfall_anim (GAME.S): the fall-off-ladder flail, every 8th frame,
// dex unmasked.
void CfallAnim(EnemyWorld& w, const int8_t* seq) {
  w.climbDel = static_cast<uint8_t>((w.climbDel + 1) & 7);
  if (w.climbDel != 0) return;
  PlrAnim(w, seq[w.climbDex]);
  w.climbDex = static_cast<uint8_t>(w.climbDex + 1);
}

// climb_shuf (GAME.S): the on-ladder shuffle between shuf frames.
void ClimbShuf(EnemyWorld& w) {
  w.climbSdel = static_cast<uint8_t>(w.climbSdel + 1);
  if (w.climbSdel < 8) return;
  w.climbSdel = 0;
  w.climbDex = static_cast<uint8_t>((w.climbDex + 1) & 1);
  PlrAnim(w, w.climbDex == 0 ? kClimbShuf1Frm : kClimbShuf2Frm);
}

// hoh_shuf (GAME.S): hand-over-hand shuffle along the bar.
void HohShuf(EnemyWorld& w) {
  w.climbSdel = static_cast<uint8_t>(w.climbSdel + 1);
  if (w.climbSdel != kHohDela) return;  // 12
  w.climbSdel = 0;
  w.climbDex = static_cast<uint8_t>((w.climbDex + 1) & 3);
  PlrAnim(w, kHohFrm + w.climbDex);
}

// jt_hoh (GAME.S): just-touching hand-over-hand — the player's feet
// brush a hand_o_hand cell (und_mid1+2) and he grabs the bar.
// Returns true (tas yes) when the grab happens.
bool JtHoh(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (w.hohFlg) return false;
  if (!w.tectHoh) return false;
  const int16_t feetTmp = ob.feet[i];  // feet_tmp
  ModFeet(w, i);
  GetUndPlr(w, i);
  ob.feet[i] = feetTmp;  // phases stay from ModFeet, as in the original
  if (w.undPlr[7] != kHandOHand) return false;  // und_mid1+2
  w.hohFlg = 0xff;
  ClrMode1(w);
  PlrAnim(w, kHohFrm);
  MvPD2(w, i, kHohYmod[w.feetYP1T & 0xf]);  // mv_plr_dn2
  ModFeet2(w, static_cast<int16_t>(ob.ypos[i] + 0x14));
  return true;
}

// cflp1 (GAME.S): face the walking side.
void Cflp1(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  SetHiBit(ob.stat[i], obstat::XFlip, w.walkingLft != 0);
}

// sc1/sc2 (GAME.S): select the sideways walk direction set.
void Sc1(EnemyWorld& w) {
  w.walkingRte = 0xff;
  w.walkingLft = 0;
  w.walkingUp = 0;
  w.walkingDn = 0;
}

void Sc2(EnemyWorld& w) {
  w.walkingLft = 0xff;
  w.walkingRte = 0;
  w.walkingUp = 0;
  w.walkingDn = 0;
}

// flip_panim (GAME.S, internal label — no CSV row): re-animate the
// current frame facing the held direction, purely to apply the flip.
void FlipPanim(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (Joy(w, kJoyLeft)) {
    SetHiBit(ob.stat[i], obstat::XFlip, true);
    PlrAnim(w, ob.frm[i]);
  } else if (Joy(w, kJoyRight)) {
    SetHiBit(ob.stat[i], obstat::XFlip, false);
    PlrAnim(w, ob.frm[i]);
  }
}

// keel (GAME.S): the keel-over countdown from a lift edge; while
// falling it runs the extra-jump decay.
void Keel(EnemyWorld& w) {
  if (w.keelFlg) w.keelFlg = static_cast<uint8_t>(w.keelFlg - 1);
  if (w.fallFlg) XJumpD(w);
}

// off_edge (GAME.S): slide off a lift edge at speed 1.
void OffEdge(EnemyWorld& w) {
  const int i = w.plr;
  if (w.edgeLFlg) {
    w.edgeLFlg = static_cast<uint8_t>(w.edgeLFlg - 1);
    MvPL(w, i, 1);  // mv_p_l
    return;
  }
  w.edgeRFlg = static_cast<uint8_t>(w.edgeRFlg - 1);
  MvPR(w, i, 1);  // mv_p_r
}

// set_teeter (GAME.S): enter the edge-teeter. Always tas yes.
bool SetTeeter(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  w.runFlg = 0;
  w.jkicked = 0;
  w.hohFlg = 0;
  w.hohFlgl = 0;
  w.hohFlgr = 0;
  w.xjmpFlg = 0;
  w.punchkickDex = 0;
  w.onLift = false;
  ClrMode1(w);
  w.teeterFlg = 0xff;
  w.gabeAction = static_cast<uint16_t>(w.gabeAction | kGabeEdgeBit);
  w.climbDel = 7;
  w.climbDex = 0;
  SetLoBit(ob.stat[i], obstat_a::Shadow, false);
  EdgeTeeter(w);
  return true;
}

// edge_teeter (GAME.S): balance on the edge; lean into the held
// direction to step back on, or run out of balance frames and fall.
void EdgeTeeter(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (w.teeterFlg == static_cast<uint8_t>(-2)) {
    FallEdge(w);
    return;
  }
  bool ended;
  if (w.teeterSide != 0) {
    // .left
    if (Joy(w, kJoyRight)) goto fin;
    ended = Anim7(w, HiBit(ob.stat[i], obstat::XFlip) ? kBal1Anm
                                                      : kBal2Anm);
  } else {
    // .right
    if (Joy(w, kJoyLeft)) goto fin;
    ended = Anim7(w, HiBit(ob.stat[i], obstat::XFlip) ? kBal2Anm
                                                      : kBal1Anm);
  }
  if (!ended) return;
  // .fall
  w.avaFlg = 0;
  w.avaFlg2 = 0;
  w.teeterFlg = static_cast<uint8_t>(-2);
  w.plrXSpd = 1;
  w.plrYSpd = 0;
  w.fallDex = 0;
  w.gabeAction = static_cast<uint16_t>(w.gabeAction & ~kGabeEdgeBit);
  PlrAnim(w, kFallFrm);
  FallEdge(w);
  return;
fin:
  if (w.teeterSide != 0) {
    MvPR(w, i, 8);  // mv_p_r
  } else {
    MvPL(w, i, 8);  // mv_p_l
  }
  w.teeterFlg = 0;
  w.gabeAction = static_cast<uint16_t>(w.gabeAction & ~kGabeEdgeBit);
  Standard(w);
}

// climb_up_d (GAME.S): diagonal-up climb step.
void ClimbUpD(EnemyWorld& w) {
  const int i = w.plr;
  ClimbAnim(w, kCupAnimD);
  if (w.climbDel == 0) {
    // dex 0/1: the mv_p_u2 calls are commented out in the original.
    if (w.climbDex == 2 || w.climbDex == 3) MvPU2(w, i, 8);
  }
  ClimbUpA(w);
}

// climb_dn_d (GAME.S): diagonal-down climb step.
void ClimbDnD(EnemyWorld& w) {
  const int i = w.plr;
  ClimbAnim(w, kCdnAnimD);
  if (w.climbDel == 0) {
    if (w.climbDex == 0 || w.climbDex == 3) MvPD2(w, i, 8);
  }
  ClimbDnA(w);
}

// climb_swing (GAME.S): swing across a gap on the ladder. The swing
// sequence runs dex 1..4 (canim2 leaves dex unmasked while
// ladder_swing is set); dex 4 ends the swing with a 24px hop.
void ClimbSwing(EnemyWorld& w) {
  const int i = w.plr;
  SwingAnim(w, kCswgAnim);
  if (w.climbDel != 0) return;
  const int dex = w.climbDex;
  if (w.walkingRte) {
    if (dex == 1) {
      MvPL2(w, i, 2);
    } else if (dex == 2) {
      MvPR2(w, i, 4 + 14);
    } else if (dex == 3) {
      MvPL2(w, i, 8);
    } else if (dex == 4) {
      w.ladderSwing = 0;
      MvPR2(w, i, 24);
    }
  } else {
    if (dex == 1) {
      MvPR2(w, i, 2);
    } else if (dex == 2) {
      MvPL2(w, i, 4 + 14);
    } else if (dex == 3) {
      MvPR2(w, i, 8);
    } else if (dex == 4) {
      w.ladderSwing = 0;
      MvPL2(w, i, 24);
    }
  }
}

// climb (GAME.S): the ladder state machine, entered from control()
// while on_ladd_flg is set. Persistent modes (fall / swing / diag /
// updn) run off their counters; otherwise fresh stick input picks
// the next mode.
void Climb(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (w.ladderFall) {
    ClimbFall(w);
    return;
  }
  w.climbSpd = 0;
  if (TstButtonA(w)) w.climbSpd = 0xff;  // spd_climb=1: button A
  if (w.ladderSwing) {
    ClimbSwing(w);
    return;
  }
  if (w.ladderDiag) {
    w.ladderDiag = static_cast<uint8_t>(w.ladderDiag - 1);
    ClimbDiag(w);
    return;
  }
  if (w.ladderUpdn) {
    w.ladderUpdn = static_cast<uint8_t>(w.ladderUpdn - 1);
    ClimbUpDn(w);
    return;
  }
  // .olq1: fresh input.
  if (Joy(w, kJoyUp)) {
    // Chopper-level gate: no climbing up into the arena ceiling.
    if (w.chopFlg && w.chopPhase >= 0 && ob.ypos[i] <= 0x1c0) {
      Standard(w);
      return;
    }
    if (!PLftRte(w)) goto yu;
    if (Joy(w, kJoyLeft)) {
      if (!PlrLftOk(w)) goto yu;
      if (TstClimbLeft(w)) goto yu;
      if (TstClimbUp(w)) goto ll;
    } else {
      if (!PlrRteOk(w)) goto yu;
      if (TstClimbRight(w)) goto yu;
      if (TstClimbUp(w)) goto rr;
    }
    // .ntl: diagonal up.
    w.ladderDiag = 32;  // (cspd*2)*2
    w.walkingUp = 0xff;
    w.walkingDn = 0;
    goto ssulr;
  yu:
    w.ladderUpdn = 32;
    w.walkingUp = 0xff;
    w.walkingDn = 0;
    w.walkingLft = 0;
    w.walkingRte = 0;
    goto c3;
  }
  if (Joy(w, kJoyDown)) {
    if (!PLftRte(w)) goto yd;
    if (Joy(w, kJoyLeft)) {
      if (!PlrLftOk(w)) goto yd;
      if (TstClimbLeft(w)) goto yd;
      if (TstClimbDown(w)) goto ll;
    } else {
      if (!PlrRteOk(w)) goto yd;
      if (TstClimbRight(w)) goto yd;
      if (TstClimbDown(w)) goto rr;
    }
    // .ntr: diagonal down.
    w.ladderDiag = 32;
    w.walkingDn = 0xff;
    w.walkingUp = 0;
    goto ssulr;
  yd:
    w.ladderUpdn = 32;
    w.walkingDn = 0xff;
    w.walkingUp = 0;
    w.walkingLft = 0;
    w.walkingRte = 0;
    goto c3;
  }
  // .2: sideways — swing if button A is held and the way is clear,
  // otherwise walk along the ladder.
  if (!Joy(w, kJoyRight)) goto ol1;
rr:
  if (w.climbSpd && PlrRteOk(w) && !TstSwingRight(w)) {
    SetHiBit(ob.stat[i], obstat::XFlip, false);
    w.ladderSwing = 0xff;
    Sc1(w);
    goto c3;
  }
  if (!w.walkingRte) Sc1(w);
  w.walked = 0xff;
  WalkRte(w);
  return;
ol1:
  if (!Joy(w, kJoyLeft)) {
    Standard(w);
    return;
  }
ll:
  if (w.climbSpd && PlrLftOk(w) && !TstSwingLeft(w)) {
    SetHiBit(ob.stat[i], obstat::XFlip, true);
    w.ladderSwing = 0xff;
    Sc2(w);
    goto c3;
  }
  if (!w.walkingLft) Sc2(w);
  w.walked = 0xff;
  WalkLft(w);
  return;
ssulr:
  if (Joy(w, kJoyLeft)) {
    w.walkingLft = 0xff;
    w.walkingRte = 0;
  } else {
    w.walkingRte = 0xff;
    w.walkingLft = 0;
  }
c3:
  w.climbDel = 5;
  w.climbDex = 0;
}

// climb_on (GAME.S): mount the ladder, sinking 0x10 per anim step.
// Quirk: the sequence ends with climb_dex = 1, not 0.
void ClimbOn(EnemyWorld& w) {
  const int i = w.plr;
  w.climbDel = static_cast<uint8_t>((w.climbDel + 1) & 7);
  if (w.climbDel != 0) return;
  PlrAnim(w, kClimbGetonFrm - w.climbDex);
  MvPD(w, i, 0x10);  // mv_p_d
  w.climbDex = static_cast<uint8_t>(w.climbDex + 1);
  if (w.climbDex != 4) return;
  PlrAnim(w, kClimbFrm);
  w.onLaddFlg = true;
  w.climbDel = 0;
  w.climbDex = 1;
  w.climbOnLadd = 0;
  w.stutter = 6;
}

// climb_off (GAME.S): dismount at the top of the ladder.
void ClimbOff(EnemyWorld& w) {
  const int i = w.plr;
  w.climbDel = static_cast<uint8_t>((w.climbDel + 1) & 7);
  if (w.climbDel != 0) return;
  PlrAnim(w, kClimbGetoffFrm + w.climbDex);
  MvPU(w, i, 0x10);  // mv_p_u
  w.climbDex = static_cast<uint8_t>(w.climbDex + 1);
  if (w.climbDex != 4) return;
  w.climbOffLadd = 0;
  w.onLaddFlg = false;
  w.stutter = 4;
}

// bulldozer (GAME.S): the bulldozer charge. bull_spd starts at 3
// (set by main_c) and decays every 4th frame; hitting a feet block
// or running out of speed ends it.
void Bulldozer(EnemyWorld& w) {
  const int i = w.plr;
  GetDetBase(w, i, 0x22, 0, -0x38, 0x22, 0x18);
  w.climbDel = static_cast<uint8_t>((w.climbDel + 1) & 3);
  if (w.climbDel == 0) {
    w.bullSpd = static_cast<int16_t>(w.bullSpd - 1);
    if (w.bullSpd < 0) goto fin;
  }
  if (w.walkingRte) {
    if (TstFeetRight(w)) goto fin;
    MvPR(w, i, w.bullSpd);  // mv_p_r
  } else {
    if (TstFeetLeft(w)) goto fin;
    MvPL(w, i, w.bullSpd);  // mv_p_l
  }
  return;
fin:
  w.gabeAction = static_cast<uint16_t>(w.gabeAction & ~kGabeBull);
  w.bullFlg = 0;
  w.runFlg = 0;
  ClrMode1(w);
  NmeDetEndD0(w, i);  // plrdet_end
  w.attackFlg = 0;
  Standard(w);
}

// do_campfire (GAME.S): walk to the campfire point, then warm up
// (warm frames) for 0x60 anim delays before the level changes.
// campfire_on -2 = already there, warming.
void DoCampfire(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (w.campfireOn != static_cast<uint8_t>(-2)) {
    const int d1 = ob.xpos[i];
    const int d2 = ob.ypos[i];
    w.plrYSpd = 1;
    w.walkLrSpd = 1;
    if (!w.campfireDoneY) {
      if (w.campfireUpdn == 0) {  // .cfup
        if (d2 <= w.campfireY) {
          w.campfireDoneY = 0xff;
        } else {
          MvPU2(w, i, w.plrYSpd);
        }
      } else {  // .cfdn
        if (d2 >= w.campfireY) {
          w.campfireDoneY = 0xff;
        } else {
          MvPD2(w, i, w.plrYSpd);
        }
      }
    }
    if (!w.campfireDoneX) {
      if (w.campfireLr != 0) {
        if (d1 < w.campfireX) {
          w.campfireDoneX = 0xff;
        } else {
          WalkLft(w);  // bra walk_lft (tail call)
          return;
        }
      } else {
        if (d1 > w.campfireX) {
          w.campfireDoneX = 0xff;
        } else {
          WalkRte(w);  // bra walk_rte (tail call)
          return;
        }
      }
    }
    if (!w.campfireDoneY) {
      AnimWalk(w);  // bra anim_walk (tail call)
      return;
    }
    // .cf3: arrived — face the fire and start the warm-up.
    w.campfireOn = static_cast<uint8_t>(-2);
    w.climbDel = 0;
    w.climbDex = 0;
    w.climbSdel = 0x60;
    SetHiBit(ob.stat[i], obstat::XFlip, w.campfireLr != 0);
  }
  // .cfw: warm-up countdown, then change level.
  w.climbSdel = static_cast<uint8_t>(w.climbSdel - 1);
  if (w.climbSdel == 0) {
    ChangeLev(w);
    w.animPlrFlag = 0;
    ModFeet(w, i);  // bra get_feet
    return;
  }
  // .cff
  w.climbDel = static_cast<uint8_t>((w.climbDel + 1) & 7);
  if (w.climbDel != 0) return;
  PlrAnim(w, kCampfireAnm[w.climbDex]);
  w.climbDex = static_cast<uint8_t>((w.climbDex + 1) & 3);
}

// set_waterdeath (GAME.S): begin the drowning sequence.
void SetWaterdeath(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  w.waterDeath = 0xff;
  w.waterWait = -2;
  SetHiBit(ob.stat[i], obstat::Ouch, false);
  SetHiBit(ob.stat1[i], obstat1::Hit, false);
  w.invincible = 0;
}

// waterdeath (GAME.S): first frame hides the player and splashes;
// after 0x20 frames the life is lost (dead_fin).
void Waterdeath(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  w.waterWait = static_cast<int8_t>(w.waterWait + 1);
  if (w.waterWait < 0) {
    SetLoBit(ob.stat[i], obstat_a::Null, true);
    SetSplash(w, i, 3);  // moveq #3,d2; jmp set_splash
    return;
  }
  if (w.waterWait == 0x20) DeadFin(w);
}

// phmov2a (GAME.S): horizontal knockback move at speed spd, toward
// the side the hit came from, blocked by feet probes unless riding
// a log/rock (log_rock_flg).
void Phmov2a(EnemyWorld& w, int spd) {
  Objects& ob = w.ob;
  const int i = w.plr;
  if (LoBit(ob.stat[i], obstat_a::XHit)) {
    if (w.logRockFlg) {
      MvPL(w, i, spd);
      return;
    }
    if (TstFeetLeft(w)) return;
    MvPL(w, i, spd);
    return;
  }
  if (w.logRockFlg) {
    MvPR(w, i, spd);
    return;
  }
  if (TstFeetRight(w)) return;
  MvPR(w, i, spd);
}

// plr_hurt (GAME.S): the player hurt state machine, run from
// control() while obhit is set. Returns tas yes (true) while the
// hurt continues normally, tas no (false) during the dangle drop
// and the wham (thrown) arc/bounce. The player's obtmp456 block is
// the state: tmp4a = knockback count, tmp4 hi = hit side, tmp5a =
// phase (0 hurt, 1 arc, 2 bounce, 3 downed), tmp5 hi = hold timer,
// tmp6/tmp6a = phase counters.
bool PlrHurt(EnemyWorld& w) {
  Objects& ob = w.ob;
  const int i = w.plr;
  uint16_t& t4 = ob.tmp4[i];
  uint16_t& t5 = ob.tmp5[i];
  uint16_t& t6 = ob.tmp6[i];

  // .ph1: hurt while hanging hand-over-hand — dangle and drop.
  // (The tail bra mv_plr_dn leaves the flags clear, so this path
  // returns tas no and control() takes the scrolly2 tail.)
  if (w.hohFlg) {
    if (ob.frm[i] != kDangleFrm) {
      w.plrYSpd = 0;
      PlrAnim(w, kDangleFrm);
    }
    SetLoBit(ob.stat[i], obstat_a::Shadow, false);
    if (w.fallDex == 0) {
      w.fallDex = 4;
      if (w.plrYSpd != kMaxFallSpd) w.plrYSpd += 1;
    }
    w.fallDex = static_cast<uint8_t>(w.fallDex - 1);
    MvPD(w, i, w.plrYSpd);  // mv_plr_dn
    return false;
  }

  // .123
  w.plrXSpd = 2;
  w.plrYSpd = 2;
  w.gabeAction = static_cast<uint16_t>(w.gabeAction | kGabeHurtBit);

  if (w.onLaddFlg) {
    // .11s: knocked off the ladder — set up the ladder fall.
    w.ladderFall = -1;  // st.b ladder_fall
    w.climbDex = 0;
    w.climbDel = 7;
    SetHiBit(ob.stat[i], obstat::Ouch, false);
    w.gabeAction = static_cast<uint16_t>(w.gabeAction | kGabeHangBit);
    w.nfFlg = 0;
    SetLoBit(ob.stat[i], obstat_a::XHit, false);
    SetHiBit(ob.stat[i], obstat::Ouch, false);  // (cleared twice)
    SetHiBit(ob.stat1[i], obstat1::Hit, false);
    w.logRockFlg = 0;
    w.attackFlg = 0;
    w.invincible = kPlrInvTime;
    return true;
  }

  // .ao5 (full=true) / .nd hurt-end cleanup, shared by the phases.
  auto hurtTail = [&](bool full) -> bool {
    if (full) {
      w.nfFlg = 0;
      w.gabeAction = static_cast<uint16_t>(w.gabeAction & ~kGabeHurtBit);
      if (HiBit(ob.stat[i], obstat::Dead)) {
        DeadFin(w);  // dead_fin -> dark_fader returns N clear
        return false;  // control takes scrolly2, not scrolly
      }
    }
    SetLoBit(ob.stat[i], obstat_a::XHit, false);
    SetHiBit(ob.stat[i], obstat::Ouch, false);
    SetHiBit(ob.stat1[i], obstat1::Hit, false);
    ClrPunch(w);
    ClrMode1(w);
    ClrKnifegun(w);
    w.logRockFlg = 0;
    w.attackFlg = 0;
    w.pickupFlg = 0;
    return true;
  };

  const int state = LoByte(t5);  // ob_tmp5a
  if (state == 1) goto wham1;
  if (state == 2) goto wham2;
  if (state == 3) goto wham3;
  if (state == 4) goto wham4;
  if (state != 0) {
    ClrMode1(w);
    return true;
  }

  // .ao6: normal hurt — knockback plus hurt pose, or block drain.
  if (LoByte(t4) != 0) {  // ob_tmp4a
    if (w.nfFlg == 0 && (w.gabeAction & kGabeBlockBit) != 0) {
      // Blocking: at count 2 the block pose advances a frame, and
      // the count drains here AND again at .ao3 (twice per frame —
      // original behaviour, preserved).
      if (LoByte(t4) == 2) {
        const int frm = ob.frm[i];
        if (frm != kBlockStndFrm + 1 && frm != kBlockCrchFrm + 1)
          PlrAnim(w, frm + 1);
      }
      SetLoByte(t4, static_cast<uint8_t>(LoByte(t4) - 1));
      if (LoByte(t4) == 0) goto ao1;
    } else {
      // .ao9
      PlrAnim(w, HiByte(t4) != 0 ? kFaceHitFrm : kBodyHitFrm);
    }
    // .ao8: knockback move at the current count.
    if (LoBit(ob.stat[i], obstat_a::XHit)) {
      if (!TstFeetLeft(w)) MvPL(w, i, LoByte(t4));
    } else {
      if (!TstFeetRight(w)) MvPR(w, i, LoByte(t4));
    }
    // .ao3
    SetLoByte(t4, static_cast<uint8_t>(LoByte(t4) - 1));
  }
ao1:
  if (HiByte(t5) != 0) {  // ob_tmp5: hurt hold timer
    SetHiByte(t5, static_cast<uint8_t>(HiByte(t5) - 1));
    return true;
  }
  return hurtTail(true);

wham1:
  // .wham1: the thrown arc, riding the kung-fu KO table.
  {
    const int idx = HiByte(t6);  // ob_tmp6
    SetHiByte(t6, static_cast<uint8_t>(idx + 1));
    // The original reads the table in RAM; past the -128 terminator
    // cannot happen from set_plr_wham (index starts at 0), so an
    // overrun is treated as the terminator here.
    const int8_t v = idx < static_cast<int>(sizeof(kKfuKotab))
                         ? kKfuKotab[idx]
                         : static_cast<int8_t>(-128);
    if (v == -128) {
      // .fin: arc done — fall into the bounce phase, same call.
      SetLoByte(t5, static_cast<uint8_t>(LoByte(t5) + 1));
      t6 = 0;
      goto wham2;
    }
    // bpl adds v, negative negates and subtracts: both are ypos += v.
    ob.ypos[i] = static_cast<int16_t>(ob.ypos[i] + v);
    Phmov2a(w, kKoXSpd);
    if (w.slopeFlg) {
      const int d7 = w.slopeEor + 1;
      if (LoBit(ob.stat[i], obstat_a::XHit)) {
        SlopeUp(w, d7);
      } else {
        SlopeDn(w, d7);
      }
    }
    if (!w.thrownFlg)
      PlrAnim(w, HiByte(t4) != 0 ? kWhamFrm : kWhamFrm + 2);
    return false;  // tas no
  }

wham2:
  // .wham2: the bounce down to the feet plane.
  {
    const int feet = ob.feet[i];
    if (feet <= ob.ypos[i]) {
      // .fina: at/below the feet plane.
      if (TstWater(w)) {
        SetWaterdeath(w);
        return hurtTail(false);  // bra .nd
      }
      if (!TstLand(w)) goto bak;  // not landed: keep bouncing
      SetSfx(w, kSfxHitGround);
      ob.ypos[i] = static_cast<int16_t>(feet);
      PlrAnim(w, kWhamFrm + 4);
      SetLoByte(t5, static_cast<uint8_t>(LoByte(t5) + 1));
      t6 = 3;  // move.w #$3,ob_tmp6
      w.thrownFlg = 0;
      goto wham3;
    }
  bak:
    SetHiByte(t6, static_cast<uint8_t>((HiByte(t6) + 1) & 3));
    if (HiByte(t6) == 0)
      SetLoByte(t6, static_cast<uint8_t>(LoByte(t6) + 1));
    // The original loads ob_tmp6a zero-extended (moveq #0 + move.b)
    // and tests the word, so the .up path can never fire: the step
    // is always down by the raw byte. Preserved.
    ob.ypos[i] = static_cast<int16_t>(ob.ypos[i] + LoByte(t6));
    Phmov2a(w, kKoXSpd);
    if (w.slopeFlg) {
      const int d7 = w.slopeEor + 1;
      if (LoBit(ob.stat[i], obstat_a::XHit)) {
        SlopeUp(w, d7);
      } else {
        SlopeDn(w, d7);
      }
    }
    if (!w.thrownFlg)
      PlrAnim(w, HiByte(t4) != 0 ? kWhamFrm + 1 : kWhamFrm + 3);
    return false;  // tas no
  }

wham3:
  // .wham3: downed — flicker wham+4/+5 while the counter runs out,
  // drifting on alternate frames, then the full hurt cleanup.
  SetHiByte(t6, static_cast<uint8_t>((HiByte(t6) + 1) & 7));
  if (HiByte(t6) == 0) {
    SetLoByte(t6, static_cast<uint8_t>(LoByte(t6) - 1));
    if (LoByte(t6) != 0) {
      // .ao7
      PlrAnim(w, ob.frm[i] ^ ((kWhamFrm + 4) ^ (kWhamFrm + 5)));
      return true;
    }
    w.invincible = kPlrInvTime;
    if (!HiBit(ob.stat[i], obstat::Dead)) {
      // A knockdown, not a death: rise through the crouch
      // frame like the enemies' getup anims instead of
      // popping straight from prone to standing.
      SetLoByte(t5, 4);
      t6 = 4;
      PlrAnim(w, kBlockCrchFrm);
      return true;
    }
    return hurtTail(true);  // bra .ao5
  }
  // .w3x
  if ((HiByte(t6) & 1) == 0) {
    Phmov2a(w, 1);
    if (w.slopeFlg) {
      if (LoBit(ob.stat[i], obstat_a::XHit)) {
        SlopeUp(w, 1);
      } else {
        SlopeDn(w, 1);
      }
    }
  }
  return true;  // .s1: tas yes

wham4:
  // Getup: hold the crouch frame briefly (invincibility
  // flicker already running), then the full cleanup hands
  // control back standing.
  if (LoByte(t6) != 0) {
    SetLoByte(t6, static_cast<uint8_t>(LoByte(t6) - 1));
    return true;
  }
  return hurtTail(true);
}

// ---- Bullet routines (WEAPS.S) ----
//
// WEAPS.S is the one source file CLIFHANG.S never includes
// (CLIFHANG.S:1453-1464 pulls in startup/main/game/caidata/
// nmes/detect/trigger/fluff/gems/trigequs/ntrigdat only), and
// no WEAPS label appears in CLIFHANG.SYM — the file was never
// assembled into the retail game. It is the abandoned
// secondary-weapon / enemy-bullet system: a 46-entry dispatch
// table (bl_routs) for the player's thrown weapons (axe,
// dagger, shuriken, grenade, mine, homing, charge, bomb), the
// tect object, and a zoo of enemy projectiles (arcing,
// rotating, homing, serpent, spreadshot, trajectories...).
// Every handler in the file is a bare `rts`, and nothing
// anywhere indexes bl_routs, so the faithful port is the
// table plus 38 empty routines. The routines take the
// ActorFn signature (the current object in w/i) by the
// nme_rout convention — no caller survives to prove
// otherwise, and the bodies touch nothing either way.
//
// The rest of WEAPS.S is the same story (weapons, the
// set_2x2/4x4 explosion family, the e_mush/e_splat explosion
// family, get_target, spin_bul, ... — all `rts`, none with
// CSV rows); only hitwall_sfx has a body (`sfx 21`, WEAPS.S:
// 49) and it too is unreachable and untracked.

// plr_axe_an (WEAPS.S:35): the axe's spin sequence — the
// file's only data besides bl_routs.
const uint8_t kPlrAxeAn[8] = {0, 1, 2, 1, 0, 1, 2, 1};

// wp_nxt (WEAPS.S:25): the table's filler entry — "next
// weapon", nine of the 46 slots.
void WpNxt(EnemyWorld&, int) {}

// Player secondary weapons (the plr_2nd_item system that
// never shipped; the shipped player has gun + knife only).
void PlrAxe(EnemyWorld&, int) {}   // plr_axe (WEAPS.S:40)
void PlrDagg(EnemyWorld&, int) {}  // plr_dagg (WEAPS.S:46)
void PlrShur(EnemyWorld&, int) {}  // plr_shur (WEAPS.S:56)
void PlrGren(EnemyWorld&, int) {}  // plr_gren (WEAPS.S:63)
void PlrMine(EnemyWorld&, int) {}  // plr_mine (WEAPS.S:68)
void PlrHome(EnemyWorld&, int) {}  // plr_home (WEAPS.S:85)
void PlrChrg(EnemyWorld&, int) {}  // plr_chrg (WEAPS.S:73)
void PlrBomb(EnemyWorld&, int) {}  // plr_bomb (WEAPS.S:78)
void PlrTect(EnemyWorld&, int) {}  // plr_tect (WEAPS.S:96)

// exfluf (WEAPS.S:111): bl_routs entry 2. No CSV row of its
// own, but the table needs the entry.
void Exfluf(EnemyWorld&, int) {}

// Enemy projectiles and level hazards.
void Flrfrag(EnemyWorld&, int) {}   // flrfrag (WEAPS.S:178)
void Flrfrag1(EnemyWorld&, int) {}  // flrfrag1 (WEAPS.S:176)
void RcmAseg(EnemyWorld&, int) {}   // rcm_aseg (WEAPS.S:184)
void CrystP(EnemyWorld&, int) {}    // cryst_p (WEAPS.S:134)
void GlobNm(EnemyWorld&, int) {}    // glob_nm (WEAPS.S:140)
void GlobNm2(EnemyWorld&, int) {}   // glob_nm2 (WEAPS.S:143)
void Fireball1(EnemyWorld&, int) {}  // fireball1 (WEAPS.S:117)
void RockB1(EnemyWorld&, int) {}     // rock_b1 (WEAPS.S:122)
void RockSeg(EnemyWorld&, int) {}    // rock_seg (WEAPS.S:128)
void RotStraight(EnemyWorld&, int) {}  // rot_straight (WEAPS.S:149)
void RotArc(EnemyWorld&, int) {}       // rot_arc (WEAPS.S:159)
void RotArc1(EnemyWorld&, int) {}      // rot_arc1 (WEAPS.S:157)
void RotArc2(EnemyWorld&, int) {}      // rot_arc2 (WEAPS.S:158)
void RotArc4(EnemyWorld&, int) {}      // rot_arc4 (WEAPS.S:160)
void RotArc5(EnemyWorld&, int) {}      // rot_arc5 (WEAPS.S:161)
void RotArc6(EnemyWorld&, int) {}      // rot_arc6 (WEAPS.S:162)
void SerpArc(EnemyWorld&, int) {}      // serp_arc (WEAPS.S:163)
void Arcfire(EnemyWorld&, int) {}      // arcfire (WEAPS.S:164)
void Traject1(EnemyWorld&, int) {}     // traject1 (WEAPS.S:190)
void Traject2(EnemyWorld&, int) {}     // traject2 (WEAPS.S:192)
void Traject3(EnemyWorld&, int) {}     // traject3 (WEAPS.S:195)
void Traject4(EnemyWorld&, int) {}     // traject4 (WEAPS.S:198)
void TrajectS(EnemyWorld&, int) {}     // traject_s (WEAPS.S:200)
void Homer1(EnemyWorld&, int) {}       // homer1 (WEAPS.S:218)
void Fthrower(EnemyWorld&, int) {}     // fthrower (WEAPS.S:224)
void Straight1(EnemyWorld&, int) {}    // straight1 (WEAPS.S:231)
void Spreadshot(EnemyWorld&, int) {}   // spreadshot (WEAPS.S:237)

// bl_routs (WEAPS.S:4-19), transcribed in order — the
// bullet-routine dispatch table nothing ever indexes.
const ActorFn kBlRouts[46] = {
    WpNxt,        // 0
    WpNxt,        // 1
    Exfluf,       // 2
    PlrAxe,       // 3
    PlrDagg,      // 4
    PlrShur,      // 5
    PlrGren,      // 6
    PlrMine,      // 7
    PlrHome,      // 8
    PlrChrg,      // 9
    PlrBomb,      // 10
    WpNxt,        // 11
    PlrTect,      // 12
    Flrfrag,      // 13
    RcmAseg,      // 14
    WpNxt,        // 15
    CrystP,       // 16
    GlobNm,       // 17
    GlobNm2,      // 18
    WpNxt,        // 19
    WpNxt,        // 20
    WpNxt,        // 21
    WpNxt,        // 22
    Flrfrag1,     // 23
    Fireball1,    // 24
    RockB1,       // 25
    RockSeg,      // 26
    WpNxt,        // 27
    RotStraight,  // 28
    RotArc,       // 29
    Traject1,     // 30
    Traject2,     // 31
    Traject3,     // 32
    RotArc1,      // 33
    Homer1,       // 34
    RotArc2,      // 35
    Traject4,     // 36
    Arcfire,      // 37
    Fthrower,     // 38
    Straight1,    // 39
    RotArc4,      // 40
    RotArc5,      // 41
    Spreadshot,   // 42
    SerpArc,      // 43
    TrajectS,     // 44
    RotArc6,      // 45
};

// =====================================================================
// Data-audit slice (GAME.S remainders): mj2, anim_walk,
// off_bom_dead. Append inside namespace openstallone at the end
// of enemies.cpp (DeadFin, defined earlier in the TU, is called
// by OffBomDead; Mj2 and AnimWalk are already declared in
// enemies.h — the enemytest stubs for both must be removed).
// =====================================================================

// mj2 (GAME.S:2249): the shared tail of make_jump, entered by
// falling through from make_jump's head and called directly as
// a subroutine from DETECT.S's so2 (the set_ouch_lft /
// set_ouch_rte tail). It clears the jump-mode state, snapshots
// feet_y_p1, sets the gabe jump bit, drops any lift carrier,
// plays the jump sfx, precomputes the hand-over-hand tect flag
// — and then FALLS INTO jump, so one parabola step runs inside
// the call (so2 clears jump_dex again on return, discarding
// the step's increment but keeping its movement).
//
// MakeJump above inlines this same clear block but does NOT
// step: its head is make_jump-only state (frm, jump_flg,
// jump_xtra, jumped, keel_flg) and Control drives the steps on
// later frames. Mj2 must step, because so2's callers are not
// in the jump state machine at all — the ouch knockback IS
// this one step.
void Mj2(EnemyWorld& w) {
  w.plrJmoved = 0;
  w.jumpLim = 0;
  w.jumpDebo = 0;
  w.onLaddFlg = false;
  w.edgeFFlg = 0;
  w.edgeLFlg = 0;
  w.edgeRFlg = 0;
  w.attackFlg = 0;
  w.xjmpFlg = 0;
  w.punchkickDex = 0;
  w.onLift = false;
  w.jkicked = 0;
  w.gabeAction = 0;
  w.hohFlgr = 0;
  w.hohFlgl = 0;
  w.teeterFlg = 0;
  w.teeterSide = 0;
  w.feetYP1T = w.feetYP1;
  w.gabeAction |= kGabeJump;
  FindCarrier(w);
  SetSfx(w, w.runFlg ? 20 : 18);  // superjump_s / gjump_s
  w.tectHoh = w.undPlr[22] == 0x1f;  // und_bot+2 == special_1
  Jump(w);  // mj2 falls into jump: one step, same call
}

// anim_walk (GAME.S:4103): the walk/run cycle advancer, tail-
// called from every walk path (walk_rte / walk_lft / walk_up /
// walk_dn and the campfire walk). Running: a frame every 6
// ticks, frames run_frm+0..5. Walking: a frame every 7 ticks,
// frames walk_frm+0..5. The dex increments BEFORE the frame is
// chosen, so the first frame shown is +1, and the cycle wraps
// 5 -> 0.
static constexpr int kAnimWalkRunFrm = 29;   // run_frm (GAME.S:47)
static constexpr int kAnimWalkWalkFrm = 0;   // walk_frm (GAME.S:24)

void AnimWalk(EnemyWorld& w) {
  if (w.runFlg) {
    if (++w.runDel != 6) return;
    w.runDel = 0;
    if (++w.runDex == 6) w.runDex = 0;
    PlrAnim(w, kAnimWalkRunFrm + w.runDex);
    return;
  }
  if (++w.walkDel != 7) return;
  w.walkDel = 0;
  if (++w.walkDex == 6) w.walkDex = 0;
  PlrAnim(w, kAnimWalkWalkFrm + w.walkDex);
}

// off_bom_dead (GAME.S:811): "player fall off bottom of map
// death" — called once per main loop (MAIN.S:243). If the
// player has fallen more than $1a0 below the map window's top
// edge, branch to dead_fin (which never returns in the
// original; the port's DeadFin runs the lose-life sequence
// inline). The compare is on the wrapped 16-bit difference,
// signed.
void OffBomDead(EnemyWorld& w) {
  const int i = w.plr;
  const int16_t d1 = static_cast<int16_t>(w.ob.ypos[i] - w.mapYP);
  if (d1 > 0x80 + 0xe0 + 0x40) DeadFin(w);
}

// =====================================================================
// NMES.S tail batch — append inside namespace openstallone at the
// end of game/enemies.cpp (before the namespace close).
//
// The genuinely-missing NMES.S routines: the score multiplier
// and the flip-an tail (both formerly engine-service hooks),
// the geometry probes get_xs/get_ys/get_plr_bit, facing_plr,
// flip_x_dir, the homing pair home_z/home_x, ob_homer2, the
// det_plr debug tracker, the set_ob* spawn helpers, and the
// shadow system (shadows / shad_control / get_free_bob).
// Everything else in the batch's row list was already in the
// tree; see NOTES.md for the per-row audit.
// =====================================================================

// lev_scor_mul (NMES.S:379): add the per-level bonus to a
// kill's base score value. Despite the name nothing is
// multiplied: levnum <= 2 adds nothing, then the bonus steps
// 1000/2000/3000/4000/5000/6000 by level band. (Replaces the
// LevScorMul hook; the hook's declared signature had no
// world, but the original reads the levnum global, so the
// port takes the world — see header.txt.)
int32_t LevScorMul(const EnemyWorld& w, int32_t value) {
  const int lev = w.levnum;
  if (lev <= 2) return value;
  if (lev == 3) return value + 1000;
  if (lev <= 6) return value + 2000;
  if (lev <= 10) return value + 3000;
  if (lev == 11) return value + 4000;
  if (lev <= 13) return value + 5000;
  return value + 6000;
}

// ob_flip_an_1 (NMES.S:10236): the shared tail of ob_flip_an
// and ob_flip_an_2 — map a 0..3 phase (d1 & 3) onto object
// i's flip bits: 0 = neither, 1 = x, 2 = x+y, 3 = y.
// (Replaces the ObFlipAn1 hook under its exact signature;
// nr13's spin cycle is the live caller.)
void ObFlipAn1(EnemyWorld& w, int i, int frame) {
  Objects& ob = w.ob;
  switch (frame & 3) {
    case 0:  // ob_nx_ny
      SetHiBit(ob.stat[i], obstat::XFlip, false);
      SetHiBit(ob.stat[i], obstat::YFlip, false);
      break;
    case 1:  // ob_yx_ny
      SetHiBit(ob.stat[i], obstat::XFlip, true);
      SetHiBit(ob.stat[i], obstat::YFlip, false);
      break;
    case 2:  // ob_yx_yy
      SetHiBit(ob.stat[i], obstat::XFlip, true);
      SetHiBit(ob.stat[i], obstat::YFlip, true);
      break;
    default:  // ob_nx_yy (3)
      SetHiBit(ob.stat[i], obstat::XFlip, false);
      SetHiBit(ob.stat[i], obstat::YFlip, true);
      break;
  }
}

// flip_x_dir (NMES.S:10201): toggle the XMoveDir bit
// (stat1_a bit 5). Its only caller is flip_ob_x, itself
// uncalled in the shipped source.
void FlipXDir(EnemyWorld& w, int i) {
  uint16_t& s1 = w.ob.stat1[i];
  SetLoBit(s1, obstat1_a::XMoveDir, !LoBit(s1, obstat1_a::XMoveDir));
}

// get_xs (NMES.S:10451): object i's horizontal extent in
// ob coordinates (xpos - $80 based), widened by the margin
// in d1 on both sides: d4 = left edge, d5 = right edge.
// (The original also shuffles d3 <- d2 and d2 <- d1; only
// the extent pair is observable in the port.)
void GetXs(const EnemyWorld& w, int i, int margin, int& left, int& right) {
  const Objects& ob = w.ob;
  left = ob.xpos[i] - 0x80 - margin;
  right = ob.xpos[i] - 0x80 + ob.wid[i] + margin;
}

// get_ys (NMES.S:10465): the vertical sibling of get_xs —
// d4 = top edge, d5 = bottom edge, margin in d1 (here it
// shuffles d2 <- d3, d3 <- d4). No callers in the package
// and no row in the function map; ported with get_xs.
void GetYs(const EnemyWorld& w, int i, int margin, int& top, int& bottom) {
  const Objects& ob = w.ob;
  top = ob.ypos[i] - 0x80 - margin;
  bottom = ob.ypos[i] - 0x80 + ob.hig[i] + margin;
}

// facing_plr (NMES.S:10409): "is the enemy facing the
// player?" As shipped it never looks at the player: it
// calls get_xs with d1 = 0, which leaves d2 = 0, then adds
// $18 to d2 and compares against the enemy's own right
// edge (d5). The player-side value get_xs preserved in d3
// is never used. Result: for any enemy whose right edge
// reaches $18 the answer is just its own XFlip bit; nearer
// the left world edge it inverts. Ported literally (see
// BUGS.md). Not p_facing (PlrFacing), the live
// player-facing test. facing_plr's only caller,
// set_ob_face, is itself uncalled.
bool FacingPlr(const EnemyWorld& w, int i) {
  int left, right;
  GetXs(w, i, 0, left, right);
  (void)left;
  const bool flip = HiBit(w.ob.stat[i], obstat::XFlip);
  if (0x18 > static_cast<int16_t>(right)) return !flip;  // .rte
  return flip;                                          // .lft
}

// get_plr_bit (NMES.S:9857): the player's "bit" box —
// d3/d4 = player x ± $40, d5/d6 = player feet ± 8. Its
// only caller, multi_ai_1, reads the box only in
// commented-out code, so the values are dead in the
// shipped game; ported for completeness.
void GetPlrBit(const EnemyWorld& w, int& x1, int& x2, int& z1, int& z2) {
  const Objects& ob = w.ob;
  const int p = w.plr;
  x1 = ob.xpos[p] - 0x40;
  x2 = ob.xpos[p] + 0x40;
  z1 = ob.feet[p] - 8;
  z2 = ob.feet[p] + 8;
}

// home_z (NMES.S:8585): step object i's feet toward the
// player's feet band (plr feet ± 4, widened to ± 12 when
// the record's oside flag is set), probing with ouup/oudn.
// Returns true (tas yes) only when inside the band AND
// oside is clear — with oside set it reports "not home"
// even when aligned. A blocked probe sets nme_wbail and
// returns false. walk_to's z phase; kfu_home also falls
// into it.
bool HomeZ(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  NmeRecord& rec = NmeDataFor(w, i);
  const bool oside = rec.Byte(nme_rec::kOside) != 0;
  int bandTop = ob.feet[w.plr];  // d3
  int bandBot = bandTop;         // d2
  if (oside) {
    bandTop -= 12;
    bandBot += 12;
  }
  bandTop -= 4;
  bandBot += 4;
  const int myFeet = ob.feet[i];  // d5
  const int wspd = static_cast<int16_t>(rec.Word(nme_rec::kKfuWspd));
  if (bandBot < myFeet) {  // .up: enemy below the band
    if (OuUp(w, i, -1, 2)) {
      w.nmeWbail = true;  // .aba
      return false;
    }
    KfuYmove(w, i, -wspd);
    return false;
  }
  if (bandTop > myFeet) {  // .dn: enemy above the band
    if (OuDn(w, i, 0, 2)) {
      w.nmeWbail = true;  // .aba
      return false;
    }
    KfuYmove(w, i, wspd);
    return false;
  }
  return !oside;  // .y (oside clear) / .4 (oside set)
}

// home_x (NMES.S:8664): step object i toward the player's
// x, aiming at plr x ± nme_xto (d6, loaded by walk_to from
// the record). The record's 2lr flag picks the edge:
// clear aims at +xto, set at -xto. The move itself is
// kfu_xmove at kfu_wspd with the flip set toward the
// player; the verdict is in_xlimits2a's, or "yes" outright
// when already exactly on the target edge (no move then).
bool HomeX(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  NmeRecord& rec = NmeDataFor(w, i);
  const int xto = static_cast<int16_t>(rec.Word(nme_rec::kXto));  // d6
  const int plrX = ob.xpos[w.plr];
  const int myX = ob.xpos[i];  // d4
  const int edgeMinus = plrX - xto;  // d2
  const int edgePlus = plrX + xto;   // d3
  const int wspd = static_cast<int16_t>(rec.Word(nme_rec::kKfuWspd));
  auto moveRte = [&] {  // .rte -> .ylr: face right, move
    SetHiBit(ob.stat[i], obstat::XFlip, false);
    KfuXmove(w, i, wspd);
  };
  auto moveLft = [&] {  // .lft -> .ylr: face left, move
    SetHiBit(ob.stat[i], obstat::XFlip, true);
    KfuXmove(w, i, wspd);
  };
  if (static_cast<int8_t>(rec.Byte(nme_rec::k2lr)) >= 0) {
    if (myX == edgePlus) return true;  // a_yes
    if (edgePlus < myX)
      moveLft();  // .2
    else
      moveRte();
    return InXLimits2a(w, i);
  }
  // .1: 2lr set — aim at the -xto edge.
  if (myX == edgeMinus) return true;  // a_yes
  if (edgeMinus > myX)
    moveRte();  // .3
  else
    moveLft();
  return InXLimits2a(w, i);
}

// ob_homer (NMES.S:9969): home on the player's sprite
// position (+8 x, +$10 y), then fall into ob_homer2. No
// callers in the package and no row in the function map;
// it is ob_homer2's entry point.
void ObHomer(EnemyWorld& w, int i) {
  ObHomer2(w, i, w.ob.xpos[w.plr] + 8, w.ob.ypos[w.plr] + 0x10);
}

// ob_homer2 (NMES.S:9974): drift object i toward (tx, ty).
// tmp4's high byte is a 4-frame divider: the approach
// speeds (tmp6 high byte = x speed, low byte = y speed,
// clamped to ±4 — max_o*s/min_o*s equates) only adjust
// when the divider wraps to 0, but the move by the current
// speeds happens every call.
void ObHomer2(EnemyWorld& w, int i, int tx, int ty) {
  Objects& ob = w.ob;
  const int myX = ob.xpos[i];  // d4
  const int myY = ob.ypos[i];  // d5
  SetHiByte(ob.tmp4[i], static_cast<uint8_t>((HiByte(ob.tmp4[i]) + 1) & 3));
  if (HiByte(ob.tmp4[i]) == 0) {
    const int8_t xs = static_cast<int8_t>(HiByte(ob.tmp6[i]));
    if (tx < myX) {  // .lft
      if (xs != -4) SetHiByte(ob.tmp6[i], static_cast<uint8_t>(xs - 1));
    } else {  // .rte
      if (xs != 4) SetHiByte(ob.tmp6[i], static_cast<uint8_t>(xs + 1));
    }
    const int8_t ys = static_cast<int8_t>(LoByte(ob.tmp6[i]));
    if (ty < myY) {  // .dn (target above): speed down
      if (ys != -4) SetLoByte(ob.tmp6[i], static_cast<uint8_t>(ys - 1));
    } else {  // .up: speed up
      if (ys != 4) SetLoByte(ob.tmp6[i], static_cast<uint8_t>(ys + 1));
    }
  }
  // .a/.c: apply the signed speeds (the original's
  // bpl/neg dance is exactly pos += (int8)speed).
  ob.xpos[i] = static_cast<int16_t>(ob.xpos[i] +
                                    static_cast<int8_t>(HiByte(ob.tmp6[i])));
  ob.ypos[i] = static_cast<int16_t>(ob.ypos[i] +
                                    static_cast<int8_t>(LoByte(ob.tmp6[i])));
}

// det_plr (NMES.S:1471): the nr5 debug object's player
// tracker — teleport the object between the two corners
// of the player's body box (get_plr_bodyxy, +$80 back to
// world coords) on alternate frames; tmp1's high byte is
// the toggle. Dead code in the shipped game: its only
// call site is nr5's tect_yn=0 else-branch, so nr5 itself
// is just nm_nxt (Nr5Detect is empty in the port).
void DetPlr(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  int x1, x2, y1, y2;
  GetPlrBodyXY(w, x1, x2, y1, y2);  // d2, d3, d4, d5
  SetHiByte(ob.tmp1[i], static_cast<uint8_t>(HiByte(ob.tmp1[i]) ^ 1));
  if (HiByte(ob.tmp1[i]) == 0) {  // .1
    ob.xpos[i] = static_cast<int16_t>(x1 + 0x80);
    ob.ypos[i] = static_cast<int16_t>(y1 + 0x80);
  } else {
    ob.xpos[i] = static_cast<int16_t>(x2 + 0x80);
    ob.ypos[i] = static_cast<int16_t>(y2 + 0x80);
  }
}

// ---- Spawn helpers (NMES.S:10992-11031) ----
// Register-parameterised object initialisers. Nothing in
// the shipped source calls any of them (they are the
// toolbox the hand-written spawners were built from);
// ported as-is. d7 in the original is the object byte
// offset; here the helpers take the object index. The
// nrg write is a WORD write to obnrg (ds.w maxob): the
// energy byte every live reader uses is the word's high
// byte, so nrg[i] takes the value's high byte (the low
// byte lands in the never-read half of the word).

// set_obup2 (NMES.S:10997): type byte, position, frame
// cleared. (Only the type BYTE is written; declare_type
// is a separate step, as in the original.)
void SetObup2(EnemyWorld& w, int i, int x, int y, int type) {
  Objects& ob = w.ob;
  ob.type[i] = static_cast<uint8_t>(type);
  ob.xpos[i] = static_cast<int16_t>(x);
  ob.ypos[i] = static_cast<int16_t>(y);
  ob.frm[i] = 0;
}

// set_obup1 (NMES.S:10995): nrg word, then set_obup2.
void SetObup1(EnemyWorld& w, int i, int x, int y, int type, int nrgWord) {
  w.ob.nrg[i] = static_cast<uint8_t>(static_cast<uint16_t>(nrgWord) >> 8);
  SetObup2(w, i, x, y, type);
}

// set_obup (NMES.S:10992): allocate the highest free
// object (get_free_ob), then set_obup1 on it. Returns
// false (tas no) when the pool is full. No row in the
// function map (only set_obup1/set_obup2 are rowed).
bool SetObup(EnemyWorld& w, int x, int y, int type, int nrgWord) {
  const int s = GetFreeOb(w);
  if (s < 0) return false;
  SetObup1(w, s, x, y, type, nrgWord);
  return true;
}

// set_obtect (NMES.S:11008): the body-box words.
void SetObtect(EnemyWorld& w, int i, int wid, int hig, int wido, int higo) {
  Objects& ob = w.ob;
  ob.wid[i] = static_cast<int16_t>(wid);
  ob.hig[i] = static_cast<int16_t>(hig);
  ob.wido[i] = static_cast<int16_t>(wido);
  ob.higo[i] = static_cast<int16_t>(higo);
}

// set_obdetect (NMES.S:11006): nrg word, then set_obtect.
void SetObdetect(EnemyWorld& w, int i, int wid, int hig, int wido, int higo,
                 int nrgWord) {
  w.ob.nrg[i] = static_cast<uint8_t>(static_cast<uint16_t>(nrgWord) >> 8);
  SetObtect(w, i, wid, hig, wido, higo);
}

// set_obstats (NMES.S:11017): the three status words.
void SetObstats(EnemyWorld& w, int i, int stat, int stat1, int stat2) {
  Objects& ob = w.ob;
  ob.stat[i] = static_cast<uint16_t>(stat);
  ob.stat1[i] = static_cast<uint16_t>(stat1);
  ob.stat2[i] = static_cast<uint16_t>(stat2);
}

// set_obtmp123 (NMES.S:11024): the first scratch words.
void SetObtmp123(EnemyWorld& w, int i, int tmp1, int tmp2, int tmp3) {
  Objects& ob = w.ob;
  ob.tmp1[i] = static_cast<uint16_t>(tmp1);
  ob.tmp2[i] = static_cast<uint16_t>(tmp2);
  ob.tmp3[i] = static_cast<uint16_t>(tmp3);
}

// ---- Shadows (NMES.S:11039-11154, TRIGGER.S:424) ----

// get_free_bob (TRIGGER.S:424): the highest shadow slot
// whose bon bit is clear, or -1 when the pool is full.
// The original scans with the same (maxob-1)*2 start
// offset as get_free_ob (maxbl happens to equal maxob,
// so the ranges coincide). No callers in the package:
// shad_control writes the bob at its object's own index.
int GetFreeBob(EnemyWorld& w) {
  for (int b = EnemyWorld::ShadowObjects::kMax - 1; b >= 0; --b)
    if ((w.bob.stat[b] & 1) == 0) return b;
  return -1;
}

// shadows (NMES.S:11039): refresh every object's shadow
// slot. Called per frame from the MAIN.S loop
// (MAIN.S:162 and 199). The bob's stat word is cleared
// unconditionally first — a slot only stays live if its
// object is on, not null, and carries the shadow bit.
void Shadows(EnemyWorld& w) {
  Objects& ob = w.ob;
  for (int i = kMaxObjects - 1; i >= 0; --i) {
    w.bob.stat[i] = 0;
    w.bob.statA[i] = 0;
    if (!HiBit(ob.stat[i], obstat::On)) continue;
    if (LoBit(ob.stat[i], obstat_a::Null)) continue;
    if (!LoBit(ob.stat[i], obstat_a::Shadow)) continue;
    ShadControl(w, i);
  }
}

// shad_control (NMES.S:11055): build object i's shadow in
// bob slot i. The shadow type is the object's varia field
// (stat2_a bits 4-6, obshadtyp_ao): frame = type + 1,
// except type 0, which gets frame 8 and the y-flip bit.
// b_stat starts at $51 (bon | flown | set). The position
// is the object's feet/x centred by the signed tmp8
// offsets (spawn data, planted by set_shadow: high byte
// = y, low byte = x), with b_xpos's low bit forced to
// the b_tmp1 toggle every frame. The shadow is
// then hidden (bnull) unless the map cell under it
// (+$24, -4, via gundob) is one of the ground/water
// attributes shadows show on.
void ShadControl(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  EnemyWorld::ShadowObjects& bob = w.bob;
  const int type = (LoByte(ob.stat2[i]) & 0x70) >> 4;  // obshadtyp_ao
  bob.frm[i] = static_cast<int16_t>(type + 1);
  bob.stat[i] = 0x51;
  bob.statA[i] = 0;
  if (type == 0) {
    bob.stat[i] = static_cast<uint8_t>(bob.stat[i] | 4);  // byflp
    bob.frm[i] = 8;
  }
  bob.ypos[i] = static_cast<int16_t>(
      ob.feet[i] + static_cast<int8_t>(HiByte(ob.tmp8[i])));
  bob.xpos[i] = static_cast<int16_t>(
      ob.xpos[i] + static_cast<int8_t>(LoByte(ob.tmp8[i])));
  // Flicker, the native way (Tyler, 2026-12-04: the
  // relative-offset variant "isn't right for
  // characters"): eor.b #1,b_tmp1 toggles the low
  // byte, then b_xpos's low bit is forced to it
  // (and.w #$fffe / or.w #1). The dithered shadow
  // blurs standing still and holds its checkerboard
  // at the 1px/frame walk speed, as shipped.
  SetLoByte(bob.tmp1[i],
            static_cast<uint8_t>(LoByte(bob.tmp1[i]) ^ 1));
  bob.xpos[i] = static_cast<int16_t>(
      (bob.xpos[i] & ~1) | (LoByte(bob.tmp1[i]) & 1));
  const int attr = Gundob(w, bob.xpos[i] + 0x24, bob.ypos[i] - 4);
  switch (attr) {
    case kAttrSpecial1:   // special_1
    case kAttrLogRock:    // log_rock
    case kAttrFullSafe:   // full_safe
    case kAttrThlfStop:   // thlf_stop
    case kAttrBhlfStop:   // bhlf_stop
    case kAttrThlfStopUL: // thlf_stopul
    case kAttrBhlfStopUL: // bhlf_stopul
    case kAttrThlfStopUR: // thlf_stopur
    case kAttrBhlfStopUR: // bhlf_stopur
    case kAttrFullWater:  // full_water
    case kAttrThlfWater:  // thlf_water
    case kAttrBhlfWater:  // bhlf_water
    case kAttrLhlfWater:  // lhlf_water
    case kAttrRhlfWater:  // rhlf_water
      bob.statA[i] = static_cast<uint8_t>(bob.statA[i] & ~0x80);
      break;
    default:
      bob.statA[i] = static_cast<uint8_t>(bob.statA[i] | 0x80);
      break;
  }
}

}  // namespace openstallone
