// spawncheck: simulate the trigger walk (TrigObs/TrigIt)
// over every level with a camera that follows the spawn
// list's progression, and report which entries spawn,
// when bosses appear, and which entries can never trigger.
// Locks hold the camera for a fixed fight time; spawned
// objects despawn when they leave the trigger window.
//
// Limits of the model: the camera follows spawn-list
// progression (not real player movement), locks clear after
// a fixed fight time with all live objects killed, and
// respawn-after-death/checkpoint resets are not modelled.
// It proves reachability and gating order, not exact
// in-game timing. Malformed ROMs are rejected, never read
// out of bounds.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {
std::vector<uint8_t> rom;
bool InRom(size_t o, size_t len) { return o + len <= rom.size(); }
uint32_t U32(size_t o) {
  if (!InRom(o, 4)) return 0;
  return (uint32_t(rom[o]) << 24) | (uint32_t(rom[o + 1]) << 16) |
         (uint32_t(rom[o + 2]) << 8) | rom[o + 3];
}
uint16_t U16(size_t o) {
  if (!InRom(o, 2)) return 0;
  return (uint16_t(rom[o]) << 8) | rom[o + 1];
}
int16_t I16(size_t o) { return static_cast<int16_t>(U16(o)); }

struct Def { int pal, typ, x, y, nrg, varia; };
struct Dat { int st2; };
struct Live { int id, x, y, typ, ttl; };

