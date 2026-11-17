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
        const uint8_t t = ob.type[i];
        if (t < kActorTypeCount && kActorRout[t]) kActorRout[t](w, i);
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
  PlaySfx(kSfxExtraMan);
}

void AddNmeScore(EnemyWorld& w, int i) {
  AddScore(w, LevScorMul(kNmeScore[w.ob.type[i]]));
}

void BossClr(EnemyWorld& w) {
  w.bossOn = false;
  w.newNmePan = true;
}

void ChangeLev(EnemyWorld& w) {
  KillSfx();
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
    nullptr,        // 40 nr39 rockfall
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
    SetHiByte(ob.tmp7[i], ob.del[i][idx]);
    const int frame = ob.anm[i][idx];
    if (frame >= 0) {
      SetLoByte(ob.tmp7[i], static_cast<uint8_t>(idx + 1));
      NmeAnim(w, i, frame);
      w.yesFlag |= 0x80;  // tas yes
      return;
    }
    if (frame == -1) {  // an_nend
      SetLoByte(ob.tmp7[i], 0xff);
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
  if (w.curAnm != nullptr) NmeAnim(w, i, w.curAnm[1]);  // recoil
  SetHiByte(ob.tmp3[i], 6);
  const int b = GetFreeOb(w);
  if (b < 0) return;
  PlaySfx(kSfxGunD);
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
  if (GetObX(w, w.plr) < GetObX(w, i)) return flip;
  return !flip;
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
  if (rec.Byte(nme_rec::kHomeZ) != 0) {
    rec.SetByte(nme_rec::kHomeX, 0xff);
    rec.SetByte(nme_rec::kOside, 0);
    w.nmeWbail = false;
    rec.SetByte(nme_rec::kWalk, 0xff);
    if (!AiControl1(w, i, w.aiTableVec)) {
      if (w.ob.xpos[i] == static_cast<int16_t>(rec.Word(nme_rec::kLastX))) {
        if (w.ob.ypos[i] == static_cast<int16_t>(rec.Word(nme_rec::kLastY))) {
          rec.SetByte(nme_rec::kWalkS, 0);
          AiJoytable(w, i);
          return true;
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
  } else {
    NmeCcc(w, i);  // .ai_ccc when not homing
  }
  rec.SetByte(nme_rec::kWalkS, 0);
  AiJoytable(w, i);
  return true;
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
void UziClr(EnemyWorld& w, int i) {
  NmeClr(w, i);
  SetHiBit(w.ob.stat1[i], obstat1::Hit, false);
}
void SetUziHitlo(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 2);
  PlaySfx(kSfxLightBody);
  SetNmeAnim2(w, i, kAnim_uzi_hitlo_anm, kAnimDel_uzi_hitlo_del);
}
void SetUziHithi(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 2);
  PlaySfx(kSfxLightHead);
  SetNmeAnim2(w, i, kAnim_uzi_hithi_anm, kAnimDel_uzi_hithi_del);
}
void SetUziKoko(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 3);
  SetHiByte(w.ob.tmp2[i], 0);
  PlaySfx(kSfxStrongBody);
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
  PlaySfx(kSfxHitGround);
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
  if (HiByte(w.ob.tmp7[i]) == 0 && LoByte(w.ob.tmp7[i]) == 4)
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
  if (ob.type[i] == static_cast<uint8_t>(ActorType::Travers) &&
      (t2 & 1) == 0) {
    SetHiByte(ob.stat2[i], 0x30);
    SetLoBit(ob.stat2[b], 0, true);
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
  PlaySfx(kSfxMachineGun);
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
  PlaySfx(kSfxLightBody);
  KhkSetHit(w, i, kAnim_khk_hitlo_anm, kAnimDel_khk_hitlo_del);
}
void SetKhkHithi(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 1);
  PlaySfx(kSfxLightHead);
  KhkSetHit(w, i, kAnim_khk_hithi_anm, kAnimDel_khk_hithi_del);
}
void SetKhkKolo(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 2);
  PlaySfx(kSfxStrongBody);
  SetHiByte(w.ob.tmp2[i], 0);
  KhkSetHit(w, i, kAnim_khk_kolo_anm, kAnimDel_khk_kolo_del);
}
void SetKhkKohi(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 2);
  PlaySfx(kSfxStrongHead);
  SetHiByte(w.ob.tmp2[i], 0);
  KhkSetHit(w, i, kAnim_khk_kohi_anm, kAnimDel_khk_kohi_del);
}
void SetKhkDead(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 3);
  SetNmeInv(w, i);
  PlaySfx(kSfxHitGround);
  KhkSetHit(w, i, kAnim_uzi_dead_anm, kAnimDel_uzi_dead_del);
}
void SetKhkPnch(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 4);
  PlaySfx(kSfxKhkPunch);
  KhkSetHit(w, i, kAnim_khk_pnch_anm, kAnimDel_khk_pnch_del);
}
void SetKhkKick(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 5);
  PlaySfx(kSfxKhkLoKick);
  KhkSetHit(w, i, kAnim_khk_kick_anm, kAnimDel_khk_kick_del);
}
void SetKhkRndh(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 6);
  PlaySfx(kSfxKhkHiKick);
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
  return HiBit(w.ob.stat[i], obstat::XFlip) ? KfuMrte(w, i, d7, 0x198)
                                            : KfuMlft(w, i, d7, 0x52);
}
bool KfuXmove(EnemyWorld& w, int i, int d7) {
  return HiBit(w.ob.stat[i], obstat::XFlip) ? KfuMlft(w, i, d7, 0x52)
                                            : KfuMrte(w, i, d7, 0x198);
}
bool KfuMove2(EnemyWorld& w, int i, int d7) {
  return LoBit(w.ob.stat[i], obstat_a::XHit) ? KfuMrte(w, i, d7, 0x198)
                                             : KfuMlft(w, i, d7, 0x52);
}
bool KfuXmoveA(EnemyWorld& w, int i, int d7) {
  return HiBit(w.ob.stat[i], obstat::XFlip) ? KfuMlft(w, i, d7, 0x92)
                                            : KfuMrte(w, i, d7, 0x168);
}
bool KfuMove2A(EnemyWorld& w, int i, int d7) {
  return LoBit(w.ob.stat[i], obstat_a::XHit) ? KfuMrte(w, i, d7, 0x168)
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
  PlaySfx(sfx);
  SetNmeAnim2(w, i, anm, del);
  SetLoByte(w.ob.tmp1[i], kKfuHitc);
  NmeDetEndD0(w, i);
  MakeFace(w, i);
}
void SetKfuKo(EnemyWorld& w, int i, const int16_t* anm, const uint8_t* del,
              int sfx) {
  PlaySfx(sfx);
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
  PlaySfx(kSfxHitGround);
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
  PlaySfx(kSfxKfuJump);
}
void SetKfuKickl(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_kfu_kckl_anm, kAnimDel_kfu_kckl_del);
  SetLoByte(w.ob.tmp1[i], kKfuKicklc);
  MakeFace(w, i);
  PlaySfx(kSfxKfuLoKick);
}
void SetKfuKickh(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_kfu_kckh_anm, kAnimDel_kfu_kckh_del);
  SetLoByte(w.ob.tmp1[i], kKfuKickhc);
  MakeFace(w, i);
  PlaySfx(kSfxKfuHiKick);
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
  PlaySfx(kSfxKfuPunch);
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
  PlaySfx(kSfxKfuBackf);
}
void SetKfuGroin(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_kfu_cpch_anm, kAnimDel_kfu_cpch_del);
  SetLoByte(w.ob.tmp1[i], kKfuGroinc);
  MakeFace(w, i);
  PlaySfx(kSfxKfuGroin);
}
void SetKfuSweep(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_kfu_swep_anm, kAnimDel_kfu_swep_del);
  SetLoByte(w.ob.tmp1[i], kKfuSweepc);
  MakeFace(w, i);
  PlaySfx(kSfxKfuSweep);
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
  PlaySfx(kSfxKfuJumpk);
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
  return sx > 0x82 && sx < 0x178;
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
  PlaySfx(sfx);
  if (ko) SetHiByte(w.ob.tmp2[i], 0);
  SetNmeAnim2(w, i, anm, del);
  NmeDetEndD0(w, i);
}
void SetKnfDead15(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], 3);
  SetNmeAnim2(w, i, kAnim_knf_dead_anm, kAnimDel_knf_dead_del);
  PlaySfx(kSfxHitGround);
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
      PlaySfx(kSfxKnfThrow);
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
  PlaySfx(sfx);
  SetNmeAnim2(w, i, anm, del);
  SetLoByte(w.ob.tmp1[i], kKnfsHitc);
  NmeDetEndD0(w, i);
  MakeFace(w, i);
}
void SetKnfsKo(EnemyWorld& w, int i, const int16_t* anm, const uint8_t* del,
               int sfx) {
  PlaySfx(sfx);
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
  PlaySfx(kSfxHitGround);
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
  PlaySfx(kSfxKnfJump);
  SetKnfs1(w, i, kAnim_knfs_jump_anm, kAnimDel_knfs_jump_del);
}
void SetKnfsJumpk(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], kKnfsJumpkc);
  PlaySfx(kSfxKnfJumpk);
  SetKnfs1(w, i, kAnim_knfs_jumpk_anm, kAnimDel_knfs_jumpk_del);
}
void SetKnfsSlash(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], kKnfsSlashc);
  PlaySfx(kSfxKnfSlash);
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
  PlaySfx(kSfxKnfThrow);
  if (stand)
    SetKnfs1(w, i, kAnim_knf_sthrw_anm, kAnimDel_knf_sthrw_del);
  else
    SetKnfs1(w, i, kAnim_knf_kthrw_anm, kAnimDel_knf_kthrw_del);
}
void SetKnfsBlock(EnemyWorld& w, int i) {
  SetLoBit(w.ob.stat1[i], obstat1_a::Blocked, true);
  SetLoByte(w.ob.tmp1[i], kKnfsBlockc);
  PlaySfx(kSfxKnfBlock);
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
  if (w.ob.frm[i] == 0) {
    MakeFace(w, i);
    NmeDetEndD0(w, i);
    return;
  }
  KnfAnim2(w, i, kAnim_knf_stnd_anm);
  if (!w.chopFreak && w.chopFlg && w.newNmeFrm && LoByte(w.ob.tmp7[i]) == 3)
    RfSet(w, i);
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
      NmeDetBase(w, i, 0, -0x40, 0x30, 0x28, 0x30, -14);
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
  KnfsStand(w, i);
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
  Get1stFrm(w, i);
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
    PlaySfx(kSfxDynThrow);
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
  PlaySfx(sfx);
  SetLoByte(w.ob.tmp3[i], ko ? 2 : 1);
  SetNmeAnim2(w, i, anm, del);
  if (ko) SetHiByte(w.ob.tmp2[i], 0);
  NmeDetEndD0(w, i);
}
void SetDynDead(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp3[i], 3);
  SetNmeAnim2(w, i, kAnim_kfu_dead_anm, kAnimDel_kfu_dead_del);
  NmeDetEndD0(w, i);
  PlaySfx(kSfxHitGround);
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
  PlaySfx(kSfxExplosion2);
  ob.types[s] = static_cast<uint16_t>(ActorType::Explosion);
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
  NmeDetBase(w, s, 0, -0x18, -0x20, 0x30, 0x40, -12);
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
  PlaySfx(sfx);
  if (ko) SetHiByte(w.ob.tmp2[i], 0);
  SetNmeAnim2(w, i, anm, del);
}
void SetRokDead(EnemyWorld& w, int i) {
  SetHiByte(w.ob.tmp1[i], 3);
  SetNmeAnim2(w, i, kAnim_rok_dead_anm, kAnimDel_rok_dead_del);
  PlaySfx(kSfxHitGround);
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
      PlaySfx(kSfxStrThrow);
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
    return;
  }
  const int phase = LoByte(ob.tmp6[i]);
  if (phase == 3) {
    NmeDetBase(w, i, 0, -0x10, -0x18, 0x20, 0x18, -13);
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
    NmeDetBase(w, i, 0, -0x10, -0x18, 0x20, 0x18, -13);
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
        w.campfireX = static_cast<int16_t>(ob.xpos[i] - 0x20);
        w.campfireLr = 0;
      } else {
        w.campfireX = static_cast<int16_t>(ob.xpos[i] + 0x20);
        w.campfireLr = 0xff;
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
    PlaySfx(58);  // avalanche_s
    return;
  }
  if (w.pixYB < static_cast<int16_t>(0xfc80 - 0x100)) {
    w.avaSpeed = 0;
    return;
  }
  SetHiByte(ob.tmp3[i], static_cast<uint8_t>(HiByte(ob.tmp3[i]) + 1));
  while (w.avaBx - 0x10 - w.avaAx >= 0) AvaMove(w, i);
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
  NmeDetBase(w, i, 0, -0x40, -0x30, 0x40, 0x40, -15);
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
          d = static_cast<uint8_t>((w.nrndnum & 0x3f) | 0x10);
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
  PlaySfx(31);  // watersplash_s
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
      PlaySfx(44);  // batsright_s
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
      PlayMusic(8);  // boss_m
      PlaySfx(45);   // batsleft_s
    }
    w.batsOn = true;
    ob.xpos[i] = static_cast<int16_t>(w.mapXP + 0x88 + 32 * 8);
    ob.ypos[i] = static_cast<int16_t>(ob.ypos[i] - 0x14);
    SetHiByte(ob.tmp3[i], static_cast<uint8_t>(w.nrndnum & 3));
    SetLoBit(ob.stat2[i], obstat2_a::ZTect, true);
    return;
  }
  if (HiByte(ob.tmp3[i]) != 0) {
    SetHiByte(ob.tmp3[i], static_cast<uint8_t>(HiByte(ob.tmp3[i]) - 1));
    return;
  }
  int d2 = 2;
  if (ob.xpos[i] - w.mapXP < 0x80 + 28 * 8) {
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
    PlaySfx(64);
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
  Get1stFrm(w, i);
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
    PlaySfx(57);  // rockslide_s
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
    PlaySfx(47);  // woodbreak_s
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
    PlaySfx(50);  // ledgecrack_s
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
  PlaySfx(49);  // glassbreak_s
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
    GetFrm(w, i, w.nrndnum & 1);
    return;
  }
  SetLoByte(ob.tmp1[i], static_cast<uint8_t>((LoByte(ob.tmp1[i]) + 1) & 3));
  if (LoByte(ob.tmp1[i]) != 0) return;
  GetFrm(w, i, w.nrndnum & 1);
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
inline constexpr int8_t kNmeList[] = {27, 25, 2, 19, -1};  // judo, strongman, kfu, uziman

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
  return w.homecdir == w.homefdir;
}

