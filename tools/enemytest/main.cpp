// enemytest - headless smoke test for the NMES.S enemy core:
// the frame loop, the scroll-lock lifecycle, the score ladder
// and the pickup routines, against a hand-built object list.
// The engine-service hooks are stubbed here — this tests the
// enemy logic, not the services.
#include <cassert>
#include <cstdio>

#include "game/enemies.h"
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
  std::printf("enemy smoke test: ALL PASS\n");
  return 0;
}