const char* TypeName(int t) {
  switch (t) {
    case 3: return "ScrollLock"; case 29: return "Qualen";
    case 41: return "Chopper"; case 48: return "Strngboss";
    case 49: return "Kfuboss"; case 50: return "Boxboss";
    case 51: return "Levchange"; default: return "";
  }
}
bool IsBoss(int t) { return t == 23 || t == 29 || t == 30 || t == 41 || t == 48 || t == 49 || t == 50; }
}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) { std::printf("usage: spawncheck <rom>\n"); return 2; }
  FILE* f = std::fopen(argv[1], "rb");
  if (!f) { std::printf("cannot open %s\n", argv[1]); return 2; }
  std::fseek(f, 0, SEEK_END);
  long n = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  rom.resize(n);
  if (std::fread(rom.data(), 1, n, f) != static_cast<size_t>(n)) return 2;
  std::fclose(f);
  if (rom.size() < 0x200 ||
      std::memcmp(rom.data() + 0x100, "SEGA", 4) != 0) {
    std::printf("not a Genesis ROM (%zu bytes)\n", rom.size());
    return 2;
  }

  int problems = 0;
  for (int lev = 0; lev < 15; ++lev) {
    const int wide = U16(0x123A + 2 * lev) / 2;
    const int deep = U16(0x1258 + 2 * lev) / 2;
    static const int kRlim[15] = {2896,448,3328,6208,2640,144,3024,1712,0,1424,4784,112,592,0,0};
    static const int kBlim[15] = {36,804,1092,36,36,804,36,36,804,36,36,3620,20,1668,36};
    const int rlim = kRlim[lev];
    const int blim = kBlim[lev];
    (void)wide; (void)deep;
    const size_t tp = U32(0x1366 + 4 * lev);
    const size_t dp = U32(0x13A2 + 4 * lev);
    std::vector<Def> defs;
    std::vector<Dat> dats;
    for (int i = 0; i < 512; ++i) {
      const size_t o = tp + i * 8;
      if (!InRom(o, 8) || !InRom(dp + i * 14, 14)) break;
      const int pal = static_cast<int8_t>(rom[o]);
      const int typ = rom[o + 1];
      if (pal == -1 && typ == 0xFF) break;
      defs.push_back({pal, typ, I16(o + 2), I16(o + 4), rom[o + 6], rom[o + 7]});
      dats.push_back({U16(dp + i * 14 + 4)});
    }
    const int count = static_cast<int>(defs.size());
    std::vector<int> spawnFrame(count, -1);
    std::vector<char> done(count, 0);
    std::vector<Live> live;
    static const int kMapXY[15][2] = {
        {0,0x28},{0x30,0x324},{0,0x28},{0,0x28},{0,0x28},
        {0x50,0x324},{0,0x28},{0,0x28},{0,0x324},{0,0x28},
        {0x12B0,0x28},{0x70,0xE24},{0,0x28},{0,0},{0,0x28}};
    int camX = kMapXY[lev][0], camY = kMapXY[lev][1];
    int otTab = 0, cotTab = 0, otReset = 0, beenALock = 0;
    int lockHold = 0;
    int spawned = 0;
    const int kMaxFrames = 400000;
    auto reachable = [&](const Def& d) {
      return d.x <= rlim + 0x130 && d.x >= -0x50 &&
             d.y <= blim + 0x120 && d.y >= -0x40;
    };
    int frame = 0;
    for (; frame < kMaxFrames && spawned < count; ++frame) {
      bool anyReachableLeft = false;
      for (int i = 0; i < count; ++i)
        if (!done[i] && reachable(defs[i])) anyReachableLeft = true;
      if (!anyReachableLeft) break;
      // Camera follows the next unspawned entry.
      if (lockHold > 0) {
        if (--lockHold == 0) live.clear();  // arena cleared
      } else {
        for (int i = 0; i < count; ++i) {
          if (done[i]) continue;
          if (defs[i].x > rlim + 0x130 || defs[i].x < -0x50 ||
              defs[i].y > blim + 0x120 || defs[i].y < -0x40)
            continue;  // unreachable: not a camera target
          int tx = defs[i].x - 0x60; if (tx < 0) tx = 0; if (tx > rlim) tx = rlim;
          int ty = defs[i].y - 0x60; if (ty < 0) ty = 0; if (ty > blim) ty = blim;
          if (camX < tx) camX = std::min(tx, camX + 3);
          if (camX > tx) camX = std::max(tx, camX - 3);
          if (camY < ty) camY = std::min(ty, camY + 3);
          if (camY > ty) camY = std::max(ty, camY - 3);
          break;
        }
      }
      const int x1 = camX - 0x50 - (lev == 11 ? 0x30 : 0);
      const int x2 = camX + 0x130 + (lev == 11 ? 0x30 : 0);
      const int y1 = camY - 0x40;
      const int y2 = camY + 0x120;
      // Despawn objects outside the window.
      for (size_t i = 0; i < live.size();) {
        if (--live[i].ttl <= 0 || live[i].x < x1 || live[i].x > x2 || live[i].y < y1 || live[i].y > y2)
          live.erase(live.begin() + i);
        else ++i;
      }
      if (lockHold > 0) continue;
      int otDex = frame == 0 ? 255 : 2;
      for (;;) {
        if (!otReset) { otTab = cotTab; otReset = 0xFF; }
        if (otTab >= count) {
          otReset = 0;
          if (!beenALock) { cotTab = 0; otTab = 0; }
          break;
        }
        const Def& d = defs[otTab];
        const bool isLock = d.typ == 3;
        bool stop = false;
        if (!done[otTab] && d.x >= x1 && d.x <= x2 && d.y >= y1 && d.y <= y2) {
          const int id = dats[otTab].st2 & 0xF;
          bool idBusy = false;
          if (id != 0) for (auto& l : live) if (l.id == id) idBusy = true;
          if (!idBusy && static_cast<int>(live.size()) < 16) {
            done[otTab] = 1;
            spawnFrame[otTab] = frame;
            ++spawned;
            live.push_back({id, d.x, d.y, d.typ, 240});
            if (isLock) {
              beenALock++;
              cotTab = otTab + 1;
              otTab = cotTab;
              otReset = 0;
              lockHold = 180;
              stop = true;
            }
          }
        }
        if (stop) break;
        if (isLock && !done[otTab]) { beenALock++; otReset = 0; break; }
        ++otTab;
        if (--otDex == 0) break;
      }
    }
    std::printf("L%d: %d/%d spawned in %d frames", lev, spawned, count, frame);
    for (int i = 0; i < count; ++i)
      if (IsBoss(defs[i].typ))
        std::printf(" | %s@%d f%d", TypeName(defs[i].typ), i, spawnFrame[i]);
    std::printf("\n");
    for (int i = 0; i < count; ++i) {
      if (done[i]) continue;
      std::printf("  never: #%d type %d %s at (%d,%d)\n", i, defs[i].typ,
                  TypeName(defs[i].typ), defs[i].x, defs[i].y);
      if (IsBoss(defs[i].typ) || defs[i].typ == 3) ++problems;
    }
  }
  std::printf(problems ? "FAIL: %d boss/lock entries never trigger\n"
                       : "OK: every boss and lock triggers\n", problems);
  return problems ? 1 : 0;
}
