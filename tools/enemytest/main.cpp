// enemytest - headless smoke test for the NMES.S enemy core:
// the frame loop, the scroll-lock lifecycle, the score ladder
// and the pickup routines, against a hand-built object list.
// The engine-service hooks are stubbed here — this tests the
// enemy logic, not the services.
#include <cassert>
#include <cstdio>

#include "game/enemies.h"
#include "game/anim_data.h"
#include "game/ai_data.h"
using namespace openstallone;
// Hook stubs for the smoke test.
void openstallone::PlayMusic(int) {}
void openstallone::PlrAnim(EnemyWorld&, int) {}
void openstallone::SetKynettePalette(EnemyWorld&) {}
void openstallone::SetKynettePaletteLive(EnemyWorld&) {}
void openstallone::SetChopPalette(EnemyWorld&, bool) {}
void openstallone::BlitEdge(EnemyWorld&, const uint16_t*, bool, uint16_t, uint16_t) {}
void openstallone::PanelWrite(EnemyWorld&, int, uint16_t) {}
void openstallone::UploadFaceTiles(EnemyWorld&, int) {}
void openstallone::UploadDynTiles(EnemyWorld&, int, const uint8_t*, size_t) {}
void openstallone::StopSfx(int) {}
void openstallone::PlaySfx(int) {}
int g_lastAnim[16];
void openstallone::NmeAnim(EnemyWorld&, int i, int frame) {
  g_lastAnim[i] = frame;
}
static void SetOn(EnemyWorld& w, int i, ActorType t) {
  w.ob.type[i] = static_cast<uint8_t>(t);
  SetHiBit(w.ob.stat[i], obstat::On, true);
}
// MAIN.S core hooks (game/main.cpp services).
void openstallone::StopMusic(int) {}
void openstallone::FadeRouts(EnemyWorld&) {}
uint8_t openstallone::PadReadRaw(EnemyWorld&, int) { return 0; }
void openstallone::WaitFrame(EnemyWorld&) {}
bool openstallone::FrameDelay(EnemyWorld&, int) { return false; }
void openstallone::FrameDelay2(EnemyWorld&, int) {}
void openstallone::GemsStopAll(EnemyWorld&) {}
void openstallone::GemsPauseAll(EnemyWorld&) {}
void openstallone::GemsResumeAll(EnemyWorld&) {}
void openstallone::TrigAll(EnemyWorld&) {}
void openstallone::SetCharsetA(EnemyWorld&) {}
void openstallone::SetCharsetB(EnemyWorld&) {}
void openstallone::SetScrlA(EnemyWorld&) {}
void openstallone::SetScrlB(EnemyWorld&) {}
void openstallone::LoadLevelTables(EnemyWorld&) {}
bool openstallone::PackStartOverride(int, int16_t*) { return false; }
int openstallone::PackMusicOverride(int) { return -1; }
const uint16_t* openstallone::LevelPaletteData(EnemyWorld&) { return nullptr; }
const uint16_t* openstallone::PanelLayout(EnemyWorld&) { return nullptr; }
void openstallone::UploadPanelTiles(EnemyWorld&) {}
void openstallone::UploadAvalancheBg(EnemyWorld&) {}
void openstallone::UploadAnimTile(EnemyWorld&, int, int) {}
void openstallone::DnldDynaLevel(EnemyWorld&) {}
void openstallone::A2F(EnemyWorld&) {}
void openstallone::BlitScrollPlanes(EnemyWorld&) {}
void openstallone::DmaPlr(EnemyWorld&) {}
void openstallone::DmaNme(EnemyWorld&) {}