// trig_a_nme: spawn a generated enemy for the chopper
// fight at the fixed arena entry point.
void TrigANme(EnemyWorld& w, int type) {
  Objects& ob = w.ob;
  const int s = GetFreeOb(w);
  if (s < 0) return;
  ob.type[s] = static_cast<uint8_t>(type);
  ob.types[s] = static_cast<uint16_t>((3 << 8) | type);  // pall 3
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
    w.newNmePan = true;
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
      PlaySfx(36);  // hele_s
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
  return rel <= 0x92 || rel >= 0x80 + 0xe8;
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
  if (x < w.tAreaX1 || x > w.tAreaX2 || y < w.tAreaY1 || y > w.tAreaY2)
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
void TrigObs(EnemyWorld& w) {
  if (w.lockLeft || w.lockRight || w.lockUp || w.lockDown) return;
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
          PlaySfx(17);  // bulldozer_s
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
    SetLoBit(ob.stat[i], obstat_a::Null,
             !LoBit(ob.stat[i], obstat_a::Null));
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
    return PlrHurt(w) ? 0 : 2;  // bmi = died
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
      return 2;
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
        return 2;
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
  PlaySfx(w.runFlg ? 20 : 18);  // superjump_s / gjump_s
  w.tectHoh = w.undPlr[22] == 0x1f;  // und_bot+2 == special_1
}

// jump (GAME.S): one frame of the parabola; the run
// variant is the long jump.
void Jump(EnemyWorld& w) { JumpBody(w, w.runFlg != 0); }

// jatt (GAME.S): the mid-jump kick trap. Returns true
// when the kick was set up.
bool Jatt(EnemyWorld& w) {
  if (static_cast<int8_t>(w.attackFlg) == -1) return false;
  if (!TstDButtonB(w)) return false;
  PlaySfx(19);  // gjumpkick_s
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
  PlaySfx(21);  // jumpland_s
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
  return sx >= 0x80 + 0xe8 - 0x20 || sx <= 0x92 + 0x20;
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
    PlaySfx(kSfxDieYell);
    return true;
  }
  w.plrEnergy = static_cast<uint8_t>(w.plrEnergy - dmg);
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
  if (ob.xpos[i] - w.mapXP > 0x80 + 0xe8) {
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
  Get1stFrm(w, i);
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
  PlaySfx(kSfxLightBody);
  SStrHit(w, i, kAnim_rok_hitlo_anm, kAnimDel_rok_hitlo_del);
}
void SetStrHithi(EnemyWorld& w, int i) {
  PlaySfx(kSfxLightHead);
  SStrHit(w, i, kAnim_rok_hithi_anm, kAnimDel_rok_hithi_del);
}
void SetStrKolo(EnemyWorld& w, int i) {
  PlaySfx(kSfxStrongBody);
  SStrKo(w, i, kAnim_rok_kolo_anm, kAnimDel_rok_kolo_del);
}
void SetStrKohi(EnemyWorld& w, int i) {
  PlaySfx(kSfxStrongHead);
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
  PlaySfx(kSfxHitGround);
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
  NmeDetBase(w, i, 0x10, -0x18, -0x40, 0x40, 0x20, -16);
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
    NmeDetBase(w, i, 0, -0x10, -0x48, 0x10, 0x38, -30);
    const int sx = ob.xpos[i] - w.mapXP;
    if (HiBit(ob.stat[i], obstat::XFlip))
      fin = sx <= 0x92;
    else
      fin = sx >= 0x80 + 0xe8;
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
  PlaySfx(kSfxStgBreak);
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
  PlaySfx(kSfxStgSwing);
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
  PlaySfx(kSfxStgDive);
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
  PlaySfx(kSfxStgChrg);
  StrCharge(w, i);
}
void SetStrBlock(EnemyWorld& w, int i) {
  SetLoBit(w.ob.stat1[i], obstat1_a::Blocked, true);
  SetNmeAnim2(w, i, kAnim_str_blok_anm, kAnimDel_str_blok_del);
  SetLoByte(w.ob.tmp1[i], kStrBlockc);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
  PlaySfx(kSfxStgBlok);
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
  PlaySfx(kSfxLightBody);
  SBoxHit(w, i, kAnim_box_hitlo_anm, kAnimDel_box_hitlo_del);
}
void SetBoxHithi(EnemyWorld& w, int i) {
  PlaySfx(kSfxLightHead);
  SBoxHit(w, i, kAnim_box_hithi_anm, kAnimDel_box_hithi_del);
}
void SetBoxKolo(EnemyWorld& w, int i) {
  PlaySfx(kSfxStrongBody);
  // The source branches into the STRONGMAN's ko tail here
  // (bra s_str_ko) — state 6 is box_koc too, so it lines up.
  SStrKo(w, i, kAnim_box_kolo_anm, kAnimDel_box_kolo_del);
}
void SetBoxKohi(EnemyWorld& w, int i) {
  PlaySfx(kSfxStrongHead);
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
  PlaySfx(kSfxHitGround);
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
  PlaySfx(kSfxHeadbutt);
  SetLoByte(w.ob.tmp1[i], kBoxHeadbc);
  w.throwFlg = 0xff;
  SetNmeAnim2(w, i, kAnim_box_headb_anm, kAnimDel_box_headb_del);
  MakeFace(w, i);
  NmeDetEndD0(w, i);
  EqualFeet(w, i);
  PlaySfx(kSfxBoxHeadb);
  BoxHeadbutt(w, i);
}
void SetBoxPunch(EnemyWorld& w, int i) {
  const int ph = HiByte(w.ob.tmp1[i]);  // combo stage 0..3
  PlaySfx(kBoxPnchSfx[ph]);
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
  PlaySfx(kSfxBoxCombo);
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
  PlaySfx(kSfxBoxBlok);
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
  PlaySfx(kSfxLightBody);
  SJudHit(w, i, kAnim_jud_hitlo_anm, kAnimDel_jud_hitlo_del);
}
void SetJudHithi(EnemyWorld& w, int i) {
  PlaySfx(kSfxLightHead);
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
  PlaySfx(kSfxStrongBody);
  SJudKo(w, i, kAnim_jud_kolo_anm, kAnimDel_jud_kolo_del, kJudKoc);
}
void SetJudKohi(EnemyWorld& w, int i) {
  PlaySfx(kSfxStrongHead);
  SJudKo(w, i, kAnim_jud_kohi_anm, kAnimDel_jud_kohi_del, kJudKoc);
}
void SetJudDead(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_jud_dead_anm, kAnimDel_jud_dead_del);
  SetLoByte(w.ob.tmp1[i], kJudDeadc);
  NmeDetEndD0(w, i);
  Gc2(w);
  SetNmeInv(w, i);
  PlaySfx(kSfxHitGround);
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
  PlaySfx(kSfxOverhead);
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
  PlaySfx(kSfxSpinThrow);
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
  PlaySfx(kSfxJudBlok);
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
  PlaySfx(kSfxLightBody);
  SQuaHit(w, i, kAnim_qua_hitl1_anm, kAnimDel_qua_hitl1_del);
}
void SetQuaHitlo2(EnemyWorld& w, int i) {
  PlaySfx(kSfxStrongBody);
  SQuaHit(w, i, kAnim_qua_hitl2_anm, kAnimDel_qua_hitl2_del);
}
void SetQuaHithi1(EnemyWorld& w, int i) {
  PlaySfx(kSfxLightHead);
  SQuaHit(w, i, kAnim_qua_hith1_anm, kAnimDel_qua_hith1_del);
}
void SetQuaHithi2(EnemyWorld& w, int i) {
  PlaySfx(kSfxStrongHead);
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
  PlaySfx(kSfxQuaSlash);
  SQua1(w, i, kAnim_qua_slsh_anm, kAnimDel_qua_slsh_del);
}
void SetQuaForwrd(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], kQuaForwrdc);
  PlaySfx(kSfxQuaFrwrd);
  SQua1(w, i, kAnim_qua_stab_anm, kAnimDel_qua_stab_del);
}
void SetQuaBakwrd(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], kQuaBakwrdc);
  PlaySfx(kSfxQuaBkwrd);
  SQua1(w, i, kAnim_qua_stab_anm, kAnimDel_qua_stab_del);
}
void SetQuaJump(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  ob.tmp2[i] = 0;
  SetHiByte(ob.tmp1[i], 0);
  SetLoByte(ob.tmp1[i], kQuaJumpc);
  w.quaSlshFlg = 0;
  PlaySfx(kSfxQuaJump);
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
      PlaySfx(kSfxQuaJumps);
    }
    // dbox 0,-$60,$26,$38 / d3=$26 / ndt_23
    NmeDetBase(w, i, 0x26, 0, -0x60, 0x26, 0x38, -23);
  } else {
    NmeDetEndD0(w, i);
  }
}
void QuaSlash(EnemyWorld& w, int i) {
  QuaAnim(w, i);
  if (w.newNmeFrm && LoByte(w.ob.tmp7[i]) == 6)
    PlaySfx(kSfxQuaSlash1);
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
    w.newNmePan = true;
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
  PlaySfx(kSfxLightBody);
  // ORIGINAL BUG, preserved: set_tra_hitlo branches into
  // judo's s_jud_hit, which writes state code 4 (jud_hitc).
  // For travers that is tra_kickc, so a light body hit makes
  // travers run the tra_kick control routine (with the hitlo
  // animation) next frame — and it calls gc2, which no other
  // travers setter does.
  SJudHit(w, i, kAnim_tra_hitlo_anm, kAnimDel_tra_hitlo_del);
}
void SetTraHithi(EnemyWorld& w, int i) {
  PlaySfx(kSfxLightHead);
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
  PlaySfx(kSfxStrongBody);
  STraKo(w, i, kAnim_tra_kodm_anm, kAnimDel_tra_kodm_del);
}
void SetTraKolo(EnemyWorld& w, int i) {
  PlaySfx(kSfxStrongBody);
  STraKo(w, i, kAnim_tra_kolo_anm, kAnimDel_tra_kolo_del);
}
void SetTraKohi(EnemyWorld& w, int i) {
  PlaySfx(kSfxStrongHead);
  STraKo(w, i, kAnim_tra_kohi_anm, kAnimDel_tra_kohi_del);
}
void SetTraDead(EnemyWorld& w, int i) {
  SetNmeAnim2(w, i, kAnim_tra_dead_anm, kAnimDel_tra_dead_del);
  SetLoByte(w.ob.tmp1[i], kTraDeadc);
  NmeDetEndD0(w, i);
  SetNmeInv(w, i);
  PlaySfx(kSfxHitGround);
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
  PlaySfx(kSfxTraBlok);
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
  PlaySfx(kSfxTraButt);
  TraHeadb(w, i);
}
void SetTraPunch(EnemyWorld& w, int i) {
  SetLoByte(w.ob.tmp1[i], kTraPunchc);
  PlaySfx(kSfxTraPunch);
  STra1(w, i, kAnim_tra_pnch_anm, kAnimDel_tra_pnch_del);
}
void SetTraKick(EnemyWorld& w, int i) {
  // ORIGINAL BUG, preserved: set_tra_kick writes tra_punchc,
  // not tra_kickc, so the kick anim runs under the punch
  // control routine (which just plays it out). The tra_kick
  // handler below is only reached via the state-4 write in
  // SetTraHitlo.
  SetLoByte(w.ob.tmp1[i], kTraPunchc);
  PlaySfx(kSfxTraKick);
  STra1(w, i, kAnim_tra_kick_anm, kAnimDel_tra_kick_del);
}
void SetTraJump(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  ob.tmp2[i] = 0;
  SetHiByte(ob.tmp3[i], 0);
  SetLoByte(ob.tmp1[i], kTraJumpc);
  PlaySfx(kSfxTraJump);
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
    NmeDetBase(w, i, 0x2e, 0, -0x2c, 0x2e, 0x20, -26);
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
    w.newNmePan = true;
    w.nmeNumber = 3;
    w.bossOn = true;
    PlayMusic(kMusicBoss);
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
    w.newNmePan = true;
    w.nmeNumber = 0;
    w.bossPhase = 0;
    w.bossOn = true;
    PlayMusic(kMusicBoss);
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
    w.newNmePan = true;
    w.nmeNumber = 1;
    w.bossPhase = 0;
    w.bossOn = true;
    PlayMusic(kMusicBoss);
    if (w.kynetteFlg == 0) {
      w.kynetteFlg = 0xff;
      SetKynettePalette(w);  // kyn_pal -> pal4, once ever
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
      w.newNmePan = true;
      w.nmeNumber = 2;
      w.bossPhase = 0;
      w.bossOn = true;
      PlayMusic(kMusicBoss);
    }
    BoxAnim2(w, i, kAnim_box_stnd_anm);
    return;
  }
  Nr26Main(w, i);
}

}  // namespace openstallone
