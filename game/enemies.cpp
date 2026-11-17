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
  if (ob.nmeInv[i] == 0) {
    SetLoBit(ob.stat[i], obstat_a::Null, false);
    SetHiBit(ob.stat1[i], obstat1::Invul, false);
    SetHiBit(ob.stat[i], obstat::Ouch, false);
    SetHiBit(ob.stat1[i], obstat1::Hit, false);  // clr_hit
    return;
  }
  ob.stat[i] = static_cast<uint16_t>(ob.stat[i] ^ 0x0080);  // obnull_ao
  ob.nmeInv[i]--;
}

// nme_hit: hit-reaction countdown; falls through to dispatch.
void NmeHit(EnemyWorld& w, int i) {
  Objects& ob = w.ob;
  if (ob.nmeHitDn[i] == 0) {
    SetHiBit(ob.stat1[i], obstat1::Hit, false);  // clr_hit
    return;
  }
  ob.nmeHitDn[i]--;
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
    nullptr,        // 1 nr2 lift
    nullptr,        // 2 nr3 kungfu
    Nr4ScrollLock,  // 3 nr4 scroll lock
    Nr5Detect,      // 4 nr5 debug (compiled out)
    Nr6GunPickup,   // 5 nr6 gun pickup
    Nr7KnifePickup, // 6 nr7 knife pickup
    Nr8Bullet,      // 7 nr8 uzi bullets
    nullptr,        // 8 nr9 rifleman
    nullptr,        // 9 nr10 rifleman bullets
    Nr11Knife,      // 10 nr11 knife
    nullptr,        // 11 nr12 dynamite man
    Nr13Dynamite,   // 12 nr13 dynamite
    nullptr,        // 13 nr14 explosion
    nullptr,        // 14 nr15 knifethrower (dumb)
    Nr11Knife,      // 15 nr11 (alias) thrower's knife
    nullptr,        // 16 nr16 rockthrower
    nullptr,        // 17 nr17 rock
    nullptr,        // 18 nr18 rockpile
    nullptr,        // 19 nr19 uzi gunman
    Nr8Bullet,      // 20 nr8 (alias) uzi bullets
    nullptr,        // 21 nr20 generic enemy
    nullptr,        // 22 nr21 knifethrower (smart)
    nullptr,        // 23 nr22 avalanche boss
    nullptr,        // 24 nr23 avalanche head
    nullptr,        // 25 nr24 campfire
    nullptr,        // 26 nr25 strongman
    nullptr,        // 27 nr26 boxer
    nullptr,        // 28 nr27 judo
    nullptr,        // 29 nr28 qualen boss
    nullptr,        // 30 nr29 travers boss
    nullptr,        // 31 nr30 rifleman 2
    nullptr,        // 32 nr31 log
    nullptr,        // 33 nr32 splash
    nullptr,        // 34 nr33 log 2
    nullptr,        // 35 nr34 waterfall splash
    nullptr,        // 36 nr35 bat generator
    nullptr,        // 37 nr36 bat
    nullptr,        // 38 nr37 stalagmite
    nullptr,        // 39 nr38 rockfall generator
    nullptr,        // 40 nr39 rockfall
    nullptr,        // 41 nr40 chopper boss
    nullptr,        // 42 nr41 plank
    nullptr,        // 43 nr42 ledge
    nullptr,        // 44 nr43 ice
    nullptr,        // 45 nr44 money case
    nullptr,        // 46 nr45 chopper rifleman
    nullptr,        // 47 nr46 chopper dynamite
    nullptr,        // 48 nr47 strongman boss
    nullptr,        // 49 nr48 kungfu boss
    nullptr,        // 50 nr49 boxer boss
    nullptr,        // 51 nr50 level change
    nullptr,        // 52 nr51 chopper damage
    nullptr,        // 53 nr52 chopper flame
    nullptr,        // 54 nr53 chopper glass
};

}  // namespace openstallone