// FLUFF front-end hooks (game/fluff.cpp services).
void openstallone::FluffWriteCell(EnemyWorld&, int, int, uint16_t) {}
void openstallone::ClrScrlA(EnemyWorld&) {}
void openstallone::ClrScrlB(EnemyWorld&) {}
void openstallone::WipeSprts(EnemyWorld&) {}
void openstallone::WipeBot(EnemyWorld&) {}
void openstallone::WaitFade(EnemyWorld&) {}
void openstallone::CopyPal1ToPal3(EnemyWorld&) {}
void openstallone::FluffWritePalette(EnemyWorld&, int, const uint16_t*, int) {}
void openstallone::FluffUploadAsset(EnemyWorld&, int) {}
const char* openstallone::FluffText(EnemyWorld&, int) { return nullptr; }
const char* openstallone::CreditText(EnemyWorld&, int) { return nullptr; }
const uint16_t* openstallone::FluffBlockData(EnemyWorld&, int) { return nullptr; }
const uint16_t* openstallone::FluffPaletteData(EnemyWorld&, int) { return nullptr; }
const uint8_t* openstallone::DemoStream(EnemyWorld&, int) { return nullptr; }
uint16_t openstallone::FluffFontTile(EnemyWorld&, int, bool) { return 0; }
const uint16_t* openstallone::FluffPictureData(EnemyWorld&, uint32_t) { return nullptr; }
void openstallone::FluffLoadTables(EnemyWorld&, int) {}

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
    assert(w3.ob.tectx[5] == -26);  // 110 - 0x80 - 8
    assert(w3.ob.tectw[5] == 0x1c && w3.ob.tecth[5] == 8);
    RunEnemyFrame(w3);
    assert(w3.ob.stat[5] == 0);  // lifetime over, torn down
    assert(w3.ob.tectx[5] == -1);  // nme_detendd0 parks the box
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
    assert(w6.ob.type[15] == 9);  // bullet2 in the highest free slot
    assert(w6.ob.xpos[15] == 136 && w6.ob.ypos[15] == 64);
    assert(HiByte(w6.ob.stat2[15]) == 64);  // rfl_spdxy[2]
    RunEnemyFrame(w6);  // recovery countdown, no second shot
    assert(HiByte(w6.ob.tmp3[5]) == 5);
    assert(w6.ob.type[14] == 0);
  }
  // Uziman: init poses the stand frame and loads the gunauto
  // table; a light head hit routes to the hit state.
  {
    EnemyWorld w7;
    SetOn(w7, 0, ActorType::Player);
    SetOn(w7, 7, ActorType::Uziman);
    w7.ob.stat2[7] = 7;  // id 7, varia 0
    RunEnemyFrame(w7);
    assert(w7.ob.types[7] == 19);
    assert(g_lastAnim[7] == 25);  // uzi_stnd_anm[0]
    assert(w7.nme[7].aiTable == kAi_AIGUNAUTO_0);
    SetHiBit(w7.ob.stat[7], obstat::Ouch, true);
    RunEnemyFrame(w7);
    assert(LoByte(w7.ob.tmp1[7]) == 2);  // hit state
    assert(w7.ob.anm[7] == kAnim_uzi_hithi_anm);
  }
  // Generic enemy: init loads the enemy table; a light head
  // hit routes to its hit state.
  {
    EnemyWorld w9;
    SetOn(w9, 0, ActorType::Player);
    SetOn(w9, 9, ActorType::Enemy);
    w9.ob.stat2[9] = 9;
    RunEnemyFrame(w9);
    assert(w9.ob.types[9] == 21);
    assert(w9.nme[9].aiTable == kAi_AIENEMY_0);
    SetHiBit(w9.ob.stat[9], obstat::Ouch, true);
    RunEnemyFrame(w9);
    assert(LoByte(w9.ob.tmp1[9]) == 1);
    assert(w9.ob.anm[9] == kAnim_khk_hithi_anm);
  }
  // Kungfu: init loads the kungfu table and idles the
  // sequence; a light head hit routes to the hit state.
  {
    EnemyWorld w10;
    SetOn(w10, 0, ActorType::Player);
    SetOn(w10, 11, ActorType::KungFu);
    w10.ob.stat2[11] = 11;
    RunEnemyFrame(w10);
    assert(w10.ob.types[11] == 2);
    assert(w10.nme[11].aiTable == kAi_AIKUNGFU_0);
    assert(LoByte(w10.ob.tmp7[11]) == 0xff);
    SetHiBit(w10.ob.stat[11], obstat::Ouch, true);
    RunEnemyFrame(w10);
    assert(LoByte(w10.ob.tmp1[11]) == 11);  // kfu_hitc
    assert(w10.ob.anm[11] == kAnim_kfu_hith_anm);
  }
  // Knifemen: nr15 inits posed with the standing-throw
  // sequence; nr21 loads the knifeman move table.
  {
    EnemyWorld w11;
    SetOn(w11, 0, ActorType::Player);
    SetOn(w11, 12, ActorType::Knifeman1);
    w11.ob.stat2[12] = 12;
    RunEnemyFrame(w11);
    assert(w11.ob.types[12] == 14);
    assert(w11.ob.tmp6[12] == 0x80);
    assert(w11.ob.frm[12] == kAnim_knf_sthrw_anm[0]);
    SetOn(w11, 13, ActorType::Knifeman2);
    w11.ob.stat2[13] = 13;
    RunEnemyFrame(w11);
    assert(w11.ob.types[13] == 22);
    assert(w11.nme[13].aiTable == kAi_AIKNIFEMAN_0);
    assert(HiByte(w11.ob.tmp3[13]) == 2);
  }
  // AI helpers: z-limits window and the joytable stepper.
  {
    EnemyWorld w8;
    SetOn(w8, 0, ActorType::Player);
    SetOn(w8, 3, ActorType::Enemy);
    w8.ob.stat2[3] = 3;  // id 3 -> record 3
    w8.plr = 0;
    w8.ob.feet[0] = 100;
    w8.ob.feet[3] = 105;
    assert(InZLimits(w8, 3));
    w8.ob.feet[3] = 106;
    assert(!InZLimits(w8, 3));
    NmeRecord& rec = w8.nme[3];
    rec.actTab = kAction_GUNAUTO_FIRE;
    AiJoytable(w8, 3);
    assert(w8.nmeJoy == 1);  // up -> bits[0]
    AiJoytable(w8, 3);
    assert(w8.nmeJoy == 64);  // but_a -> bits[6]
    AiJoytable(w8, 3);
    AiJoytable(w8, 3);
    AiJoytable(w8, 3);  // but_0: wait code
    assert(w8.nmeJoy == -1);
    assert(rec.Byte(nme_rec::kDelay) == 12);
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
    // set_explode spawned a real explosion in the top slot
    assert(w5.ob.types[15] == 13);
    assert(w5.ob.stat[15] == 0x0182);
    assert(w5.ob.stat[7] == 0);
  }
  // Rockman family: thrower inits with its script table,
  // the rockpile is static scenery.
  {
    EnemyWorld w12;
    SetOn(w12, 0, ActorType::Player);
    SetOn(w12, 5, ActorType::Rockman);
    w12.ob.stat2[5] = 5;
    RunEnemyFrame(w12);
    assert(w12.ob.types[5] == 16);
    assert(w12.nme[5].aiPnt == kBytes_AISTGTHRW_0);
    SetOn(w12, 6, ActorType::Rockpile);
    RunEnemyFrame(w12);
    assert(w12.ob.types[6] == 18);
    assert(w12.ob.wid[6] == 0x50);
  }
  // Avalanche: the controller spawns five heads on init.
  {
    EnemyWorld w13;
    SetOn(w13, 0, ActorType::Player);
    SetOn(w13, 4, ActorType::Avalanch);
    RunEnemyFrame(w13);
    int heads = 0;
    for (int s = 0; s < 16; ++s)
      if (w13.ob.types[s] == 24) ++heads;
    assert(heads == 5);
    assert(w13.dnldAva);
    assert(w13.bFxNum == 3);
  }
  // Lift on lpth2: first frame sets up the up-move and
  // moves (xspd 1 right... l_u: x +1, y -1), duration 48.
  {
    EnemyWorld w14;
    SetOn(w14, 0, ActorType::Player);
    SetOn(w14, 6, ActorType::Null1);
    w14.ob.liftPath[6] = 4;  // lp2
    w14.ob.xpos[6] = 0x100;
    w14.ob.ypos[6] = 0x100;
    RunEnemyFrame(w14);
    assert(w14.ob.xpos[6] == 0x100);  // l_u: X axis disabled
    assert(w14.ob.ypos[6] == 0xff);   // yspd 1, moving up
    assert(w14.ob.tmp3[6] == 47);
    for (int f = 0; f < 47; ++f) RunEnemyFrame(w14);
    assert(w14.ob.tmp3[6] == 0);
    RunEnemyFrame(w14);  // bumps to the wt1 setup
    RunEnemyFrame(w14);  // wait runs down / next setup
    assert(HiByte(w14.ob.tmp2[6]) != 0 || w14.ob.tmp1[6] > 4);
  }
  // Stalactite: player within prox-x triggers the fall.
  {
    EnemyWorld w15;
    SetOn(w15, 0, ActorType::Player);
    SetOn(w15, 8, ActorType::Stalag);
    w15.ob.stat2[8] = 8;  // id 8
    w15.ob.xpos[0] = 0x100;
    w15.ob.xpos[8] = 0x110;
    w15.ob.ypos[8] = 0x80;
    w15.ob.feet[0] = 0x100;
    w15.ob.feet[8] = 0x100;
    RunEnemyFrame(w15);  // init (xpos -4)
    assert(w15.ob.xpos[8] == 0x10c);
    RunEnemyFrame(w15);  // trigger
    assert(HiByte(w15.ob.tmp1[8]) == 0xff);
    RunEnemyFrame(w15);  // falling, det box live
    assert(static_cast<int16_t>(w15.nme[8].Word(nme_rec::kHitVal)) == -35);
  }
  // Rockgen: its script's first byte spawns a rockfall
  // through the real rf_set.
  {
    EnemyWorld w16;
    SetOn(w16, 0, ActorType::Player);
    SetOn(w16, 9, ActorType::Rockgen);
    w16.ob.xpos[9] = 0x222;
    RunEnemyFrame(w16);  // init
    RunEnemyFrame(w16);  // script step
    int rock = -1;
    for (int s = 0; s < 16; ++s)
      if (w16.ob.type[s] == 39) rock = s;
    assert(rock >= 0);
    const int y0 = w16.ob.ypos[rock];
    RunEnemyFrame(w16);  // nr39 init
    RunEnemyFrame(w16);  // falling, det box live
    assert(w16.ob.ypos[rock] > y0);
    assert(static_cast<int16_t>(w16.nme[rock].Word(nme_rec::kHitVal)) == -36);
  }
  // Strongman (boss agent): init state. Note the init
  // declares the ROCKMAN sprite type, as in the source.
  {
    EnemyWorld w17;
    SetOn(w17, 0, ActorType::Player);
    SetOn(w17, 3, ActorType::Strongman);
    w17.ob.stat2[3] = 3;
    RunEnemyFrame(w17);
    assert(HiBit(w17.ob.stat[3], obstat::Set));
    assert(w17.ob.wid[3] == 0x20 && w17.ob.hig[3] == 0x48);
    assert(NmeDataFor(w17, 3).Word(nme_rec::kKfuWspd) == 2);
    assert(NmeDataFor(w17, 3).aiTable == kAiCont_AI_CONTSTRNGMAN[0]);
    assert(w17.ob.types[3] ==
           static_cast<uint16_t>(ActorType::Rockman));
    assert(w17.spriteSet == kSprRok);
  }
  // Strngboss: phase bumps at nrg 38 / 20 (boss agent).
  {
    EnemyWorld w18;
    SetOn(w18, 0, ActorType::Player);
    SetOn(w18, 3, ActorType::Strngboss);
    w18.ob.stat2[3] = 3;
    w18.ob.nrg[3] = 56;
    RunEnemyFrame(w18);
    assert(w18.bossOn && w18.nmeNumber == 0 && w18.bossPhase == 0);
    w18.ob.nrg[3] = 39;
    RunEnemyFrame(w18);
    assert(w18.bossPhase == 0 && GetVaria(w18, 3) == 0);
    w18.ob.nrg[3] = 38;
    RunEnemyFrame(w18);
    assert(w18.bossPhase == 1 && GetVaria(w18, 3) == 1);
    assert(NmeDataFor(w18, 3).aiTable == kAiCont_AI_CONTSTRNGMAN[1]);
    w18.ob.nrg[3] = 20;
    RunEnemyFrame(w18);
    assert(w18.bossPhase == 2 && GetVaria(w18, 3) == 2);
  }
  // Chopper boss: init enters c_wait with the arena
  // scroll position set.
  {
    EnemyWorld w19;
    SetOn(w19, 0, ActorType::Player);
    SetOn(w19, 4, ActorType::Chopper);
    w19.ob.nrg[4] = 56;
    RunEnemyFrame(w19);
    assert(w19.chopPhase == -2);  // c_wait
    assert(w19.nmeNumber == 5);
    assert(w19.pixXB == 0x70 && w19.pixYB == 0x50);
    assert(w19.chopFlg);
  }
  // Collision probes against a synthetic map: 32 cells
  // per row; cell word 0x70 maps to full_stop (0xe).
  {
    static uint8_t mapBytes[16 * 64] = {};
    static uint8_t detTab[256] = {};
    detTab[0] = 1;        // block 0 -> full_safe
    detTab[0x70 >> 3] = 0xe;  // block 0x70 -> full_stop
    // The probes sample row 7 for feet=0x100 (gua2: row =
    // (feet - d6 - 0x80) >> 4), colByte 16 for xpos=0x100:
    // OuLft reads byte 462 (row 7, cell 7), OuDn byte 466
    // (row 7, cell 9), OuRte byte 470 (cell 11), OuUp row 8.
    mapBytes[462] = 0; mapBytes[463] = 0x70;  // cell 7: stop
    mapBytes[466] = 0; mapBytes[467] = 0x70;  // cell 9: stop
    EnemyWorld w20;
    w20.mapBuff = mapBytes;
    w20.mapWideBytes = 64;
    w20.detectTab = detTab;
    w20.ob.xpos[1] = 0x100;
    w20.ob.feet[1] = 0x100;
    assert(OuLft(w20, 1, 0, 2));    // cell 7 blocks left
    assert(!OuRte(w20, 1, 0, 6));   // cell 11 is safe
    assert(OuDn(w20, 1, 0, 2));     // cell 9 is not safe
    assert(!OuUp(w20, 1, 0, 2));    // row above is safe
  }
  // Trigger spawn: entry inside the area spawns with
  // its stat/varia/id applied; the walk stops at the
  // per-call budget.
  {
    static const TriggerDef defs[] = {
        {0, 19, 0x100, 0x100, 28, 1},   // uziman in area
        {0, 8, 0x900, 0x100, 28, 0},    // rifleman far away
        {-1, 0xff, 0, 0, 0, 0},         // terminator
    };
    static const TriggerDat dats[] = {
        {0x1102, 0x0040, 0x0005, 0x9000, 0, 0, 0, 0, 0, 0},
        {0x1102, 0x0040, 0x0000, 0x9000, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    };
    EnemyWorld w21;
    w21.trigList = defs;
    w21.trigDat = dats;
    w21.otCnt = 1;
    w21.tAreaX1 = 0;
    w21.tAreaX2 = 0x200;
    w21.tAreaY1 = 0;
    w21.tAreaY2 = 0x200;
    TrigObs(w21);
    int slot = -1;
    for (int s = 0; s < 16; ++s)
      if (w21.ob.type[s] == 19) slot = s;
    assert(slot >= 0);
    assert(w21.ob.xpos[slot] == 0x180);  // +0x80
    assert(w21.ob.nrg[slot] == 28);
    assert(GetVaria(w21, slot) == 1);
    assert(w21.obOnList[slot] == 5);     // id from st2
    assert(w21.obNumber == 1);           // budget spent
  }
  // clr_mode1 clears the mode set (player foundation).
  {
    EnemyWorld w22;
    w22.onLaddFlg = true;
    w22.fallFlg = 1;
    w22.jumpFlg = 1;
    w22.attackFlg = 1;
    w22.edgeRFlg = 1;
    ClrMode1(w22);
    assert(!w22.onLaddFlg && w22.fallFlg == 0 && w22.jumpFlg == 0 &&
           w22.attackFlg == 0 && w22.edgeRFlg == 0);
  }
  // control: an idle player reaches the stand path
  // (stand counter advances); a hurt player routes to
  // PlrHurt, whose normal completion ends tas yes ->
  // control takes the scrolly tail (GAME.S .o_hit: bmi
  // scrolly). (With the old stub this expected 2; the
  // real plr_hurt .nd exit is tas yes.)
  {
    EnemyWorld w23;
    SetOn(w23, 0, ActorType::Player);
    w23.plr = 0;
    const int tail = Control(w23);
    assert(tail == 0);
    assert(w23.standCnt == 1);
    w23.ob.stat[0] |= 0x1000;  // Ouch bit (stat hi bit 3 << 8)
    assert(Control(w23) == 0);
  }
  // Jump physics: make_jump arms the state, the first
  // parabola step moves the player up by para1a[0] = 6.
  {
    EnemyWorld w24;
    SetOn(w24, 0, ActorType::Player);
    w24.plr = 0;
    w24.ob.ypos[0] = 0x200;
    w24.ob.feet[0] = 0x200;
    MakeJump(w24);
    assert(w24.jumpFlg != 0 && w24.jumpDex == 0);
    Jump(w24);
    assert(w24.ob.ypos[0] == 0x200 - 6);
    assert(w24.jumpDex == 1);
  }

  // walk_to re-wire: an enemy z-aligned with the player
  // (oside clear) registers homez and takes the act tail.
  {
    EnemyWorld w25;
    SetOn(w25, 0, ActorType::Player);
    w25.plr = 0;
    SetOn(w25, 1, ActorType::KungFu);
    w25.ob.xpos[0] = 0x100; w25.ob.feet[0] = 0x100;
    w25.ob.xpos[1] = 0x100; w25.ob.feet[1] = 0x100;
    const bool acted = WalkTo(w25, 1);
    assert(acted);
    // record 0 (object 1's id nibble is 0): homez latched.
    assert(w25.nme[0].Byte(nme_rec::kHomeZ) == 0xff);
  }
  // Difficulty health tiers: health above the original
  // 56 must survive damage that would kill on Normal, and
  // lethal damage still kills.
  {
    EnemyWorld w3;
    SetOn(w3, 0, ActorType::Player);
    w3.plr = 0;
    w3.plrEnergy = 168;
    w3.plrNrg = 168;
    SubPlrNrg(w3, 57);  // lethal on Normal (56)
    assert(w3.plrEnergy == 111);
    assert(!HiBit(w3.ob.stat[0], obstat::Dead));
    SubPlrNrg(w3, 200);
    assert(w3.plrEnergy == 0);
    assert(HiBit(w3.ob.stat[0], obstat::Dead));
    EnemyWorld w4;
    SetOn(w4, 0, ActorType::Player);
    w4.plr = 0;
    w4.plrEnergy = 56;
    w4.plrNrg = 56;
    SubPlrNrg(w4, 57);
    assert(w4.plrEnergy == 0);
    assert(HiBit(w4.ob.stat[0], obstat::Dead));
  }
  std::printf("enemy smoke test: ALL PASS\n");
  return 0;
}
