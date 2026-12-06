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
#include <span>

#include "game/ai_data.h"
#include "game/objects.h"

namespace openstallone {

// Transparent playfield cell. Tile 2047 is kept all-zero,
// and palette index 0 is transparent. Name word 0 is the
// charset's first pattern, so blanking with 0 draws that
// tile as a strip of pixel junk.
inline constexpr uint16_t kEmptyName = 0x07FF;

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
  uint32_t rndseed = 0;    // rndseed (a long in the source)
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
  int8_t nmePanState = 0;  // new_nme_pan (signed: <0 wipes)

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
  int16_t avaSlowAcc = 0;  // port: Easy/Story avalanche pace accumulator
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
  int16_t plrNrg = 0;      // plr_nrg: displayed health (creeps to plrEnergy)
  int16_t plrEnergy = 0;   // plr_energy: player health (56/112/168 by difficulty)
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
  uint8_t walkDel = 0;       // walk_del: anim_walk tick counter
  uint16_t runDex = 0;       // run_dex: anim_walk run frame index
  uint16_t walkDex = 0;      // walk_dex: anim_walk walk frame index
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
  // -- Movement slice (GAME.S) --
  uint8_t slopeFlg = 0, slopeEor = 0;  // slope_flg / slope_eor
  uint8_t plrStop = 0, plrLeft = 0, plrRight = 0;  // plr_stop/lft/rte
  uint8_t walkL = 0, walkR = 0;        // walk_l / walk_r
  // Scrolling edge VRAM addresses (mod_lr_addrs / mod_tb_addrs):
  uint16_t lEdgeAddr1 = 0, lEdgeAddr2 = 0;
  uint16_t rEdgeAddr1 = 0, rEdgeAddr2 = 0;
  uint16_t tEdgeAddr1 = 0, tEdgeAddr2 = 0;
  uint16_t bEdgeAddr1 = 0, bEdgeAddr2 = 0;
  // ---- Frame / scroll / HUD state (GAME.S + MAIN.S loose RAM) ----
  int16_t pixY = 0;            // pix_y: plane A pixel scroll, y axis

  // Camera limits, written per level by MAIN.S set_level
  // (MAIN.S:1152-1158); scrolly2 clamps map_x_p/map_y_p against them.
  int16_t lftLim = 0, rteLim = 0, topLim = 0, botLim = 0;

  // Scroll request flags set by the mv_* camera routines and consumed
  // by service_scroll. The original clears them with one longword
  // write each (moved_rte/moved_lft/moved_up/moved_dn and
  // up_flg/dn_flg/lft_flg/rte_flg are adjacent bytes, CLIFHANG.S:
  // 1088-1095); the port clears them field by field.
  uint8_t lftFlg = 0, rteFlg = 0, upFlg = 0, dnFlg = 0;
  uint8_t movedLft = 0, movedRte = 0, movedUp = 0, movedDn = 0;
  uint8_t movingLeft = 0, movingRight = 0, movingUp = 0, movingDown = 0;
  int16_t xSpeed = 0, ySpeed = 0;      // per-frame scroll speeds

  int16_t mapXB = 0, mapYB = 0;        // map_x_b / map_y_b (block coords)

  // Streaming: blit flags raised by unzip_* and cleared by the dma_*
  // uploaders; the edge VRAM byte addresses mod_lr_addrs/mod_tb_addrs
  // compute; and the name-word buffers the edges expand into.
  // l/r edges are column-major (buf[col*32 + row], 64 words);
  // t/b edges are row-major halves (buf[row*44 + col], 88 words).
  uint8_t blitLft = 0, blitRte = 0, blitTop = 0, blitBot = 0;
  uint16_t lEdge[64]{};
  uint16_t rEdge[64]{};
  uint16_t tEdge[124]{};  // 31 blocks in wide mode
  uint16_t bEdge[124]{};
  // Plane A block set (block_buff): block word -> 4 name words.
  // Plane B's set is level data the loader already handles.
  const uint8_t* blockBuffA = nullptr;

  // sort_obs output: object indices sorted by feet (displayed count).
  int16_t sortD[kMaxObjects] = {-1, -1, -1, -1, -1, -1, -1, -1,
                                -1, -1, -1, -1, -1, -1, -1, -1};
  int16_t sortY[kMaxObjects]{};
  int displayed = 0;

  // Built sprite list (sprt_attr): the hardware sprite entry layout
  // frame/sframe emit into and clrsprend/tidy_ob_x post-process.
  // attr is a Sarah 2D name word (tile | palette<<13 | flip | prior).
  struct BuiltSprite {
    int16_t y = 0;
    uint8_t size = 0;      // (h cells - 1) << 2 | (v cells - 1)
    uint8_t link = 0;
    uint16_t attr = 0;
    int16_t x = 0;
  };
  BuiltSprite sprtAttr[80];
  int sprind = 0;          // next free sprite slot
  uint8_t linker = 1;      // link value of the next sprite (starts 1)

  // Shadow b-store (CLIFHANG.S:457-467, maxbl = 16): mirror objects
  // whose sprites sframe draws. Filled by the bob pool spawner
  // (get_free_bob batch); this slice only reads it.
  struct ShadowObjects {
    static constexpr int kMax = 16;
    int16_t xpos[kMax]{}, ypos[kMax]{}, frm[kMax]{};
    uint8_t stat[kMax]{};    // bit 0 = on, bit 2 = yflip
    uint8_t statA[kMax]{};   // bit 7 = null
    uint16_t stat1[kMax]{}, stat2[kMax]{};
    uint16_t tmp1[kMax]{};    // b_tmp1: shad_control's flicker toggle
                              // (the original eors its HIGH byte)
    int8_t xoff[kMax]{}, yoff[kMax]{};
  };
  ShadowObjects bob;

  // Panel / HUD state.
  uint8_t panDex = 0;        // dmp_panel's rotating sub-draw index
  uint8_t dmaDelay = 0;      // dma_delay: suppresses panel + sort nulls
  uint8_t blackoutFlg = 0;   // blackout_flg: suppresses panel draws
  // new_nme_pan as the original byte: 0 = idle, > 0 = draw the face
  // panel, < 0 = wipe it. The existing bool newNmePan cannot express
  // the wipe state; the integrator should fold newNmePan into this
  // field (Nr40's newNmePan = true becomes nmePanState = 1).
  uint8_t nmeNrg = 0;        // nme_nrg: displayed enemy energy
  // (gun_ammo / ammo_cnt already exist in EnemyWorld as gunAmmo /
  // ammoCnt — the pickup code writes them; d_lives reads them.)
  // Panel face graphics (nface / nnface / wface name-word arrays,
  // 12x4 / 3x4 / 12x4). Graphics data, supplied by the data layer;
  // null = skip the block (the original always has them).
  const uint16_t* faceBlockA = nullptr;
  const uint16_t* faceBlockB = nullptr;
  const uint16_t* faceBlockWipe = nullptr;

  // Dynamic sprite tables built by DnldDyna (CLIFHANG.S:1292-1294).
  static constexpr int kMaxDynFrames = 32;
  int16_t pSprtArea = 0;     // p_sprt_area (player tile base, words)
  int16_t dSprtArea = 0;     // d_sprt_area (dynamic tile base, words)
  uint16_t frmOffs[kMaxDynFrames]{};   // frm_offs: tile offset/frame
  uint8_t frmDims[kMaxDynFrames * 2]{};  // frm_dims: (w, d) per frame
  uint16_t frmPals[kMaxDynFrames]{};   // frm_pals: attr offset/frame
  int dynFrameCount = 0;

