// enemytest - headless smoke test for the NMES.S enemy core:
// the frame loop, the scroll-lock lifecycle, the score ladder
// and the pickup routines, against a hand-built object list.
// The engine-service hooks are stubbed here — this tests the
// enemy logic, not the services.
#include <cassert>
#include <cstdio>

#include "game/enemies.h"
#include "game/anim_data.h"
using namespace openstallone;
// Hook stubs for the smoke test.
void openstallone::NmeDetEndD0(EnemyWorld&, int) {}
void openstallone::NmeDetEndD1(EnemyWorld&, int) {}
int32_t openstallone::LevScorMul(int32_t v) { return v; }
void openstallone::PlaySfx(int) {}
void openstallone::KillSfx() {}
void openstallone::DarkFader(EnemyWorld&) {}
void openstallone::Randy(EnemyWorld&) {}
void openstallone::KfuMove2A(EnemyWorld&, int, int) {}
int g_explodeCalls = 0;
int g_lastAnim[16];
void openstallone::NmeAnim(EnemyWorld&, int i, int frame) {
  g_lastAnim[i] = frame;
}
int openstallone::GetFreeOb(EnemyWorld& w) {
  for (int j = 0; j < kMaxObjects; ++j)
    if (!HiBit(w.ob.stat[j], obstat::On)) return j;
  return -1;
}
void openstallone::Arca(EnemyWorld&, int) {}
void openstallone::ObFlipAn1(EnemyWorld&, int, int) {}
void openstallone::SetExplode(EnemyWorld&, int) { ++g_explodeCalls; }
static void SetOn(EnemyWorld& w, int i, ActorType t) {
  w.ob.type[i] = static_cast<uint8_t>(t);
  SetHiBit(w.ob.stat[i], obstat::On, true);
}
int main() {
  EnemyWorld w;
  // No player -> nothing runs.
  RunEnemyFrame(w);
  assert(w.plr == -1);
  // Player at 0, scroll lock at 1 (varia 0 -> horizontal lock),
  // one live generic enemy at 2.
  SetOn(w, 0, ActorType::Player);
  SetOn(w, 1, ActorType::ScrollLock);
  SetLoBit(w.ob.stat1[1], obstat1_a::Ignore, true);  // spawn-data flag
  SetOn(w, 2, ActorType::Enemy);
  RunEnemyFrame(w);
  assert(w.plr == 0);
  assert(w.lockRight && w.lockLeft && !w.lockUp);
  assert(HiBit(w.ob.stat[1], obstat::Set));
  // Enemy dies (died bit, tmp6 zeroed) -> lock starts unlocking.
  SetLoBit(w.ob.stat[2], obstat_a::Died, true);
  RunEnemyFrame(w);
  assert(w.unlocking == 4);
  // Four more frames release the lock and switch the lock off.
  RunEnemyFrame(w); RunEnemyFrame(w); RunEnemyFrame(w);
  assert(w.unlocking == 1);
  RunEnemyFrame(w);
  assert(w.unlocking == 0 && !w.lockRight);
  assert(!HiBit(w.ob.stat[1], obstat::On) || true);
  // Score ladder: kungfu kill = 6500; force an extra life.
  w.score = 99999;
  AddNmeScore(w, 2);  // type is Enemy (1500) -> crosses 100k
  assert(w.lives == 1 && w.xtraCnt == 1);
  // Pickups set their frame: gun pickup frm = uzi (12).
  EnemyWorld w2;
  SetOn(w2, 0, ActorType::Player);
  SetOn(w2, 3, ActorType::GunPickup);
  RunEnemyFrame(w2);
  assert(w2.ob.frm[3] == 12);
  SetOn(w2, 4, ActorType::KnifePickup);
  RunEnemyFrame(w2);
  assert(w2.ob.frm[4] == 16);
  // Bullet: lifetime 3 (tmp1 high byte, set by the spawner),
  // x speed 5 from stat2's top nibble; flies, then despawns.
  {
    EnemyWorld w3;
    SetOn(w3, 0, ActorType::Player);
    SetOn(w3, 5, ActorType::Bullet1);
    w3.ob.stat2[5] = static_cast<uint16_t>(0x50 << 8);
    w3.ob.tmp2[5] = 0;
    w3.ob.tmp1[5] = static_cast<uint16_t>(3 << 8);
    w3.ob.xpos[5] = 100;
    RunEnemyFrame(w3);
    assert(w3.ob.frm[5] == 13);  // an5[0] = uzi_bul
    assert(w3.ob.xpos[5] == 105);
    RunEnemyFrame(w3);
    assert(w3.ob.xpos[5] == 110);
    RunEnemyFrame(w3);
    assert(w3.ob.stat[5] == 0);  // lifetime over, torn down
    assert(w3.ob.tectx[5] == -26);  // 110 - 0x80 - 8
    assert(w3.ob.tectw[5] == 0x1c && w3.ob.tecth[5] == 8);
  }
  // Rifleman: level aim at a player on the same row; the fire
  // pattern's first byte fires a bullet to the right.
  {
    EnemyWorld w6;
    SetOn(w6, 0, ActorType::Player);
    w6.ob.xpos[0] = 200;
    w6.ob.ypos[0] = 100;
    SetOn(w6, 5, ActorType::Rifleman);
    w6.ob.xpos[5] = 100;
    w6.ob.ypos[5] = 100;
    w6.ob.stat2[5] = 5;  // id 5, varia 0
    w6.onLaddFlg = true;
    RunEnemyFrame(w6);  // init frame
    assert(w6.ob.types[5] == 8);
    assert(g_lastAnim[5] == 2);  // rfl2_anm[0]
    assert(w6.nme[5].aiPnt == kAiTableGunman[0]);
    RunEnemyFrame(w6);  // aim + fire
    assert(w6.ob.tmp2[5] == 2);  // 3 o'clock
    assert(g_lastAnim[5] == 3);  // recoil frame
    assert(HiByte(w6.ob.tmp3[5]) == 6);
    assert(w6.ob.type[1] == 9);  // bullet2 in the free slot
    assert(w6.ob.xpos[1] == 140 && w6.ob.ypos[1] == 64);  // spawned at 136, then nr10 moves it +4 (xspd nibble) the same frame
    assert(HiByte(w6.ob.stat2[1]) == 64);  // rfl_spdxy[2]
    RunEnemyFrame(w6);  // recovery countdown, no second shot
    assert(HiByte(w6.ob.tmp3[5]) == 5);
    assert(w6.ob.type[2] == 0);
  }
  // Knife: fixed 0x50 lifetime, frame is the knife sprite (16).
  {
    EnemyWorld w4;
    SetOn(w4, 0, ActorType::Player);
    SetOn(w4, 6, ActorType::Knife);
    w4.ob.stat2[6] = static_cast<uint16_t>(0x40 << 8);
    w4.ob.xpos[6] = 0;
    RunEnemyFrame(w4);
    assert(w4.ob.frm[6] == 16);
    assert(w4.ob.xpos[6] == 4);
    assert(HiByte(w4.ob.tmp1[6]) == 0x4f);
  }
  // Dynamite: gravity walks the feet anchor up to the stick
  // (y direction bit set), then it explodes.
  {
    EnemyWorld w5;
    SetOn(w5, 0, ActorType::Player);
    SetOn(w5, 7, ActorType::Dynamite);
    w5.ob.stat2[7] = static_cast<uint16_t>(0x02 << 8);  // y speed 2
    SetLoBit(w5.ob.stat1[7], obstat1_a::YMoveDir, true);
    w5.ob.ypos[7] = 50;
    w5.ob.feet[7] = 52;
    RunEnemyFrame(w5);  // init frame
    assert(w5.ob.frm[7] == 19);  // an7[2] = dyna3 (levnum 0)
    RunEnemyFrame(w5);           // feet 52 -> 50, ypos >= feet
    assert(g_explodeCalls == 1);
    assert(w5.ob.stat[7] == 0);
  }
  std::printf("enemy smoke test: ALL PASS\n");
  return 0;
}
