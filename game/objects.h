// OpenStallone — the object store.
//
// Cliffhanger does not have a struct-per-object. It has sixteen
// objects (maxob) and, for each field, a parallel array of
// sixteen — structure-of-arrays, laid out in named RAM blocks
// (CLIFHANG.S): obxyfrm (x/y/frame), obtyppal (type+palette
// bytes), the obstat block (three status words), obwh, obxyoff,
// and three scratch blocks obtmp123 / obtmp456 / obtmp789.
//
// The status words pack two bit-fields: the HIGH byte carries
// the plain bits (obon, obset, ...) and the LOW byte the "_a"
// bits (obnull, obignore, ...), matching the original's
// ob_stat / ob_stat_a byte accesses and its clr.w word clears.
// The tmp words pack the same way (ob_tmp1 / ob_tmp1a).
#pragma once

#include <cstdint>

namespace openstallone {

inline constexpr int kMaxObjects = 16;  // maxob

// Actor types (NMES.S a_* equates; nme_rout indexes by these).
enum class ActorType : uint8_t {
  Player = 0, Null1, KungFu, ScrollLock, Detect, GunPickup, KnifePickup,
  Bullet1, Rifleman, Bullet2, Knife, Dynaman, Dynamite, Explosion,
  Knifeman1, Knife2, Rockman, RockmanRock, Rockpile, Uziman, Bullet3,
  Enemy, Knifeman2, Avalanch, Avahead, Campfire, Strongman, Boxer, Judo,
  Qualen, Travers, Rifleman2, Log, Splash, Log2, Wfall, Batgen, Bat,
  Stalag, Rockgen, Rockfall, Chopper, Plank, Ledge, Ice, Case, Choprfl,
  Chopdyn, Strngboss, Kfuboss, Boxboss, Levchange, Cdamage, Cflame,
  Cshatter,
};
inline constexpr int kActorTypeCount = 55;

// Status bit numbers (CLIFHANG.S OBSTAT equates).
namespace obstat {  // high byte of stat
inline constexpr int On = 0, XFlip = 1, YFlip = 2, Ouch = 3, Flown = 4,
                     Prior = 5, Set = 6, Dead = 7;
}
namespace obstat_a {  // low byte of stat
inline constexpr int XHit = 0, Shadow = 1, Static = 2, Died = 3, Null = 7;
}
namespace obstat1 {  // high byte of stat1
inline constexpr int Lift = 0, Carry = 1, Hit = 2, Invul = 3, BlockUp = 4,
                     BlockDown = 5, BlockLeft = 6, BlockRight = 7;
}
namespace obstat1_a {  // low byte of stat1
inline constexpr int Blocked = 0, NoTect = 1, InvulSpe = 2, IsProj = 3,
                     YMoveDir = 4, XMoveDir = 5, Ignore = 6, OtherSide = 7;
}
namespace obstat2_a {  // low byte of stat2
inline constexpr int ZTect = 7;
}

// Byte views of a packed status/tmp word.
inline bool HiBit(uint16_t w, int bit) { return (w >> (8 + bit)) & 1; }
inline bool LoBit(uint16_t w, int bit) { return (w >> bit) & 1; }
inline void SetHiBit(uint16_t& w, int bit, bool v) {
  w = static_cast<uint16_t>(v ? (w | (1u << (8 + bit)))
                              : (w & ~(1u << (8 + bit))));
}
inline void SetLoBit(uint16_t& w, int bit, bool v) {
  w = static_cast<uint16_t>(v ? (w | (1u << bit)) : (w & ~(1u << bit)));
}
inline uint8_t HiByte(uint16_t w) { return static_cast<uint8_t>(w >> 8); }
inline uint8_t LoByte(uint16_t w) { return static_cast<uint8_t>(w); }

struct Objects {
  // obxyfrm
  int16_t xpos[kMaxObjects]{};
  int16_t ypos[kMaxObjects]{};
  int16_t frm[kMaxObjects]{};
  // obtyppal
  uint8_t type[kMaxObjects]{};
  uint8_t pall[kMaxObjects]{};
  // obstat block
  uint16_t stat[kMaxObjects]{};
  uint16_t stat1[kMaxObjects]{};
  uint16_t stat2[kMaxObjects]{};
  // obwh / obwho / obxyoff / obfeet
  int16_t wid[kMaxObjects]{};
  int16_t hig[kMaxObjects]{};
  int16_t wido[kMaxObjects]{};
  int16_t higo[kMaxObjects]{};
  int8_t xoff[kMaxObjects]{};
  int8_t yoff[kMaxObjects]{};
  int16_t feet[kMaxObjects]{};
  // obtmp123 / obtmp456 / obtmp789 (word + two byte views each)
  // NOTE: every array needs its own {} — in a multi-declarator
  // declaration the brace binds only to the last declarator,
  // which once left tmp1/2/4/5/7/8 uninitialised.
  uint16_t tmp1[kMaxObjects]{}, tmp2[kMaxObjects]{},
      tmp3[kMaxObjects]{};
  uint16_t tmp4[kMaxObjects]{}, tmp5[kMaxObjects]{},
      tmp6[kMaxObjects]{};
  uint16_t tmp7[kMaxObjects]{}, tmp8[kMaxObjects]{},
      tmp9[kMaxObjects]{};
  // ob_types: the declared actor type word (declare_type).
  uint16_t types[kMaxObjects]{};
  // obanm / obdel: current animation sequence + delay list.
  // The original stores 16-bit-truncated addresses; the port
  // stores real pointers.
  const int16_t* anm[kMaxObjects]{};
  const uint8_t* del[kMaxObjects]{};
  // Detection boxes (obtectxy / obtectwh)
  // obram: per-object spawn/slot word, copied to spawned
  // children (set_dynstk).
  uint16_t ram[kMaxObjects]{};
  // obnrg: per-object energy byte (set_ava_head).
  uint8_t nrg[kMaxObjects]{};
  // For lift objects, the ob_anm word: a byte offset into
  // the lp_vec path table (0, 4, 8, ...). Spawn data sets it.
  uint16_t liftPath[kMaxObjects]{};
  int16_t tectx[kMaxObjects]{};
  int16_t tecty[kMaxObjects]{};
  uint8_t tectw[kMaxObjects]{};
  uint8_t tecth[kMaxObjects]{};
};

}  // namespace openstallone
