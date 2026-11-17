// OpenStallone — enemy control (NMES.S).
//
// The enemy core runs once per frame (ob_control): it finds
// the player object, then walks the object list top-down. Each
// live object passes the dead / hit / invulnerable pre-checks
// and is dispatched through the nme_rout table by actor type.
// The original routines end by branching back into the loop
// (nm_nxt, which also rolls the two random counters); here the
// loop is a function and the routines are plain calls.
//
// Ported so far: the core loop and pre-checks, the shared
// helpers (get_frm family, get_varia, turn_ob_off, score), and
// the first actor routines (scroll lock, the two pickups, the
// disabled debug object). The rest of the table is filled in
// batch by batch; unported entries are nullptr and dispatch
// skips them.
#pragma once

#include <cstdint>

#include "game/objects.h"

namespace openstallone {

// Game-world state the enemy code reads and writes. Fields the
// wider game owns (score, lives, level) live here too — this is
// the shared RAM the original keeps in loose globals.
struct EnemyWorld {
  Objects ob;

  int16_t plr = -1;        // player object index (plr)
  uint16_t rndseed = 0;    // rndseed
  uint16_t nrndnum = 0;    // nrndnum
  uint16_t nrndnum2 = 0;   // nrndnum2
  uint8_t second = 0;      // frame-timer byte (second)

  int32_t score = 0;       // score
  uint8_t lives = 0;       // lives
  uint8_t xtraCnt = 0;     // xtra_cnt (extra-life stage)

  int16_t levnum = 0;      // levnum
  int16_t newLevel = 0;    // new_level
  int16_t nmiPhase = 0;    // nmi_phase
  bool bossOn = false;     // boss_on
  bool newNmePan = false;  // new_nme_pan

  // Chopper-level state the projectile code branches on, and
  // the camera's map position (map_y_p). The yes/no bytes are
  // the detection routines' result flags (tas targets).
  bool chopFlg = false;    // chop_flg
  bool chopFreak = false;  // chop_freak
  int16_t mapYP = 0;       // map_y_p
  uint8_t yesFlag = 0;     // yes
  uint8_t noFlag = 0;      // no

  // Scroll-lock state (nr4 and the camera code).
  uint8_t unlocking = 0;   // unlocking
  bool lockRight = false, lockLeft = false;
  bool lockUp = false, lockDown = false;
  bool tlockRight = false, tlockLeft = false;
  bool tlockUp = false, tlockDown = false;

  // Spawn bookkeeping turn_ob_off maintains.
  int16_t obOnList[kMaxObjects];   // ob_on_list (-1 = free)
  uint8_t obsOnOff[256];           // obs_onoff, indexed by tmp9a
  EnemyWorld() {
    for (auto& v : obOnList) v = -1;
  }
};

// ---- Engine services (defined by other batches) ----
// DETECT.S: tear down object i's detection registrations.
void NmeDetEndD0(EnemyWorld& w, int i);
void NmeDetEndD1(EnemyWorld& w, int i);
// GAME.S: score multiplier for the current level.
int32_t LevScorMul(int32_t value);
// Sound: the sfx macro and the chopper/level-change helpers.
void PlaySfx(int sfxId);
void KillSfx();
void DarkFader(EnemyWorld& w);
// MAIN.S/GAME.S random source used to reseed the counters.
void Randy(EnemyWorld& w);
// NMES.S kungfu helper used by the hit reaction (kungfu batch).
void KfuMove2A(EnemyWorld& w, int i, int d7);
// DETECT.S: run object i's detection set (the dbox macro only
// loads these parameters into registers for this call).
void NmeDetBase(EnemyWorld& w, int i, int d3, int dx, int dy, int bw, int bh,
                int ndt);
// NMES.S helpers owned by later batches: the dynamite arc, the
// frame-flip animation step, and the explosion spawner.
void Arca(EnemyWorld& w, int i);
void ObFlipAn1(EnemyWorld& w, int i, int frame);
void SetExplode(EnemyWorld& w, int i);

// Sound id for the extra-life jingle (sfx xtraman_s).
inline constexpr int kSfxExtraMan = -1;  // TODO: value from GEMS batch

// ---- The enemy core (NMES.S) ----
// One frame of enemy control (ob_control + nm_l1 + nm_nxt).
void RunEnemyFrame(EnemyWorld& w);
// get_frm / get_frm1: set object i's frame (and offsets) from
// the per-type animation tables, entry frmIdx.
void GetFrm(EnemyWorld& w, int i, int frmIdx);
void GetFrm1(EnemyWorld& w, int i, int frmIdx);
// get_varia: the object's 3-bit "variation" field.
int GetVaria(const EnemyWorld& w, int i);
// turn_ob_off: permanently deactivate object i's spawn slot.
void TurnObOff(EnemyWorld& w, int i);
// Score: add_nme_score (+ add_score's extra-life ladder).
void AddNmeScore(EnemyWorld& w, int i);
void AddScore(EnemyWorld& w, int32_t value);
// Boss/level-change helpers from the death path.
void BossClr(EnemyWorld& w);
void ChangeLev(EnemyWorld& w);

// Actor routines (nme_rout entries). Signature matches the
// dispatch table; i is the object index.
using ActorFn = void (*)(EnemyWorld& w, int i);
extern const ActorFn kActorRout[55];

void Nr4ScrollLock(EnemyWorld& w, int i);
void Nr5Detect(EnemyWorld& w, int i);
void Nr6GunPickup(EnemyWorld& w, int i);
void Nr7KnifePickup(EnemyWorld& w, int i);
void Nr8Bullet(EnemyWorld& w, int i);
void Nr11Knife(EnemyWorld& w, int i);
void Nr13Dynamite(EnemyWorld& w, int i);

// Movement helpers (NMES.S support section). Speeds are the
// nibbles packed into stat2's high byte: x in the top nibble,
// y in the bottom. The _1 variants invert the direction sense;
// the _f variant moves the feet anchor with the object.
int GetXSpd(const EnemyWorld& w, int i);
int GetYSpd(const EnemyWorld& w, int i);
void MoveObX(EnemyWorld& w, int i);
void MoveObX1(EnemyWorld& w, int i);
void MoveObY(EnemyWorld& w, int i);
void MoveObYF(EnemyWorld& w, int i);
void MoveObY1(EnemyWorld& w, int i);
void MoveXFace(EnemyWorld& w, int i, int d7);
void MoveXNface(EnemyWorld& w, int i, int d7);
void Get1stFrm(EnemyWorld& w, int obj);

}  // namespace openstallone
