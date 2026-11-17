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
// One nme*_data record (CLIFHANG.S: ds.b 48, zeroed RAM).
// Field offsets from the NMES.S equate block; the ai pointer
// (offset 22, a long in the original) is a real pointer here.
// Words are big-endian in the byte array, as on the 68000.
struct NmeRecord {
  uint8_t b[48]{};
  const int8_t* aiPnt = nullptr;  // nme_ai_pnt (offset 22)
  uint16_t Word(int off) const {
    return static_cast<uint16_t>((b[off] << 8) | b[off + 1]);
  }
  void SetWord(int off, uint16_t v) {
    b[off] = static_cast<uint8_t>(v >> 8);
    b[off + 1] = static_cast<uint8_t>(v);
  }
  uint8_t Byte(int off) const { return b[off]; }
  void SetByte(int off, uint8_t v) { b[off] = v; }
};
namespace nme_rec {
inline constexpr int kAct = 0;       // .w
inline constexpr int kSpd = 2;       // .w
inline constexpr int kWflg = 4;      // .b
inline constexpr int kJoydex = 5;    // .b
inline constexpr int kXfrm = 6;      // .w
inline constexpr int kXto = 8;       // .w
inline constexpr int kKfuDex = 10;   // .b
inline constexpr int kKfuDel = 11;   // .b
inline constexpr int kKfuWspd = 14;  // .w
inline constexpr int kHitVal = 16;   // .w
inline constexpr int kHomeX = 18;    // .b
inline constexpr int kHomeZ = 19;    // .b
inline constexpr int kWalk = 20;     // .b
inline constexpr int kWalkS = 21;    // .b
inline constexpr int kChkJoy = 26;   // .b
inline constexpr int kDelay = 27;    // .b (aliases nme_ids)
inline constexpr int kAttking = 28;  // .b
inline constexpr int k2lr = 29;      // .b
inline constexpr int kOside = 30;    // .b
inline constexpr int kInv = 31;      // .b
inline constexpr int kHitDn = 32;    // .b
inline constexpr int kLastX = 34;    // .w
inline constexpr int kLastY = 36;    // .w
}  // namespace nme_rec

struct EnemyWorld {
  Objects ob;
  NmeRecord nme[kMaxObjects];  // nme1_data..nme16_data, by id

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
  int16_t mapXP = 0;       // map_x_p
  int16_t pixXB = 0;       // pix_x_b
  int16_t pixYB = 0;       // pix_y_b
  bool onLaddFlg = false;  // on_ladd_flg
  bool chopFire = false;   // chop_fire
  bool newNmeFrm = false;  // new_nme_frm
  const int16_t* curAnm = nullptr;  // a4 at rfl_anim/rfl_fire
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
// The sprite engine's frame draw (nme_anim): shows sequence
// frame `frame` on object i using the current sprite tables.
void NmeAnim(EnemyWorld& w, int i, int frame);
// GAME.S get_free_ob: a free object slot, or -1 when full.
int GetFreeOb(EnemyWorld& w);
// NMES.S helpers owned by later batches: the dynamite arc, the
// frame-flip animation step, and the explosion spawner.
void Arca(EnemyWorld& w, int i);
void ObFlipAn1(EnemyWorld& w, int i, int frame);
void SetExplode(EnemyWorld& w, int i);

// Sound ids (CLIFHANG.S equates).
inline constexpr int kSfxExtraMan = -1;  // TODO: value from GEMS batch
inline constexpr int kSfxGunD = 63;      // gun_d_s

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
void Nr9Rifleman(EnemyWorld& w, int i);
void Nr10RflBullet(EnemyWorld& w, int i);
void Nr11Knife(EnemyWorld& w, int i);
void Nr13Dynamite(EnemyWorld& w, int i);
void Nr30Rifleman2(EnemyWorld& w, int i);

// Enemy data records and type declaration.
int GetNmeId(const EnemyWorld& w, int i);
NmeRecord& NmeDataFor(EnemyWorld& w, int i);
void DeclareType(EnemyWorld& w, int i);
void SetType(EnemyWorld& w, int i, int type);
void SetShadow(EnemyWorld& w, int i);
void GetAiTable(EnemyWorld& w, int i, const int8_t* const* table);
// Detection-box writers (the dbox macro only loads their
// parameters into registers). Base2 is camera-relative.
void NmeDetBase(EnemyWorld& w, int i, int d3, int dx, int dy, int bw, int bh,
                int ndt);
void NmeDetBase2(EnemyWorld& w, int i, int d3, int dx, int dy, int bw, int bh,
                 int ndt);
// Record state resets.
void NmeClr(EnemyWorld& w, int i);
void NmeClrClr(EnemyWorld& w, int i);
void NmeClrBit(NmeRecord& rec);
// Animation engine (sequences are frame/delay list pairs).
void SetNmeAnim(EnemyWorld& w, int i, const int16_t* anm, const uint8_t* del);
void SetNmeAnim2(EnemyWorld& w, int i, const int16_t* anm, const uint8_t* del);
void Nme1Frame(EnemyWorld& w, int i, const int16_t* anm);
void NmeAnimater(EnemyWorld& w, int i);
// Facing and proximity (the yes/no flag tests return bool:
// the originals signal through the tas idiom on the yes/no
// bytes, which on Genesis hardware only sets the flags).
void MakeFace(EnemyWorld& w, int i);
int GetObX(const EnemyWorld& w, int obj);
int GetObY(const EnemyWorld& w, int obj);
int GetObZ(const EnemyWorld& w, int obj);
bool GetProxX(const EnemyWorld& w, int i, int dist);
bool GetProxY(const EnemyWorld& w, int i, int dist);
bool GetProxZ(const EnemyWorld& w, int i, int dist);
bool GetAbovBelo(const EnemyWorld& w, int i);
// Rifleman support.
void RflAnim(EnemyWorld& w, int i, const int16_t* anm);
void RflFire(EnemyWorld& w, int i);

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