  // Restart snapshot: csavesafe (14 words) + savexypos (2 words).
  // save_restart's 15-word copy overflows csavesafe by one word into
  // savexypos[0]; the struct models the pair contiguously so the
  // effect is explicit (see SaveRest/RestRestart in frame.cpp).
  struct RestartSave {
    int16_t pixX = 0, pixY = 0, pixXB = 0, pixYB = 0;
    int16_t plrX = 0, plrY = 0, plrXP = 0, plrYP = 0;
    int16_t mapXP = 0, mapYP = 0;
    int16_t feetXP1 = 0, feetXP2 = 0, feetYP1 = 0, feetYP1T = 0;
    int16_t feetYP2 = 0;
    int16_t saveX = 0, saveY = 0;    // savexypos
  };
  RestartSave csave;
  // Climb/special state (GAME.S loose RAM).
  uint8_t ladderSwing = 0;   // ladder_swing
  uint8_t climbSpd = 0;      // climb_spd
  int8_t waterWait = 0;      // water_wait
  uint8_t campfireDoneX = 0; // campfire_done_x
  uint8_t campfireDoneY = 0; // campfire_done_y
  uint8_t animPlrFlag = 0;   // anim_plr_flag
  int16_t fallFrom = 0;      // fall_from
  // Sprite/sprite detection scratch (DETECT.S loose RAM): the
  // player body/hit boxes and feet-z band the collision loops
  // compare every other object against.
  int16_t pBodX1 = 0, pBodX2 = 0, pBodY1 = 0, pBodY2 = 0;  // p_bod_*
  int16_t pHitX1 = 0, pHitX2 = 0, pHitY1 = 0, pHitY2 = 0;  // p_hit_*
  int16_t pFeetZ1 = 0, pFeetZ2 = 0;                        // p_feet_z*
  // Pickup contact state lives in the header already
  // (on_pickup/pickup_obx/pickup_oby/pickup_type/got_gun/
  // got_knife, added by the GAME.S combat batch).
  // Enemy-energy HUD tracking (sub_nme_nrg's .sn tail).
  uint8_t nmeEnergy = 0;       // nme_energy
  int16_t lastNrgOb = 0;       // last_nrg_ob (RAM starts zeroed)
  uint8_t lastNrgType = 0;     // last_nrg_type
  uint8_t setNmeNrg = 0;       // set_nmenrg
  // Misc DETECT.S flags.
  uint8_t nfFlg = 0;           // nf_flg: full hit through a block
  uint8_t logRockFlg = 0;      // log_rock_flg
  uint8_t detectEor = 0;       // detect_eor (debug free-move flag)
  int8_t ladderFall = 0;       // ladder_fall (-1 dangle, -2 falling)
  int16_t nmeObnum = 0;        // nme_obnum: prj_2_nme_hit scratch
  // Player weapon/combat state (GAME.S loose RAM).
  uint8_t dJoy1 = 0;        // d_joy1: newly-pressed pad bits
  uint8_t buttonA = 6, buttonB = 4, buttonC = 5;
  uint8_t gotGun = 0, gotKnife = 0;   // got_gun / got_knife
  uint8_t gunAmmo = 0;      // gun_ammo: has-ammo flag
  uint8_t ammoCnt = 0;      // ammo_cnt
  uint8_t gunDrawn = 0;     // gun_drawn (shared by gun + knife)
  uint8_t gunReload = 0;    // gun_reload (shared)
  uint8_t initGun = 0;      // init_gun (shared draw state)
  uint8_t fireTurn = 0;     // fire_turn
  uint8_t onPickup = 0;           // on_pickup
  int16_t pickupObx = 0;          // pickup_obx
  int16_t pickupOby = 0;          // pickup_oby
  uint8_t pickupType = 0;         // pickup_type
  uint8_t jabCnt = 0;             // jab_cnt
  uint8_t kickCnt = 0;            // kick_cnt
  uint8_t plrKicking = 0;         // plr_kicking
  uint8_t punchkickCnt = 0;       // punchkick_cnt
  uint8_t punchkickCmp = 0;       // punchkick_cmp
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
  // ---- MAIN.S core: game flow, pads, sound queue, fades ----
  // randy's number (rndseed/nrndnum/nrndnum2 exist; rndnum does
  // not — randy reads/writes it every vblank).
  uint16_t rndnum = 0;       // rndnum
  // Colour-animation state (in tidy_vars' clear range; the frame
  // slice's canim fields were never actually added to the header).
  uint8_t canimDel[32]{};    // canim_del
  uint8_t canimDex[32]{};    // canim_dex
  uint8_t canDel[32]{};      // can_del
  uint8_t canDex[32]{};      // can_dex
  uint8_t diedFlag = 0;      // died_flag (the last byte of
                             // clear_vars2; distinct from dead_flag)
  // Start/demo state. difficulty/continues/cheat_levnum live in
  // the top RAM block (NOT in either tidy clear range).
  uint8_t difficulty = 0;    // difficulty (options byte)
  bool soundOn = true;       // port options page: sound on/off
  bool fullscreenOpt = false;  // port options page: fullscreen
  bool skipLogosOpt = true;    // port options page: skip boot logos (default on, Tyler 2026-12-04)
  bool shadowBlendOpt = false;  // port options page: steady shadow phase (default off; native pixelated flicker is the default, Tyler 2026-12-04)
  bool widescreenOpt = false;
  // Wide gameplay applies everywhere except the
  // Qualen arena (level 14), which centers the
  // classic view with black sides (Tyler, 2026-12-05).
  // Levels whose classic scroll range is shorter
  // than the extra view width (rteLim < 144: climb
  // levels 8/11/13 and the Qualen arena) center the
  // classic view instead of widening gameplay
  // (sweep D4/D6, 2026-12-05).
  // Tyler, 2026-12-05: climbs get real wide
  // gameplay; only the Qualen arena centers the
  // classic view.
  bool WideStream() const {
    return widescreenOpt && levnum != 14;
  }
  // The attract demo replays recorded inputs, so its
  // gameplay windows stay classic while the view
  // streams wide (sweep D12, 2026-12-05).
  bool WideGameplay() const {
    return WideStream() && !demoMode;
  }  // port options page: 400px wide view (default off = classic 256, Tyler 2026-12-04)
  bool cinemaDialogOpt = true;  // port options page: film dialogue text in story screens (default on, Tyler 2026-12-04)
  bool forceDemo = false;    // port test hook: --demo
                             // (no original counterpart; the
                             // shell silences output when off)
  bool escapeToTitle = false;  // port: Escape in game returns
                               // to the title menu (Tyler,
                               // 2026-12-04); shell-set,
                               // MainPhase consumes it
  uint8_t continues = 0;     // continues
  int16_t cheatLevnum = 0;   // cheat_levnum (start level)
  bool demoMode = false;     // demo_mode
  bool createDemo = false;   // create_demo (build-time config in
                             // the source; a field so tests can
                             // exercise the record path)
  uint8_t demoDex = 0;       // demo_dex (cycles mod 4)
  uint16_t recordDex = 0;    // record_dex (byte cursor)
  uint8_t recordRam[0x700]{};  // record_ram: (15/2)*$100 bytes of
                             // (joy1, d_joy1) pairs
  uint8_t sButtonA = 0, sButtonB = 0, sButtonC = 0;  // s_button_a/b/c
  // Frame/phase machine (top RAM block; not tidy-cleared).
  // (nmiPhase already exists in the header.)
  uint8_t working = 0;       // working (main/vblank handshake byte)
  uint8_t service = 0;       // service (vblank service enable)
  uint8_t segasonyFlg = 0;   // segasony_flg (music-dispatch gate)
  uint8_t vblankFlg = 0;     // vblank (set at the end of v_blank)
  uint8_t dmaScrnA = 0;      // dma_scrn_a (big plane-A DMA request;
                             // in tidy_vars' clear range)
  uint8_t doingBigDma = 0;   // doing_big_dma (ditto)
  // Pads: joy2 mirrors joy1; o_joy/d_joy are the debounce state.
  // (joy1/d_joy1 already exist; d_joy1 is uint8_t.)
  uint16_t joy2 = 0;         // joy2
  uint8_t oJoy1 = 0;         // o_joy1
  uint8_t oJoy2 = 0;         // o_joy2
  uint8_t dJoy2 = 0;         // d_joy2
  // Sound queue (top RAM block; not tidy-cleared). -1 = empty.
  int32_t sfxPoll = 0;       // sfx_poll
  int32_t sfxNumber1 = -1;   // sfx_number1
  int32_t sfxNumber2 = -1;   // sfx_number2
  int32_t sfxNumber3 = -1;   // sfx_number3
  int32_t stopSfx1 = -1;     // stop_sfx1 (the `kill` macro's slot)
  int32_t musicNumber = 0;   // music_number (-1 = none pending)
  int32_t lastMusic = -1;    // last_music
  // Fade state (fade block sits above clear_vars; not tidy-cleared).
  // (blackoutFlg already exists in the header's panel block.)
  uint8_t whiteoutFlg = 0;   // whiteout_flg
  uint8_t blackinFlg = 0;    // blackin_flg
  uint8_t whiteinFlg = 0;    // whitein_flg
  uint8_t fadedFlg = 0;      // faded_flg
  int16_t fadeDex = 0;       // fade_dex
  int16_t fadeCnt = 0;       // fade_cnt
  int16_t pfader = 0;        // pfader
  int16_t pfaderD = 0;       // pfader_d
  // The palette the fader works on (the port's model of the a1
  // pointer argument to the fade routines).
  const uint16_t* fadePalette = nullptr;
  // Working palette: pal_v copies land here (game_palette), the
  // cyclers rotate it, set_palette derives pal1 from it.
  uint16_t gamePalette[64]{};  // game_palette: fade source buffer
  uint16_t pal1[64]{};  // pal1: live CRAM buffer blitted each vblank
  uint16_t pal1Cram[64]{};  // pal1 snapshot at the vblank CRAM blit point
  // Scroll/fx state.
  uint8_t fullScroll = 0;    // full_scroll
  uint8_t fluffFlag = 0;     // fluff_flag
  int32_t pixXCopy = 0;      // pix_x_copy (packed A|B scroll)
  int32_t pixYCopy = 0;      // pix_y_copy
  int32_t scrlBTabX[208]{};  // scrl_b_tab_x per-line B x scroll
                             // (frame.cpp's copy is file-local;
                             // this is the world's — see NOTES)
  // Palette cycle/animation state. cyc_num/can_num/char_an_num sit
  // above clear_vars (slev writes them); the del/dex arrays ARE in
  // the clear range.
  uint8_t cycNum = 0;        // cyc_num
  uint8_t cycDel = 0;        // cyc_del
  int16_t lastRcol = 0;      // rcol_lv2 band memory (tst_cycles)
  uint8_t canNum = 0;        // can_num
  uint8_t charAnNum = 0;     // char_an_num
  // Map geometry from set_dims/set_maplines.
  int16_t mapDeep = 0;       // map_deep
  uint16_t maplineTab[256]{};  // mapline_tab (see SetMaplines)
  // Player frame offsets (plr_frm_offs, ds.w 128 in the source),
  // built by SetPlrFrmOffs from the PlrFrmInfo hook's records.
  uint16_t plrFrmOffs[128]{};
  int plrFrmOffCount = 0;
  // ---- FLUFF.S front-end state ----
  uint8_t titSelect = 0;      // tit_select (title menu cursor)
  uint8_t skipLogos = 0;      // skip_logos
  uint8_t soundTst = 0;       // sound_tst (sound_test builds only;
                              // the shipped config assembles it out)
  int16_t demoTimeout = 0;    // demo_timeout (attract countdown)
  uint8_t contNum = 0;        // cont_num (ASCII digit byte)
  uint8_t creditDex = 0;      // credit_dex
  uint8_t creditFrac = 0;     // credit_frac (scroll accumulator)
  uint8_t creditLine = 0;     // credit_line (plane row, wraps &0x1f)
  uint8_t fluffNumber = 0;    // fluff_number
  uint16_t frameDex = 0;      // frame_dex (cleared by fluff; the
                              // source never reads it again)
  uint8_t frameChange = 0;    // frame_change (frame_jump state)
  uint8_t frameFlg = 0;       // frame_flg
  int16_t frameX = 0, frameY = 0;      // frame_x / frame_y (cells)
  int16_t oFrameX = 0, oFrameY = 0;    // o_frame_x / o_frame_y
  uint16_t frameScrl = 0;     // frame_scrl (plane B VRAM byte
                              // address, as in the source)
  uint16_t frameChrlen = 0;   // frame_chrlen (the f_sl entry)
  int frameChrSet = 0;        // the f_chr entry (= fluff number)
  const uint16_t* framePnt = nullptr;   // frame_pnt (picture block:
                              // {width, height, name words...})
  const uint16_t* oFramePnt = nullptr;  // o_frame_pnt
  const uint8_t* frameTxt = nullptr;    // frame_txt (text stream:
                              // glyphs, $81 picture records, $80 end)
  const uint16_t* framePal = nullptr;   // frame_pal
  const uint8_t* demoData = nullptr;    // demo_data (demo stream)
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
int32_t LevScorMul(const EnemyWorld& w, int32_t value);
// Sound: the sfx macro and the chopper/level-change helpers.
void PlaySfx(int sfxId);
void DarkFader(EnemyWorld& w);
// MAIN.S/GAME.S random source used to reseed the counters.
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
inline constexpr int kJoyStart = 7;      // start (CLIFHANG.S:396)
inline constexpr int kRecordLen = 0x700;  // record_len = (15/2)*$100
inline constexpr int kFluffAssetSegaChr = 0;   // segalogoseg -> VRAM 32
inline constexpr int kFluffAssetSonyChr = 1;   // sonylogo_s -> VRAM 0
inline constexpr int kFluffAssetTitleAChr = 2; // tita_s -> VRAM 0
inline constexpr int kFluffAssetTitleBChr = 3; // titb_s -> VRAM 9856
inline constexpr int kFluffAssetFrameChr = 4;  // f_chr[n] -> VRAM 0
inline constexpr int kFluffAssetFontChr = 5;   // font_s -> VRAM $4000

inline constexpr int kTxtStartGame = 0;    // STARTGAMETEXT
inline constexpr int kTxtLives3 = 1;       // LIVES3TEXT
inline constexpr int kTxtLives5 = 2;       // LIVES5TEXT
inline constexpr int kTxtLives7 = 3;       // LIVES7TEXT
inline constexpr int kTxtSoundTest = 4;    // soundtesttxt (dead config)
inline constexpr int kTxtLegal1 = 5;       // legal1
inline constexpr int kTxtLegal2 = 6;       // legal2
inline constexpr int kTxtLegal3 = 7;       // legal3
inline constexpr int kTxtLegal4 = 8;       // legal4
inline constexpr int kTxtSegaLegal1 = 9;   // segalegal1
inline constexpr int kTxtSegaLegal2 = 10;  // segalegal2
inline constexpr int kTxtLegalInfo0 = 11;  // LEGALINFO0TEXT
inline constexpr int kTxtLegalInfo1 = 12;  // LEGALINFO1TEXT
inline constexpr int kTxtLegalInfo2 = 13;  // LEGALINFO2TEXT
inline constexpr int kTxtLegalInfo3 = 14;  // LEGALINFO3TEXT
inline constexpr int kTxtLegalInfo4 = 15;  // LEGALINFO4TEXT
inline constexpr int kTxtContinue = 16;    // CONTINUETEXT

inline constexpr int kFluffDataSegaLogoDat = 0;  // SEGALOGO_DAT
inline constexpr int kFluffDataSonyLogoO = 1;    // sonylogo_o+4
inline constexpr int kFluffDataTitleAO = 2;      // tita_o+4
inline constexpr int kFluffDataTitleBO = 3;      // titb_o+4
inline constexpr int kFluffDataSegaCycle = 4;    // SEGALOGO_CYCLE

inline constexpr int kFluffPalTitleAb = 0;   // titleabpal
inline constexpr int kFluffPalLegal = 1;     // legalpal
inline constexpr int kFluffPalFluff0 = 2;    // fluff0_pal
inline constexpr int kFluffPalSegaLogo = 3;  // SEGALOGO_PAL
inline constexpr int kFluffPalSonyLogo = 4;  // sonylogopal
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

// Bullet routines (WEAPS.S). All are the original's bare
// `rts` stubs — WEAPS.S is not included by CLIFHANG.S and
// nothing indexes kBlRouts; see the section comment in
// enemies.cpp.
extern const ActorFn kBlRouts[46];
extern const uint8_t kPlrAxeAn[8];  // plr_axe_an spin sequence

void WpNxt(EnemyWorld& w, int i);
void PlrAxe(EnemyWorld& w, int i);
void PlrDagg(EnemyWorld& w, int i);
void PlrShur(EnemyWorld& w, int i);
void PlrGren(EnemyWorld& w, int i);
void PlrMine(EnemyWorld& w, int i);
void PlrHome(EnemyWorld& w, int i);
void PlrChrg(EnemyWorld& w, int i);
void PlrBomb(EnemyWorld& w, int i);
void PlrTect(EnemyWorld& w, int i);
void Exfluf(EnemyWorld& w, int i);
void Flrfrag(EnemyWorld& w, int i);
void Flrfrag1(EnemyWorld& w, int i);
void RcmAseg(EnemyWorld& w, int i);
void CrystP(EnemyWorld& w, int i);
void GlobNm(EnemyWorld& w, int i);
void GlobNm2(EnemyWorld& w, int i);
void Fireball1(EnemyWorld& w, int i);
void RockB1(EnemyWorld& w, int i);
void RockSeg(EnemyWorld& w, int i);
void RotStraight(EnemyWorld& w, int i);
void RotArc(EnemyWorld& w, int i);
void RotArc1(EnemyWorld& w, int i);
void RotArc2(EnemyWorld& w, int i);
void RotArc4(EnemyWorld& w, int i);
void RotArc5(EnemyWorld& w, int i);
void RotArc6(EnemyWorld& w, int i);
void SerpArc(EnemyWorld& w, int i);
void Arcfire(EnemyWorld& w, int i);
void Traject1(EnemyWorld& w, int i);
void Traject2(EnemyWorld& w, int i);
void Traject3(EnemyWorld& w, int i);
void Traject4(EnemyWorld& w, int i);
void TrajectS(EnemyWorld& w, int i);
void Homer1(EnemyWorld& w, int i);
void Fthrower(EnemyWorld& w, int i);
void Straight1(EnemyWorld& w, int i);
void Spreadshot(EnemyWorld& w, int i);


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

// NMES.S tail: score multiplier, flips, probes, homing,
// spawn helpers, shadows (game/enemies.cpp tail section).
bool FacingPlr(const EnemyWorld& w, int i);
void FlipXDir(EnemyWorld& w, int i);
void GetXs(const EnemyWorld& w, int i, int margin, int& left, int& right);
void GetYs(const EnemyWorld& w, int i, int margin, int& top, int& bottom);
void GetPlrBit(const EnemyWorld& w, int& x1, int& x2, int& z1, int& z2);
bool HomeZ(EnemyWorld& w, int i);
bool HomeX(EnemyWorld& w, int i);
void ObHomer(EnemyWorld& w, int i);
void ObHomer2(EnemyWorld& w, int i, int tx, int ty);
void DetPlr(EnemyWorld& w, int i);
bool SetObup(EnemyWorld& w, int x, int y, int type, int nrgWord);
void SetObup1(EnemyWorld& w, int i, int x, int y, int type, int nrgWord);
void SetObup2(EnemyWorld& w, int i, int x, int y, int type);
void SetObdetect(EnemyWorld& w, int i, int wid, int hig, int wido, int higo,
                 int nrgWord);
void SetObtect(EnemyWorld& w, int i, int wid, int hig, int wido, int higo);
void SetObstats(EnemyWorld& w, int i, int stat, int stat1, int stat2);
void SetObtmp123(EnemyWorld& w, int i, int tmp1, int tmp2, int tmp3);
void ShadControl(EnemyWorld& w, int i);
int GetFreeBob(EnemyWorld& w);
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
void SetKynettePaletteLive(EnemyWorld& w);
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

// GAME.S off_bom_dead: pit death — the player has fallen
// $1a0 below the map window top. Called by the MAIN.S loop.
void OffBomDead(EnemyWorld& w);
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
void MvPL2(EnemyWorld& w, int i, int spd);
// Movement slice (GAME.S, agent-ported).
bool PlrLftOk(EnemyWorld& w);
bool PlrRteOk(EnemyWorld& w);
void MvPL(EnemyWorld& w, int i, int spd);
void MvPR(EnemyWorld& w, int i, int spd);
void MvPL2a(EnemyWorld& w, int i, int spd);
void MvPR2a(EnemyWorld& w, int i, int spd);
void MvPU1(EnemyWorld& w, int i, int spd);
void MvPD1(EnemyWorld& w, int i, int spd);
void MvPlrLft(EnemyWorld& w);
void MvPlrRte(EnemyWorld& w);
void SlopeUp(EnemyWorld& w, int spd);
void SlopeDn(EnemyWorld& w, int spd);
void TstSlope(EnemyWorld& w);
bool DoubleSpd(EnemyWorld& w);
void FallEdge(EnemyWorld& w);
void ModLrAddrs(EnemyWorld& w);
void ModTbAddrs(EnemyWorld& w);
// DETECT.S feet/edge/climb tests — hooks until the DETECT
// batch lands (tas idiom: true = "yes").
bool TstFeetRight(EnemyWorld& w);
bool TstFeetLeft(EnemyWorld& w);
bool TstFeetUp(EnemyWorld& w);
bool TstFeetDn(EnemyWorld& w);
bool TstEdge(EnemyWorld& w);
bool TstHoles(EnemyWorld& w);
bool TstClimbRight(EnemyWorld& w);
bool TstClimbLeft(EnemyWorld& w);
bool TstHohRight(EnemyWorld& w);
bool TstHohLeft(EnemyWorld& w);
// GAME.S hooks owned by other batches.
void SaveRestart(EnemyWorld& w);
void AnimWalk(EnemyWorld& w);
void ClimbShuf(EnemyWorld& w);
void HohShuf(EnemyWorld& w);
// Player combat and weapons (GAME.S, agent-ported).
void ClrPunch(EnemyWorld& w);
void ClrKick(EnemyWorld& w);
void SetClrPunch(EnemyWorld& w);
void SetClrKick(EnemyWorld& w);
void DoJab1(EnemyWorld& w);
void DoJab2(EnemyWorld& w);
void DoJab3(EnemyWorld& w);
void DoJab4(EnemyWorld& w);
void DoBakh(EnemyWorld& w);
void DoKick1(EnemyWorld& w);
void DoKick2(EnemyWorld& w);
void DoRoundh(EnemyWorld& w);
void DoSuprkick(EnemyWorld& w);
void SetBlock2(EnemyWorld& w);
bool Tst4Block(EnemyWorld& w);
bool Tst4Super(EnemyWorld& w);
void AnSeqfrm(EnemyWorld& w, const int8_t* seq);
void AnIncfrm(EnemyWorld& w, int cntLimit, int targetDex);
bool Anim(EnemyWorld& w, const int8_t* seq);
bool Anim1(EnemyWorld& w, const int8_t* seq);
bool Anim3(EnemyWorld& w, const int8_t* seq);
bool Anim7(EnemyWorld& w, const int8_t* seq);
void PlrDetEnd(EnemyWorld& w);
void ChangeDir(EnemyWorld& w);
void DoGun2(EnemyWorld& w);
void DoKnife2(EnemyWorld& w);
void DoKnife3(EnemyWorld& w);
void SetBullet(EnemyWorld& w);
void SetKnf(EnemyWorld& w);
void WeapSfx(EnemyWorld& w);
bool SubPlrNrg(EnemyWorld& w, int dmg);
// HUD panel redraws + sfx stop (engine-service hooks).
void PrntGabex(EnemyWorld& w);
void PrntAmmoc(EnemyWorld& w);
void StopSfx(int sfxId);
// The final name-word store on a front-end plane (Sarah 2D
// SetCell); cellOff is the 64-wide row-major cell index,
// plane is 0 = A, 1 = B (Sarah 2D's Plane order).
void FluffWriteCell(EnemyWorld& w, int plane, int cellOff,
                    uint16_t name);
// Plane clears (clr_scrl_a/b: the CSV already counts them
// reimpl under the render bucket; Sarah 2D plane fills) and
// the sprite-list clear (wipe_sprts, likewise).
void ClrScrlA(EnemyWorld& w);
void ClrScrlB(EnemyWorld& w);
void WipeSprts(EnemyWorld& w);
// wipe_bot (MAIN.S row, still todo there): clear plane B
// rows 16-29 — the message scroll's bottom wipe.
void WipeBot(EnemyWorld& w);
// wait_fade: run frames until the armed fade completes
// (faded_flg set by the fader).
void WaitFade(EnemyWorld& w);
// frame_palette's pal1 -> pal3 copy (the fader owns both
// palette banks of RAM).
void CopyPal1ToPal3(EnemyWorld& w);
// The Sega logo cycle's palette write: `count` words into
// the live palette (pal1) starting at colour firstColor.
void FluffWritePalette(EnemyWorld& w, int firstColor,
                       const uint16_t* words, int count);
// SWD-decompress + DMA-upload one front-end tile asset to
// its source-defined VRAM address (see the kFluffAsset*
// ids below; the frame/font assets use frameChrSet /
// frameChrlen from the world).
void FluffUploadAsset(EnemyWorld& w, int assetId);
// Data-layer tables. The strings, picture blocks and
// palettes live in FLUFF.S / the ROM (NOTES.md lists the
// addresses); these hooks hand them to the flow logic by
// id / index. CreditText returns nullptr at the vector's
// terminating 0 entry.
const char* FluffText(EnemyWorld& w, int textId);
const char* CreditText(EnemyWorld& w, int index);
const uint16_t* FluffBlockData(EnemyWorld& w, int dataId);
const uint16_t* FluffPaletteData(EnemyWorld& w, int palId);
const uint8_t* DemoStream(EnemyWorld& w, int demoDex);
// The message font (font_c): the tile word for a conv_tab
// glyph, top or bottom half of the 8x16 cell.
uint16_t FluffFontTile(EnemyWorld& w, int glyph, bool bottomHalf);
// The $81 stream record's long is the picture's ROM address
// (e.g. FLUFF0B_DAT); resolve it to its name-word block.
const uint16_t* FluffPictureData(EnemyWorld& w, uint32_t romAddress);
// The f_* tables of FLUFF.S, indexed by fluff number: fills
// frameChrlen, frameChrSet, framePnt, frameX, frameY and
// frameTxt from f_sl / f_chr / f_pnts / f_xy / f_txt.
void FluffLoadTables(EnemyWorld& w, int fluffNumber);
// GEMS stop_music (the vblank music dispatch stops the old song
// with it; must tolerate id = -1, the boot value of last_music).
void StopMusic(int id);
// fade_routs: the per-frame fader step (the set_palette/fade
// family lives in the render layer; DarkFader already exists for
// the dark_fader entry point, but nothing declared the plain
// fade_routs call the phase machine makes every frame).
void FadeRouts(EnemyWorld& w);

// Pad hardware: the assembled two-phase read in pre-Joxtab form
// (bits 0-3 raw directions, 4 = B, 5 = C, 6 = A, 7 = Start).
uint8_t PadReadRaw(EnemyWorld& w, int port);
// Frame timing: wait_frm / frame_delay / frame_delay2 as services
// (frame_delay returns true if Start was pressed during the wait —
// the TAS yes of the source).
void WaitFrame(EnemyWorld& w);
bool FrameDelay(EnemyWorld& w, int frames);
void FrameDelay2(EnemyWorld& w, int frames);
// GEMS master controls (audio layer).
void GemsStopAll(EnemyWorld& w);
void GemsPauseAll(EnemyWorld& w);
void GemsResumeAll(EnemyWorld& w);
// Screens the flow routes to (shell/FLUFF layer).
void FluffScreen(EnemyWorld& w, int fluffNumber);
bool ContinueScreen(EnemyWorld& w);  // true = continue chosen (bmi)
void CreditsScreen(EnemyWorld& w);
// GAME.S routines not yet ported.
void Shadows(EnemyWorld& w);
// TRIGGER.S trig_all (nmi4's trigger re-arm).
void TrigAll(EnemyWorld& w);
void Tobs2(EnemyWorld& w);
// Level data/render supply (loader + Sarah 2D own the data).
void SetCharsetA(EnemyWorld& w);
void SetCharsetB(EnemyWorld& w);
void SetScrlA(EnemyWorld& w);
void SetScrlB(EnemyWorld& w);
void LoadLevelTables(EnemyWorld& w);  // LoadSpawnTables -> world
// Editor pack overrides (levelNN.oslevel v3): player start
// {plrX, plrY, mapX, mapY, pixX, pixY} and level music id
// (-1 = the ROM table). No original counterpart.
bool PackStartOverride(int level, int16_t out[6]);
int PackMusicOverride(int level);
const uint16_t* LevelPaletteData(EnemyWorld& w);  // pal_v[levnum]
const uint16_t* PanelLayout(EnemyWorld& w);       // `panel` words
void UploadPanelTiles(EnemyWorld& w);   // dnld_bits' pan_chr upload
void UploadAvalancheBg(EnemyWorld& w);  // set_avalanche's data work
void UploadAnimTile(EnemyWorld& w, int destTile, int srcTile);
void DnldDynaLevel(EnemyWorld& w);  // DnldDyna for the current level
void A2F(EnemyWorld& w);            // a2f font upload (debug paths)
// Vblank render services.
void BlitScrollPlanes(EnemyWorld& w);
void DmaPlr(EnemyWorld& w);
void DmaNme(EnemyWorld& w);
void MvPR2(EnemyWorld& w, int i, int spd);

// ---- DETECT.S batch ----
// Collision attribute bytes (DETECT.S equates).
inline constexpr int kAttrIgnore = 0, kAttrFullSafe = 1,
                     kAttrThlfSafe = 2, kAttrBhlfSafe = 3,
                     kAttrRhlfSafe = 4, kAttrLhlfSafe = 5,
                     kAttrFullStopU = 6, kAttrFullStopD = 7,
                     kAttrFullStopR = 8, kAttrFullStopL = 9,
                     kAttrThlfStop = 0xa, kAttrBhlfStop = 0xb,
                     kAttrRhlfStop = 0xc, kAttrLhlfStop = 0xd,
                     kAttrFullStop = 0xe, kAttrLhlfWater = 0xf,
                     kAttrRhlfWater = 0x10, kAttrFullWater = 0x11,
                     kAttrLogRock = 0x12, kAttrFullClimb = 0x13,
                     kAttrFullWtrStopU = 0x16, kAttrFullStopUL = 0x17,
                     kAttrFullStopUR = 0x18, kAttrFullStopDR = 0x19,
                     kAttrFullStopDL = 0x1a, kAttrIgnoreStopU = 0x1b,
                     kAttrFullStopUD = 0x1c, kAttrFullStopLR = 0x1d,
                     kAttrHandOHand = 0x1e, kAttrSpecial1 = 0x1f,
                     kAttrFullHole = 0x27, kAttrThlfStopUL = 0x28,
                     kAttrBhlfStopUL = 0x29, kAttrRhlfStopUL = 0x2a,
                     kAttrLhlfStopUL = 0x2b, kAttrThlfStopUR = 0x2c,
                     kAttrBhlfStopUR = 0x2d, kAttrRhlfStopUR = 0x2e,
                     kAttrLhlfStopUR = 0x2f, kAttrThlfStopDL = 0x30,
                     kAttrBhlfStopDL = 0x31, kAttrRhlfStopDL = 0x32,
                     kAttrLhlfStopDL = 0x33, kAttrThlfStopDR = 0x34,
                     kAttrBhlfStopDR = 0x35, kAttrRhlfStopDR = 0x36,
                     kAttrLhlfStopDR = 0x37, kAttrFullStopDLR = 0x38,
                     kAttrFullStopULR = 0x39, kAttrThlfWater = 0x3c,
                     kAttrBhlfWater = 0x3d, kAttrFullStopRUD = 0x40,
                     kAttrFullStopLUD = 0x41;
// und_plr named-cell indices (CLIFHANG.S und_plr block: six
// rows of five — top, mid1, mid2, mid3, bot, bot2).
inline constexpr int kUndTop = 0, kUndMid1 = 5, kUndMid2 = 10,
                     kUndMid3 = 15, kUndBot = 20, kUndBot2 = 25;

// und-grid fillers and map addressing (DETECT.S).
void GetUndPlrOld(EnemyWorld& w, int i);
void GetUndPlr2(EnemyWorld& w, int i);
int Gua2(EnemyWorld& w, int x, int y);
int GetUndAddrs(EnemyWorld& w, int i);
int Gundob(EnemyWorld& w, int x, int y);
// Body/hit box getters (DETECT.S get_* family). The pairs are
// the original's register pairs; see NOTES.md for the two
// register-shuffle quirks in get_plr_bodyy / get_nme_bodyx.
void SetXYRegs(EnemyWorld& w);
void GetX(EnemyWorld& w, int i, int& x1, int& x2);
void GetY(EnemyWorld& w, int i, int& y1, int& y2);
void GetXY(EnemyWorld& w, int i, int& x1, int& x2, int& y1, int& y2);
void GetXOb(EnemyWorld& w, int i, int& x1, int& x2);
void GetYOb(EnemyWorld& w, int i, int& y1, int& y2);
void GetPlrBodyXY(EnemyWorld& w, int& x1, int& x2, int& y1, int& y2);
void GetPlrBodyX(EnemyWorld& w, int& x1, int& x2);
void GetPlrBodyY(EnemyWorld& w, int& y1, int& y2);
void GetNmeBodyXY(EnemyWorld& w, int i, int& x1, int& x2, int& y1,
                  int& y2);
void GetNmeBodyX(EnemyWorld& w, int i, int& x1, int& x2);
void GetNmeBodyY(EnemyWorld& w, int i, int& y1, int& y2);
void GetFeetZ(EnemyWorld& w, int i, int& z1, int& z2);
bool GetPlrHitXY(EnemyWorld& w, int& x1, int& x2, int& y1, int& y2);
bool GetNmeHitXY(EnemyWorld& w, int i, int& x1, int& x2, int& y1,
                 int& y2);
// Sprite/sprite collision (DETECT.S).
void Plr2NmeBody(EnemyWorld& w);
void Plr2NmeHit(EnemyWorld& w);
void Prj2NmeHit(EnemyWorld& w);
void Nme2PlrHit(EnemyWorld& w);
void StopPlrRight(EnemyWorld& w, int nme);
void StopPlrLeft(EnemyWorld& w, int nme);
void StopPlrUp(EnemyWorld& w, int nme);
void StopPlrDown(EnemyWorld& w, int nme);
bool TstPlatform(EnemyWorld& w);
// Damage (DETECT.S).
bool SubNmeNrg(EnemyWorld& w, int i);
bool SubNmeNrg1(EnemyWorld& w, int i, int dmg);
bool SubPNrg(EnemyWorld& w, int i);
// SubPlrNrg is already in enemies.cpp (GAME.S combat
// batch, DETECT.S:1924, semantics identical to this
// batch's reading).
bool SetDeadly(EnemyWorld& w, int i, int dmg);
bool SetOuchLft(EnemyWorld& w);
bool SetOuchRte(EnemyWorld& w);
// Player-vs-background tests (DETECT.S). TstObsticle reads
// und_bot+2, as every caller passes it in d1.
bool TstIgnore(EnemyWorld& w, int attr);
bool TstFeetRight(EnemyWorld& w);
bool TstFeetLeft(EnemyWorld& w);
bool TstFeetUp(EnemyWorld& w);
bool TstFeetDn(EnemyWorld& w);
bool TstFullStopR(EnemyWorld& w, int attr);
bool TstFullStopL(EnemyWorld& w, int attr);
bool TstHalfStopR(EnemyWorld& w, int attr);
bool TstHalfStopL(EnemyWorld& w, int attr);
bool TstFullStopU(EnemyWorld& w);
bool TstFullStopU1(EnemyWorld& w, int attr);
bool TstFullStopD(EnemyWorld& w);
bool TstFullStopD1(EnemyWorld& w, int attr);
bool TstHalfStopU(EnemyWorld& w);
bool TstHalfStopD(EnemyWorld& w);
bool TstClimbLeft(EnemyWorld& w);
bool TstClimbRight(EnemyWorld& w);
bool TstCl(EnemyWorld& w);
bool TstCr(EnemyWorld& w);
bool TstSwingLeft(EnemyWorld& w);
bool TstSwingRight(EnemyWorld& w);
bool TstClimbUp(EnemyWorld& w);
bool TstClimbDown(EnemyWorld& w);
bool TstCfallDown(EnemyWorld& w);
bool TstHohLeft(EnemyWorld& w);
bool TstHohRight(EnemyWorld& w);
bool TstEdge(EnemyWorld& w);
bool TstHoles(EnemyWorld& w);
// Tst4Block / Tst4Super are already in enemies.cpp
// (GAME.S combat batch; identical readings).
bool TstS2sLeft(EnemyWorld& w, int i);
bool TstS2sRight(EnemyWorld& w, int i);
bool TstS2sUp(EnemyWorld& w, int i);
bool TstS2sDn(EnemyWorld& w, int i);
// ---- Hooks this batch needs from the GAME.S batch ----
// mv_p_l / mv_p_r (GAME.S): window-checked player x moves
// (d7 = distance); they set walk_l / walk_r in the original.
void MvPL(EnemyWorld& w, int spd);
void MvPR(EnemyWorld& w, int spd);
// set_teeter (GAME.S): enter the edge-teeter state; the
// original always ends tas yes.
bool SetTeeter(EnemyWorld& w);
// clr_punch is already declared/defined in the tree.
// nme_hitclr (CLIFHANG.S:48): the hitdn value a landed hit
// plants in the enemy's record.
inline constexpr int kNmeHitClr = 0x40;
// mj2 (GAME.S): make_jump's shared tail, entered from
// set_ouch_lft/rte via so2.
void Mj2(EnemyWorld& w);

// Climb/special batch (GAME.S, agent-ported).
void ClimbAnim(EnemyWorld& w, const int8_t* seq);
void SwingAnim(EnemyWorld& w, const int8_t* seq);
void CfallAnim(EnemyWorld& w, const int8_t* seq);
void ClimbSwing(EnemyWorld& w);
void ClimbUpD(EnemyWorld& w);
void ClimbDnD(EnemyWorld& w);
void FlipPanim(EnemyWorld& w);
void Cflp1(EnemyWorld& w);
void Sc1(EnemyWorld& w);
void Sc2(EnemyWorld& w);
void Phmov2a(EnemyWorld& w, int spd);

// Scroll camera. Control returns a tail selector (0 = scrolly,
// 2 = scrolly2, 3 = no scroll decision); ScrollTail consumes it.
void ScrollTail(EnemyWorld& w, int tail);
void Scrolly2(EnemyWorld& w);
void MvRte(EnemyWorld& w);
// Right-scroll limit once the 400px view and the
// mapXP+16 sampling bias are applied. Classic rteLim
// when widescreen is off.
int WideRteLim(const EnemyWorld& w);
// If the level starts past WideRteLim, pull the camera
// back before the first plane stream.
void PinWideCamera(EnemyWorld& w);
void MvLft(EnemyWorld& w);
void MvDn(EnemyWorld& w);
void MvUp(EnemyWorld& w);
void ServiceScroll(EnemyWorld& w);
void MoveLeft(EnemyWorld& w);
void MoveRight(EnemyWorld& w);
void MoveUp(EnemyWorld& w);
void MoveDown(EnemyWorld& w);
void MoveLeft2(EnemyWorld& w);
void MoveRight2(EnemyWorld& w);
void MoveUp2(EnemyWorld& w);
void MoveDown2(EnemyWorld& w);

// Map streaming.
int WorkMapPos(EnemyWorld& w);  // also returns the map byte offset
void UnzipLrEdge(EnemyWorld& w, int mapOff, uint16_t* edge);
void UnzipTbEdge(EnemyWorld& w, int mapOff, uint16_t* edge);
void TstUnzipLft(EnemyWorld& w);
void UnzipLeft(EnemyWorld& w);
void TstUnzipRte(EnemyWorld& w);
void UnzipRight(EnemyWorld& w);
void TstUnzipTop(EnemyWorld& w);
void UnzipTop(EnemyWorld& w);
void TstUnzipBot(EnemyWorld& w);
void UnzipBottom(EnemyWorld& w);
void Dml(EnemyWorld& w);
void DmaLft(EnemyWorld& w);
void DmaRte(EnemyWorld& w);
void DmaTop(EnemyWorld& w);
void DmaBot(EnemyWorld& w);
void UnzipScrlA(EnemyWorld& w);

// Object sort + sprite build.
void SortObs(EnemyWorld& w);
void Animater(EnemyWorld& w);
void Sanimater(EnemyWorld& w);
void Frame(EnemyWorld& w, int i);
void Sframe(EnemyWorld& w, int b);
void Clrsprend(EnemyWorld& w);
void TidyObX(EnemyWorld& w);

// Panel / HUD.
void DmpPanel(EnemyWorld& w);

// ---- FLUFF.S front-end (game/fluff.cpp) ----
enum class TitleExit : uint8_t { Start, Demo, Quit };
TitleExit Intro(EnemyWorld& w);
void DoLegals(EnemyWorld& w);
void PrntLegal(EnemyWorld& w);
void PrntStart(EnemyWorld& w);
void PrntOpts(EnemyWorld& w);
void ContPrn(EnemyWorld& w);
bool Continue(EnemyWorld& w);  // `continue` (tas: true = yes)
void Credits(EnemyWorld& w);   // `credits` (no CSV row; backs
                               // MAIN's CreditsScreen hook)
void Fluff(EnemyWorld& w);     // `fluff` frame state machine
void SetFluffRegs(EnemyWorld& w);
void DoSegaLogo(EnemyWorld& w);
void DoSonyLogo(EnemyWorld& w);
void DoTitleAb(EnemyWorld& w);
int WorkScrnA(EnemyWorld& w, int row, int col);  // cell offset
int WorkScrnB(EnemyWorld& w, int row, int col);  // cell offset
void WindowBlock(EnemyWorld& w, int plane, int cellOff,
                 const uint16_t* data, int colsM1, int rowsM1,
                 uint16_t add);
void Printer(EnemyWorld& w, int row, int col, uint16_t nameBase,
             const char* text);
void FramePrint(EnemyWorld& w, const uint16_t* data, int x, int y,
                uint16_t palBase);
// frame_jump states (internal labels in the source):
bool MessageScroll(EnemyWorld& w);  // true = exit the fluff
void FrameFadeDown(EnemyWorld& w);
void FramePalette(EnemyWorld& w);
void FramePrintOld(EnemyWorld& w);
void FramePrintNew(EnemyWorld& w);
void FrameFadeUp(EnemyWorld& w);
void FrameReset(EnemyWorld& w);

// ---- MAIN.S core (game/main.cpp) ----
enum class MainFlow : uint8_t { Normal, DemoEnd, FullRestart };
void BootDefaults(EnemyWorld& w);
void StartGame(EnemyWorld& w);
void SetGame(EnemyWorld& w);
void SetGameRegs(EnemyWorld& w);
void SetLives(EnemyWorld& w);
void SetContinues(EnemyWorld& w);
void SetLevMus(EnemyWorld& w);
void SetDims(EnemyWorld& w);
void SetMaplines(EnemyWorld& w);
void SetupPalette(EnemyWorld& w);
void SetTables(EnemyWorld& w);
void SetTab2(EnemyWorld& w);
void SetLevel(EnemyWorld& w);
void SetAnims(EnemyWorld& w);
void ExtSetup(EnemyWorld& w);
void SetPDefault(EnemyWorld& w);
void SetPlrFrmOffs(EnemyWorld& w);
void SetPlrOb(EnemyWorld& w);
void SetPlr1b(EnemyWorld& w);
void SetPlr(EnemyWorld& w);
void SetPlrUnd(EnemyWorld& w);
void SetTect(EnemyWorld& w);
void TidyVars(EnemyWorld& w);
void TidyVars2(EnemyWorld& w);
void TidyObjects(EnemyWorld& w);
void WipeObs(EnemyWorld& w);
void SetSfx(EnemyWorld& w, int id);
void KillSfx(EnemyWorld& w);
void Randy(EnemyWorld& w);
uint8_t JoyRead(EnemyWorld& w, int port);
void Joy1Read(EnemyWorld& w);
void Joy2Read(EnemyWorld& w);
void Pause(EnemyWorld& w);
void Kluge1(EnemyWorld& w);
void Kluge2(EnemyWorld& w);
MainFlow PlayRecordDemo(EnemyWorld& w);
MainFlow MainStep(EnemyWorld& w);
void WaitPhase(EnemyWorld& w);
void FluffDispatch(EnemyWorld& w);
void LevelSetup(EnemyWorld& w);
MainFlow ChangeLevel(EnemyWorld& w);
MainFlow Resurrect(EnemyWorld& w);
MainFlow GameOverPhase(EnemyWorld& w);
MainFlow MainPhase(EnemyWorld& w);
void VBlankService(EnemyWorld& w);
void SetBlackout(EnemyWorld& w, int dex, int dir);
void SetWhiteout(EnemyWorld& w, int dex, int dir);
void SetWhitein(EnemyWorld& w, int dex, int dir);
void SetBlackin(EnemyWorld& w, int dex, int dir);
void SetAvalanche(EnemyWorld& w);
void DnldBits(EnemyWorld& w);
void SetPanel(EnemyWorld& w);
void Dig1(EnemyWorld& w, int cell, int nibble);
void Digit(EnemyWorld& w, int cell, int byte);
void HexPrintB(EnemyWorld& w, int addr, int value);
void HexPrintW(EnemyWorld& w, int addr, int value);
void Numbers(EnemyWorld& w);
void SpeshFx(EnemyWorld& w);
void TstCycles(EnemyWorld& w);
void ColCycle(EnemyWorld& w);
void ColAnim(EnemyWorld& w);
void AnimChars(EnemyWorld& w);
void DoPlrMeter(EnemyWorld& w);
void DoNmeMeter(EnemyWorld& w);
void SetNmePan(EnemyWorld& w);
void DnldFace(EnemyWorld& w);
void PrintName(EnemyWorld& w, int addr);
void Ptxt(EnemyWorld& w, int addr, const char* text);
void PrintBlock(EnemyWorld& w, const uint16_t* data, int wide, int high,
                int bias, int addr);
void PrntGabex(EnemyWorld& w);

// Restart points.
void SaveRestart(EnemyWorld& w);
void SaveRest(EnemyWorld& w);
void RestRestart(EnemyWorld& w);

// Small GAME.S helpers in this chain.
// NOTE: set_block was on this slice's list but is ALREADY ported in
// enemies.cpp (control batch, with block itself), so frame.cpp does
// not redefine it. PrntGabex, however, is only declared in enemies.h
// (a hook the pickup code calls) — frame.cpp fills it, above.

// Dynamic sprite download. One descriptor per lev_spr_vec set of the
// level: tiles already decompressed (SWD is the loader's job), dat
// the 4-byte frame records (word, w byte, d byte; negative word ends
// the set), pals the per-frame palette offsets (-1 ends the list).
struct DynSpriteSet {
  std::span<const uint8_t> tiles;
  std::span<const uint8_t> dat;
  std::span<const int16_t> pals;
};
void DnldDyna(EnemyWorld& w, std::span<const DynSpriteSet> sets);

// ---------------------------------------------------------------------
// Hooks this slice needs (define in the integrator / test stubs)
// ---------------------------------------------------------------------

// Upload one expanded edge strip to the plane A nametable.
// lr = true: buf holds 64 words in column-major order; the two
// 32-word columns go to VRAM byte addresses addr1/addr2, stepping one
// plane row (128 bytes) per word. lr = false: buf holds 88 words in
// row-major halves; the two 44-word rows go to addr1/addr2,
// contiguous. Cell index on the 64-wide plane = (addr - 0xC000) / 2.
void BlitEdge(EnemyWorld& w, const uint16_t* buf, bool lr,
              uint16_t addr1, uint16_t addr2);

// Write one name word into the panel (window plane) nametable.
// cellOffset is in cells from pan_dbase ($D000); the panel is
// addressed 32 cells wide by the original's auto-increment steps.
void PanelWrite(EnemyWorld& w, int cellOffset, uint16_t name);

// dnld_face's tile upload: copy the 12-tile (384-byte) face
// graphic at byte offset srcOffset into face_data to face_base
// in the panel tile area.
void UploadFaceTiles(EnemyWorld& w, int srcOffset);

// dnld_dyna's tile upload: copy bytes of decompressed sprite tiles
// to dynamic sprite tile index firstTile (d_sprt_area based).
void UploadDynTiles(EnemyWorld& w, int firstTile, const uint8_t* data,
                    size_t bytes);

// Sprite frame geometry from the CLIFHANG.S frmdat tables (static
// data, extraction pending like anim_data.h was). tableId is one of
// the kFrm* ids below; return false for an out-of-range frame.
bool PlrFrmInfo(int frm, int& wCells, int& dCells);
bool NmeFrmInfo(int tableId, int frm, int& wCells, int& dCells);

// frmdat table ids (CLIFHANG.S): kfu, rfl, dyn, exp, knf, rok, uzi,
// cmp, str, box, jud, qua, tra, log, bat, rot.
inline constexpr int kFrmKfu = 0, kFrmRfl = 1, kFrmDyn = 2, kFrmExp = 3,
                     kFrmKnf = 4, kFrmRok = 5, kFrmUzi = 6, kFrmCmp = 7,
                     kFrmStr = 8, kFrmBox = 9, kFrmJud = 10, kFrmQua = 11,
                     kFrmTra = 12, kFrmLog = 13, kFrmBat = 14, kFrmRot = 15;

}  // namespace openstallone
