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

#include <cstddef>
#include <cstdint>

#include "game/ai_data.h"
#include "game/objects.h"

namespace openstallone {

struct EnemyWorld;
// Actor routine signature (the nme_rout dispatch entries).
using ActorFn = void (*)(EnemyWorld& w, int i);

// Game-world state the enemy code reads and writes. Fields the
// wider game owns (score, lives, level) live here too — this is
// the shared RAM the original keeps in loose globals.
// One nme*_data record (CLIFHANG.S: ds.b 48, zeroed RAM).
// Field offsets from the NMES.S equate block; the ai pointer
// (offset 22, a long in the original) is a real pointer here.
// Words are big-endian in the byte array, as on the 68000.
struct NmeRecord {
  uint8_t b[48]{};
  const int8_t* aiPnt = nullptr;     // nme_ai_pnt (offset 22)
  const AiEntry* aiTable = nullptr;  // aiPnt as a move table
  const uint8_t* actTab = nullptr;   // nme_act as a joy list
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

// ---- Trigger/spawn system (TRIGGER.S) ----
// One spawn-table entry (trig_len = 8 bytes in the
// original layout, TRIGEQUS.S) and its data entry
// (trig_dat_len = 14). The terminator entry has
// pal/typ both 0xFF.
struct TriggerDef {
  int8_t pal;
  uint8_t typ;
  int16_t x, y;
  uint8_t nrg, varia;
};
struct TriggerDat {
  uint16_t st, st1, st2, ram;
  uint8_t tmp1, tmp1a, tmp2, tmp2a, tmp3, tmp3a;
};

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
  // Campfire globals (GAME.S): lit by proximity.
  uint8_t campfireOn = 0, campfireLr = 0, campfireUpdn = 0;
  int16_t campfireX = 0, campfireY = 0;
  // Avalanche globals (FLUFF/NMES): the boss drives plane B.
  bool dnldAva = false;
  uint8_t avaSpeed = 0, bFxNum = 0;
  int16_t avaAx = 0, avaBx = 0, avaX = 0, avaY = 0, avaPos = 0;
  uint16_t avaScrlB = 0;
  // Lift / player-carry state (GAME.S globals).
  bool plrFalldeath = false, disabLeftright = false;
  uint8_t ledgeFallFlg = 0;
  int16_t plrXSpd = 0, plrYSpd = 0;
  // Prop/generator globals (NMES.S).
  int8_t logStage = 0;    // log_stage: shared log cycle flag
  uint8_t batId = 0;      // bat_id: batgen spawn counter
  bool batsOn = false;    // bats_on
  bool onLift = false;    // on_lift
  uint8_t jumpFlg = 0;    // jump_flg (GAME.S player state)
  int16_t pixX = 0;       // pix_x: plane pixel scroll
  uint8_t chopNrg = 0;    // chop_nrg: chopper boss energy
  uint8_t cchopThrow = 0; // cchop_throw: chopper throw mode
  // Boss-fight globals (NMES.S loose RAM).
  uint8_t nmeNumber = 0;   // nme_number: boss index for the HUD
  uint8_t bossPhase = 0;   // boss_phase: AI escalation stage
  uint8_t qualenDead = 0;  // qualen_dead: nr28 death-fall latch
  uint8_t quaSlshFlg = 0;  // qua_slsh_flg: jump-slash sfx latch
  uint8_t traversHit = 0;  // travers_hit: getups before varia up
  uint8_t kynetteFlg = 0;  // kynette_flg: one-shot palette latch
  // Grab/throw state (NMES.S/DETECT.S loose RAM).
  uint8_t throwFlg = 0;    // throw_flg: grab/throw in flight
  uint8_t thrownFlg = 0;   // thrown_flg: player has been thrown
  uint8_t plrBeenHit = 0;  // plr_been_hit: boxer combo latch
  uint8_t fallFlg = 0;     // fall_flg (GAME.S player state)
  uint8_t invincible = 0;  // invincible (GAME.S player state)
  uint8_t plrNrg = 0;      // plr_nrg: lethal-damage threshold
  uint8_t plrEnergy = 0;   // plr_energy: player health byte
  int16_t throwX = 0;      // throw_x: grabbed player's held x
  int16_t throwY = 0;      // throw_y: grabbed player's held y
  int16_t throwFrm = 0;    // throw_frm: grabbed player's frame
  // Chopper dynamite thrower state (nr46; set by nr40).
  uint8_t chopThrow = 0;   // chop_throw: throw pattern selector
  uint8_t chopIdleCnt = 0; // chop_idlecnt
  // Chopper boss state (nr40 loose RAM).
  uint8_t chopNewai = 0, chopDex = 0, chopFlash = 0;
  // (chop_freak itself is the int8_t field below: nr40 sets
  // it to -1/1 and tests the sign; the dynamite code reads
  // it as a boolean.)
  uint8_t chopLanded = 0, chopMoveto = 0, chopHd = 0;
  int8_t chopPhase = 0;    // chop_phase (c_* state codes)
  uint8_t chopNme = 0, chopIdleset = 0, chopScratch8 = 0;
  int16_t chopHx = 0, chopHy = 0, chopHxO = 0, chopHyO = 0;
  uint8_t home1st = 0, homecdir = 0, homefdir = 0;
  int8_t maxn61oxs = 0, minn61oxs = 0, maxn61oys = 0, minn61oys = 0;
  bool plrHasDied = false;  // plr_has_died
  // Player mode/state bytes (GAME.S loose RAM).
  uint8_t undPlr[30]{};   // und_plr: 6x5 tile-attribute grid
  uint8_t deadFlag = 0;   // dead_flag
  uint8_t liftTDelay = 0; // lift_t_delay
  uint8_t fallDex = 0;    // fall_dex
  uint8_t edgeRFlg = 0, edgeLFlg = 0, edgeFFlg = 0;
  uint8_t ouchLeft = 0, ouchRight = 0;
  uint8_t jumped = 0, jkicked = 0, hohFlg = 0;
  uint8_t keelFlg = 0;    // keel_flg (carries values, e.g. 4)
  uint8_t jumpDex = 0;    // jump_dex
  uint8_t attackFlg = 0;  // attack_flg
  uint8_t gunFlg = 0, knifeFlg = 0;  // gun_flg / knife_flg
  uint8_t pickupFlg = 0, blockFlg = 0;  // pickup_flg / block_flg
  uint16_t joy1 = 0;      // joy1: pad state (bits up/dn/lft/rte/b/c/a)
  uint8_t stutter = 0, stutter2 = 0;
  int16_t pixXModL = 0, pixXModR = 0, pixYModU = 0, pixYModD = 0;
  int16_t plrX = 0, plrXP = 0, plrY = 0, plrYP = 0;
  int16_t feetXP1 = 0, feetXP2 = 0, feetYP1 = 0, feetYP2 = 0;
  uint8_t runFlg = 0, avaFlg = 0, avaFlg2 = 0, batsOn2 = 0;
  uint8_t hohFlgl = 0, hohFlgr = 0;
  uint8_t climbDel = 0, climbSdel = 0, climbDex = 0;
  uint8_t bullFlg = 0;
  int16_t bullSpd = 0;
  uint8_t punching = 0, kicking = 0, fireGun = 0, powerKick = 0;
  uint8_t plrPunching = 0, kickAgain = 0;
  uint8_t walked = 0, walkingUp = 0, walkingDn = 0;
  uint8_t walkingLft = 0, walkingRte = 0;
  int16_t walkLrSpd = 0, walkUdSpd = 0;
  uint8_t ladderDiag = 0, ladderUpdn = 0;
  uint8_t speshLock = 0;  // spesh_lock
  int32_t standCnt = 0;   // stand_cnt
  uint8_t runDel = 0, lJoy1 = 0;
  uint8_t xjmpFlg = 0;    // xjmp_flg
  uint8_t waterDeath = 0; // water_death
  uint8_t climbOnLadd = 0, climbOffLadd = 0;
  int8_t jumpXtra = 0;    // jump_xtra
  uint8_t plrJmoved = 0, jumpLim = 0, jumpDebo = 0;
  uint8_t punchkickDex = 0;
  bool tectHoh = false;   // tect_hoh
  int16_t feetYP1T = 0;   // feet_y_p1_t
  uint8_t disabWater = 0; // disab_water
  uint8_t pastFeet = 0;   // past_feet
  int16_t fallDistance = 0;
  bool disabTect = false; // disab_tect
  uint8_t teeterFlg = 0, teeterSide = 0;
  int8_t chopFreak = 0;    // chop_freak (sign matters to nr40)
  int16_t mapYP = 0;       // map_y_p
  // Level collision map (map_buff + detect_tab): raw map
  // bytes (big-endian block words, row-major), the row
  // width in bytes, and the per-block attribute table
  // indexed by (block word >> 3). Filled by the level
  // loader; null until then (probes report unblocked).
  const uint8_t* mapBuff = nullptr;
  int mapWideBytes = 0;
  const uint8_t* detectTab = nullptr;
  // Trigger system state (TRIGGER.S loose RAM).
  const TriggerDef* trigList = nullptr;  // trigger_tab
  const TriggerDat* trigDat = nullptr;   // trigger_tab_dat
  int otTab = 0, cotTab = 0, otdTab = 0, cotdTab = 0;
  int tmpsOt = 0, tmpsCot = 0, tmpsOtd = 0, tmpsCotd = 0;
  uint8_t otSet = 0, otSave = 0, otReset = 0, beenALock = 0;
  uint8_t obNumber = 0, cobNumber = 0, otCnt = 0;
  uint8_t tmpsObNum = 0, tmpsCobNum = 0;
  bool disabScroll = false;   // disab_scroll
  int16_t tAreaX1 = 0, tAreaX1a = 0, tAreaX2 = 0, tAreaX2a = 0;
  int16_t tAreaY1 = 0, tAreaY1a = 0, tAreaY2 = 0, tAreaY2a = 0;
  int16_t mapXP = 0;       // map_x_p
  int16_t pixXB = 0;       // pix_x_b
  int16_t pixYB = 0;       // pix_y_b
  bool onLaddFlg = false;  // on_ladd_flg
  bool chopFire = false;   // chop_fire
  bool newNmeFrm = false;  // new_nme_frm
  const int16_t* curAnm = nullptr;  // a4 at rfl_anim/rfl_fire
  uint8_t yesFlag = 0;     // yes
  uint8_t noFlag = 0;      // no

  // Master-AI state: the fake joypad byte the AI produces, the
  // player's current action word (gabe_action), the multi-
  // enemy counters, and walk_to's vector registers.
  int8_t nmeJoy = 0;             // nme_joy
  uint16_t gabeAction = 0;       // gabe_action
  uint8_t aiNode = 0;            // ai_node
  uint8_t aiNode2 = 0;           // ai_node2
  bool nmeWbail = false;         // nme_wbail
  const AiEntry* aiTableVec = nullptr;    // ai_table_vec
  const int16_t* aiWalkAnm = nullptr;     // ai_walk_anm_vec
  const uint8_t* aiWalkDel = nullptr;     // ai_walk_del_vec
  ActorFn aiAnmRout = nullptr;            // ai_anm_rout_vec
  int spriteSet = 0;             // nme_handles selection
  uint8_t knivesDropped = 0;     // knives_dropped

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
// GAME.S: score multiplier for the current level.
int32_t LevScorMul(int32_t value);
// Sound: the sfx macro and the chopper/level-change helpers.
void PlaySfx(int sfxId);
void KillSfx();
void DarkFader(EnemyWorld& w);
// MAIN.S/GAME.S random source used to reseed the counters.
void Randy(EnemyWorld& w);
// DETECT.S/NMES.S background probes (ported in
// enemies.cpp): true when the object's edge is blocked.
// They read the level collision map below.
bool OuLft(EnemyWorld& w, int i, int d1, int d3);
bool OuRte(EnemyWorld& w, int i, int d1, int d4);
// get_und_nme: the collision attribute byte of the map
// cell at byte offset d5 from the object's feet cell
// (d6 = vertical sub-offset of the sample point).
int GetUndNme(EnemyWorld& w, int i, int d5, int d6);
// The sprite engine's frame draw (nme_anim): shows sequence
// frame `frame` on object i using the current sprite tables.
void NmeAnim(EnemyWorld& w, int i, int frame);
// (kfu_para_g is ported in enemies.cpp; see below.)
// NMES.S helpers owned by later batches: the dynamite arc, the
// frame-flip animation step, and the explosion spawner.
void Arca(EnemyWorld& w, int i);
void ObFlipAn1(EnemyWorld& w, int i, int frame);
void SetExplode(EnemyWorld& w, int i);

// Sound ids (CLIFHANG.S equates).
inline constexpr int kSfxExtraMan = 48;  // extraman_s, CLIFHANG.S:132
inline constexpr int kSfxGunD = 63;      // gun_d_s
inline constexpr int kSfxMachineGun = 23;   // machinegun_s
inline constexpr int kSfxLightHead = 25;    // lighthead_s
inline constexpr int kSfxLightBody = 26;    // lightbody_s
inline constexpr int kSfxStrongBody = 28;   // strongbody_s
inline constexpr int kSfxHitGround = 29;    // hitground_s
inline constexpr int kSfxStrongHead = 27;   // stronghead_s
inline constexpr int kSfxKhkPunch = 54;     // khk_punch_sfx
inline constexpr int kSfxKhkLoKick = 14;    // khk_lokick_sfx
inline constexpr int kSfxKhkHiKick = 56;    // khk_hikick_sfx

// Joypad bit indices (CLIFHANG.S): action lists hold these,
// ai_joytable expands them through the bits table to masks.
inline constexpr int kJoyUp = 0, kJoyDown = 1, kJoyLeft = 2,
                     kJoyRight = 3, kJoyButB = 4, kJoyButC = 5,
                     kJoyButA = 6, kJoyBut0 = 8;
// Rockfall spawn (rf_set, NMES.S): used by the rockfall
// generator and as the chopper levels' rifle-fire gate.
void RfSet(EnemyWorld& w, int i);
// Music start (the GEMS `music` macro): the audio layer
// owns song playback; sfx go through PlaySfx.
void PlayMusic(int id);
// Stepping off a lift (soff3 / soff_lift, NMES.S): player
// physics, hooked until the player batch lands.
void Soff3(EnemyWorld& w, int i);
void SoffLift(EnemyWorld& w, int i);
// Lift carry detection (lift_detect, NMES.S) and the player
// carry nudges (mv_p_l1/mv_p_r1/mv_p_ulft/mv_p_dlft,
// GAME.S): both belong to the player physics system.
void LiftDetect(EnemyWorld& w, int i);  // ported (NMES.S)
void MvPL1(EnemyWorld& w, int i);
void MvPR1(EnemyWorld& w, int i);
void MvPUlft(EnemyWorld& w, int i);
void MvPDlft(EnemyWorld& w, int i);

// Sprite table selections (nme_handles et al).
inline constexpr int kSprNone = 0, kSprRfl = 1, kSprUzi = 2, kSprKfu = 3,
                     kSprKnf = 4, kSprExp = 5, kSprDyn = 6, kSprRok = 7,
                     kSprCmp = 8, kSprLog = 9, kSprBat = 10, kSprStr = 11,
                     kSprBox = 12, kSprJud = 13, kSprQua = 14, kSprTra = 15,
                     kSprRot = 16;
inline constexpr int kSfxStrThrow = 34, kSfxExplosion2 = 51;
// Knifeman / dynaman sfx (CLIFHANG.S).
inline constexpr int kSfxKnfJump = 37, kSfxKnfJumpk = 19,
                     kSfxKnfSlash = 24, kSfxKnfThrow = 10,
                     kSfxKnfBlock = 32, kSfxDynThrow = 9;
// Kungfu sfx (CLIFHANG.S).
inline constexpr int kSfxKfuJump = 37, kSfxKfuJumpk = 19,
                     kSfxKfuBackf = 37, kSfxKfuGroin = 10,
                     kSfxKfuSweep = 53, kSfxKfuPunch = 54,
                     kSfxKfuLoKick = 56, kSfxKfuHiKick = 13;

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

// Actor routines (nme_rout entries).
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
void Nr3KungFu(EnemyWorld& w, int i);
void Nr12Dynaman(EnemyWorld& w, int i);
void Nr14Explosion(EnemyWorld& w, int i);
void Nr15Knifeman1(EnemyWorld& w, int i);
void Nr16Rockman(EnemyWorld& w, int i);
void Nr17Rock(EnemyWorld& w, int i);
void Nr18Rockpile(EnemyWorld& w, int i);
void Nr24Campfire(EnemyWorld& w, int i);
void Nr22Avalanche(EnemyWorld& w, int i);
void Nr23Avahead(EnemyWorld& w, int i);
void SetAvaHead(EnemyWorld& w, int i);
void Nr2Lift(EnemyWorld& w, int i);
void MoveLiftX(EnemyWorld& w, int i);
void MoveLiftY(EnemyWorld& w, int i);
void MoveLiftX1(EnemyWorld& w, int i);
void MoveLiftY1(EnemyWorld& w, int i);
void Nr31Log(EnemyWorld& w, int i);
void Nr32Splash(EnemyWorld& w, int i);
void Nr33Log2(EnemyWorld& w, int i);
void Nr34Wfall(EnemyWorld& w, int i);
void Nr35Batgen(EnemyWorld& w, int i);
void Nr36Bat(EnemyWorld& w, int i);
void Nr37Stalag(EnemyWorld& w, int i);
void Nr38Rockgen(EnemyWorld& w, int i);
void Nr39Rockfall(EnemyWorld& w, int i);
void Nr41Plank(EnemyWorld& w, int i);
void Nr42Ledge(EnemyWorld& w, int i);
void Nr43Ice(EnemyWorld& w, int i);
void Nr44Case(EnemyWorld& w, int i);
// ---- Trigger/spawn system (TRIGGER.S) ----
void ClrObs(EnemyWorld& w);
void ClrOnOff(EnemyWorld& w);
void RestoreLifts(EnemyWorld& w);
void TrigObs(EnemyWorld& w);
bool TrigIt(EnemyWorld& w);
void SaveOldTp(EnemyWorld& w);
void ObsOff(EnemyWorld& w);
void GTrigArea(EnemyWorld& w);

void Nr40Chopper(EnemyWorld& w, int i);
bool N40Homer(EnemyWorld& w, int i, int tx, int ty);
void TrigANme(EnemyWorld& w, int type);
void Nr50Levchange(EnemyWorld& w, int i);
void Nr51Cdamage(EnemyWorld& w, int i);
void Nr52Cflame(EnemyWorld& w, int i);
void Nr53Cshatter(EnemyWorld& w, int i);
void SetSplash(EnemyWorld& w, int i, int count);
void SetShatter(EnemyWorld& w, int i);
void ObFall1(EnemyWorld& w, int i);
void MobX(EnemyWorld& w, int i, int spd);
void SetBigrock(EnemyWorld& w, int i);
void Nr21Knifeman2(EnemyWorld& w, int i);
bool ChkOffscrn(EnemyWorld& w, int i);
void SetKnfknf(EnemyWorld& w, int i);
void KnfAnim(EnemyWorld& w, int i);
void KnfAnim2(EnemyWorld& w, int i, const int16_t* anm);
void Nr19Uziman(EnemyWorld& w, int i);
void Nr20Enemy(EnemyWorld& w, int i);
void Nr30Rifleman2(EnemyWorld& w, int i);

// Kungfu movement family: parabolic flight tables, directional
// movers (screen-edge + background-probe limited, bailing via
// nme_wbail) and the vertical movers.
bool KfuParaG(EnemyWorld& w, int i, const int8_t* table);
bool KfuPara(EnemyWorld& w, int i);
bool KfuXmove(EnemyWorld& w, int i, int d7);
bool KfuXmoveF(EnemyWorld& w, int i, int d7);
bool KfuXmoveA(EnemyWorld& w, int i, int d7);
bool KfuMove2(EnemyWorld& w, int i, int d7);
bool KfuMove2A(EnemyWorld& w, int i, int d7);
void KfuYmove(EnemyWorld& w, int i, int d7);
void KfuYmove2(EnemyWorld& w, int i, int d7);
void KfuAnim(EnemyWorld& w, int i);
void KfuAnim2(EnemyWorld& w, int i, const int16_t* anm);

// TRIGGER.S get_free_ob: the HIGHEST free object slot (the
// original scans 15 down and signals with the tas idiom),
// or -1 when the pool is full.
int GetFreeOb(EnemyWorld& w);
// Detection teardown (nme_detend family): box parked at -1.
void NmeDetEndD0(EnemyWorld& w, int i);
void NmeDetEndD1(EnemyWorld& w, int idx);
void NmeDetEndD7(EnemyWorld& w, int idx);
// Death and pickup spawns.
void MakeNmeDie(EnemyWorld& w, int i);
void BlockDown(EnemyWorld& w, int i);
void SetNmeInv(EnemyWorld& w, int i);
void SetGun(EnemyWorld& w, int x, int y);
void SetKnife(EnemyWorld& w, int x, int y);
void SetKnives(EnemyWorld& w, int i);
// Side and range tests (tas idiom -> bool).
bool WhichSide(const EnemyWorld& w, int other);
bool WhichSide2(const EnemyWorld& w, int i);
bool TstSide(const EnemyWorld& w, int i);
bool InXLimits(const EnemyWorld& w, int i);
bool InXLimits2(const EnemyWorld& w, int i);
bool InXLimits2a(const EnemyWorld& w, int i);
bool InXLimits3(const EnemyWorld& w, int i);
bool InXLimits4(const EnemyWorld& w, int i, const AiEntry& e);
bool InZLimits(const EnemyWorld& w, int i);
bool PlrFacing(const EnemyWorld& w, int i);
// Master AI engine.
void AiJoytable(EnemyWorld& w, int i);
bool AiControl(EnemyWorld& w, int i, const AiEntry* table);
bool AiControl1(EnemyWorld& w, int i, const AiEntry* table);
bool NmeAiControl(EnemyWorld& w, int i, const AiEntry* table);
bool NmeAiControl1(EnemyWorld& w, int i, const AiEntry* table);
bool MultiAi1(EnemyWorld& w, int i);
bool NeOthers(EnemyWorld& w, int i);
bool WalkTo(EnemyWorld& w, int i);
void GetAiTableEntries(EnemyWorld& w, int i, const AiEntry* const* table);
// Uzi gunman support.
void UziAnim(EnemyWorld& w, int i);
void UziAnim2(EnemyWorld& w, int i, const int16_t* anm);
void SetUziBullet(EnemyWorld& w, int i);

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
void NmeCcc(EnemyWorld& w, int i);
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


// ---- Boss batch (agent-ported, integrated) ----
// GAME.S plr_anim via anim_plr_nme: show the grabbed player
// at throwX/throwY in the given frame.
void PlrAnim(EnemyWorld& w, int frame);
// GAME.S clr_mode1 (+ clr_mode2 fall-through): clears
// the player's ladder/mode flags. Ported in enemies.cpp.
void ClrMode1(EnemyWorld& w);
// DETECT.S get_und_plr: fill undPlr with the 6x5 grid of
// collision attributes around the player.
void GetUndPlr(EnemyWorld& w, int i);
// MAIN.S set_p_tect: set an object's body box.
void SetPTect(EnemyWorld& w, int i, int wid, int hig, int wido, int higo);
// DETECT.S test_4_plr: is the player standing on object
// i's platform? Hooked until the DETECT batch lands.
bool Test4Plr(EnemyWorld& w, int i);
// DETECT.S tst_holes2: hole check under the player.
// Hooked until the DETECT batch lands.
bool TstHoles2(EnemyWorld& w);
// DETECT.S make_fall / make_fall2: enter the fall
// state (make_fall2 also locks left/right). Ported.
bool MakeFall(EnemyWorld& w);
void MakeFall2(EnemyWorld& w);
// GAME.S get_det_base: the player's strike box.
void GetDetBase(EnemyWorld& w, int i, int d3, int dx, int dy, int bw, int bh);
// DETECT.S landing tests — hooks until the DETECT
// batch lands.
bool TstTeeter(EnemyWorld& w);
bool TstLand(EnemyWorld& w);
bool TstWater(EnemyWorld& w);
bool TstObsticle(EnemyWorld& w);
// GAME.S set_waterdeath: hook until the special batch.
void SetWaterdeath(EnemyWorld& w);
// NMES.S find_carrier / other_lifts (lift_detect helpers).
void FindCarrier(EnemyWorld& w);
bool OtherLifts(EnemyWorld& w, int self);
// One-shot palette load for the kungfu boss (kyn_pal).
void SetKynettePalette(EnemyWorld& w);
// Chopper hit-flash palette swap (pal2 <- chop_pal /
// chop_pal_f): flash=true loads the flash palette.
void SetChopPalette(EnemyWorld& w, bool flash);
// DETECT.S background probes used by home_z2 (travers);
// ported in enemies.cpp with the other probes.
bool OuUp(EnemyWorld& w, int i, int d1, int d3);
bool OuDn(EnemyWorld& w, int i, int d1, int d3);

inline constexpr int kMusicBoss = 8;  // boss_m
inline constexpr int kSfxDieYell = 39;    // dieyell_s
inline constexpr int kSfxOverhead = 40;   // overhead_s
inline constexpr int kSfxSpinThrow = 41;  // spinthrow_s
inline constexpr int kSfxHeadbutt = 42;   // headbutt_s
inline constexpr int kSfxStgBreak = 38;   // stg_break_sfx
inline constexpr int kSfxStgSwing = 11;   // stg_swing_sfx
inline constexpr int kSfxStgDive = 34;    // stg_dive_sfx
inline constexpr int kSfxStgBlok = 32;    // stg_blok_sfx
inline constexpr int kSfxStgChrg = 40;    // stg_chrg_sfx
inline constexpr int kSfxBoxHeadb = 42;   // box_headb_sfx
inline constexpr int kSfxBoxPunch1 = 9;   // box_punch1_sfx
inline constexpr int kSfxBoxPunch2 = 10;  // box_punch2_sfx
inline constexpr int kSfxBoxPunch3 = 10;  // box_punch3_sfx
inline constexpr int kSfxBoxPunch4 = 11;  // box_punch4_sfx
inline constexpr int kSfxBoxCombo = 43;   // box_combo_sfx
inline constexpr int kSfxBoxBlok = 32;    // box_blok_sfx
inline constexpr int kSfxJudBlok = 32;    // jud_blok_sfx
inline constexpr int kSfxQuaFrwrd = 11;   // qua_frwrd_sfx
inline constexpr int kSfxQuaBkwrd = 24;   // qua_bkwrd_sfx
inline constexpr int kSfxQuaJump = 34;    // qua_jump_sfx
inline constexpr int kSfxQuaSlash = 24;   // qua_slash_sfx
inline constexpr int kSfxQuaJumps = 11;   // qua_jumps_sfx
inline constexpr int kSfxQuaSlash1 = 10;  // qua_slash1_sfx
inline constexpr int kSfxTraButt = 42;    // tra_butt_sfx
inline constexpr int kSfxTraPunch = 54;   // tra_punch_sfx
inline constexpr int kSfxTraKick = 56;    // tra_kick_sfx
inline constexpr int kSfxTraJump = 37;    // tra_jump_sfx
inline constexpr int kSfxTraBlok = 32;    // tra_blok_sfx
// Grab/throw damage to the player (DETECT.S equates).
inline constexpr int kDmgStrBreak = 15;   // str_bbreak_hit
inline constexpr int kDmgBoxHeadb = 8;    // box_headb_hit
inline constexpr int kDmgJudOver = 10;    // jud_over_hit
inline constexpr int kDmgJudSpin = 10;    // jud_spin_hit
inline constexpr int kDmgTraHeadb = 20;   // tra_headb_hit
// Boss health thresholds (max_nrg = 56, nrg_thrd = 18).
inline constexpr int kMaxNrg = 56;
inline constexpr int kNrgThrd = kMaxNrg / 3;

void Nr25Strongman(EnemyWorld& w, int i);
void Nr26Boxer(EnemyWorld& w, int i);
void Nr27Judoman(EnemyWorld& w, int i);
void Nr28Qualen(EnemyWorld& w, int i);
void Nr29Travers(EnemyWorld& w, int i);
void Nr46Chopdyn(EnemyWorld& w, int i);
void Nr47Strngboss(EnemyWorld& w, int i);
void Nr48Kfuboss(EnemyWorld& w, int i);
void Nr49Boxboss(EnemyWorld& w, int i);
// Grab/throw family (NMES.S grab_* + DETECT.S player hits).
bool GrabRange(EnemyWorld& w, int i);
bool GrabSideok(EnemyWorld& w);
void GrabClr(EnemyWorld& w, int i);
void Gc2(EnemyWorld& w);
void EqualFeet(EnemyWorld& w, int i);
void SetPlrWham(EnemyWorld& w);
bool SubPlrNrgD1(EnemyWorld& w, int dmg);
void AnimPlrNme(EnemyWorld& w);
bool HomeZ2(EnemyWorld& w, int i);
void SetDs2(EnemyWorld& w, int i, int arcWordBase);
void QuaXmove(EnemyWorld& w, int i, int d7);
void QuaXmoveF(EnemyWorld& w, int i, int d7);


// ---- Player core (GAME.S) ----
// control: the per-frame player update. Returns the
// scroll-tail selector the original branches to
// (0 = scrolly, 2 = scrolly2); the frame code consumes
// it when the MAIN.S batch lands.
int Control(EnemyWorld& w);
int MainC(EnemyWorld& w);
void Standard(EnemyWorld& w);
void ModXX(EnemyWorld& w);
void ModYY(EnemyWorld& w);
void MvPU(EnemyWorld& w, int i, int spd);
void MvPD(EnemyWorld& w, int i, int spd);
void MvPU2(EnemyWorld& w, int i, int spd);
void MvPD2(EnemyWorld& w, int i, int spd);
bool PlrDnOk(EnemyWorld& w, int i);
void ModFeet(EnemyWorld& w, int i);
void GetFeetFeet(EnemyWorld& w, int i);
bool LockTest(EnemyWorld& w);
bool PLftRte(EnemyWorld& w);
bool PUpDn(EnemyWorld& w);
// Player action routines — hooks until their GAME.S
// sub-batches land (combat, climb, jump/fall, walks).
void DoCampfire(EnemyWorld& w);
void Waterdeath(EnemyWorld& w);
bool PlrHurt(EnemyWorld& w);
void ClimbOff(EnemyWorld& w);
void ClimbOn(EnemyWorld& w);
void OffEdge(EnemyWorld& w);
void Keel(EnemyWorld& w);
void Jump(EnemyWorld& w);
bool Jatt(EnemyWorld& w);
void StopFall(EnemyWorld& w);
bool JtHoh(EnemyWorld& w);
void J_Ud(EnemyWorld& w);
void JfLr(EnemyWorld& w);
void Fall(EnemyWorld& w);
void MakeJump(EnemyWorld& w);
void Attack(EnemyWorld& w);
void Pickup(EnemyWorld& w);
void Block(EnemyWorld& w);
void Climb(EnemyWorld& w);
void DoGun(EnemyWorld& w);
void DoKnife(EnemyWorld& w);
void EdgeTeeter(EnemyWorld& w);
bool XJump(EnemyWorld& w);
bool XJumpD(EnemyWorld& w);
void Bulldozer(EnemyWorld& w);
bool TstDButtonA(EnemyWorld& w);
bool TstDButtonB(EnemyWorld& w);
bool TstDButtonC(EnemyWorld& w);
bool TstButtonA(EnemyWorld& w);
bool TstButtonB(EnemyWorld& w);
bool TstButtonC(EnemyWorld& w);
bool TstPickup(EnemyWorld& w);
bool TstGun(EnemyWorld& w);
bool TstKnife(EnemyWorld& w);
bool SetSuprkick(EnemyWorld& w);
void SetPunch(EnemyWorld& w);
void SetKick(EnemyWorld& w);
void SetBlock(EnemyWorld& w);
void ClrKnifegun(EnemyWorld& w);
void WalkRte(EnemyWorld& w);
void WalkLft(EnemyWorld& w);
void WalkUp(EnemyWorld& w);
void WalkDn(EnemyWorld& w);
bool TstOnLadd1(EnemyWorld& w);
bool TstOnLadd2(EnemyWorld& w);
void SetPDefault(EnemyWorld& w);
void MvPL2(EnemyWorld& w, int i, int spd);
void MvPR2(EnemyWorld& w, int i, int spd);

}  // namespace openstallone
