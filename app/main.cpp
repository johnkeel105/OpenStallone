// OpenStallone — app shell.
//
// The Daybreak application around the converted game: owns the
// window, the Blast16 renderer, the keyboard, the frame clock
// and every engine-service hook the game code calls (the hooks
// are the port's model of the Genesis hardware services: DMA
// uploads, palette fades, pad reads, vblank waits, and the
// ROM-resident data tables the front-end serves by address).
//
// The game itself is in game/ (a function-by-function
// conversion of the released Cliffhanger source). This file
// contains no game logic and no game data: every asset is read
// from the user's own ROM at runtime, at the addresses the
// retail dump's symbol table records (docs/
// openstallone_symbols.csv). The ROM is verified by CRC
// before those addresses are trusted.
//
// Audio: the GEMS sound driver is Z80 code that ships only
// inside the ROM, so the shell runs it on an emulated Z80 +
// YM2612 + PSG (audio/) — the driver binary and its patch /
// envelope / sequence / sample banks are loaded out of the
// user's ROM at startup, exactly like every other asset. The
// game's music/sfx hooks forward to that player, and each
// pumped frame renders 1/60 s of audio into the SDL stream.
//
// Usage:
//   OpenStallone [rom.md] [--wide] [--ym-core=ymfm|cleanroom]
//                [--audio-backend=openal|sdl]
//                [--headless N [--dump f.bmp]]
//
// Controls (Genesis pad on the keyboard) load from
// openstallone.ini beside the executable; defaults:
//   Arrows/WASD d-pad  X = A  Z = B  C = C
//   Enter Start  Esc back/menu  F fullscreen

#include <SDL3/SDL.h>
#ifdef __vita__
#include "vita_present.h"
#include <psp2/ctrl.h>
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/threadmgr.h>
#include <atomic>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <optional>
#include <cstdio>
#include <filesystem>
#include <cstring>
#include <string>
#include <vector>

#include "audio/gems_player.h"
#ifdef OPENSTALLONE_HAVE_OPENAL
#include "openal_out.h"
#endif
#include "game/clifhang_data.h"
#include "game/enemies.h"
#include "game/frmdat.h"
#include "game/level_loader.h"
#include "game/rom_image.h"
#include "game/swd.h"
#include "src/render/blast16/blast16_renderer.h"

namespace os = openstallone;
using os::EnemyWorld;
using daybreak::render::blast16::Blast16Renderer;
using daybreak::render::blast16::Plane;

// The declared-type -> frmdat table switch (GAME.S:4920-5033;
// frame.cpp keeps its own file-local copy for Frame()).
int NmeFrmTableFor(int declaredType) {
  using os::ActorType;
  switch (static_cast<ActorType>(declaredType)) {
    case ActorType::KungFu: return os::kFrmKfu;
    case ActorType::Rifleman: return os::kFrmRfl;
    case ActorType::Dynaman: return os::kFrmDyn;
    case ActorType::Explosion: return os::kFrmExp;
    case ActorType::Knifeman1: return os::kFrmKnf;
    case ActorType::Knifeman2: return os::kFrmKnf;
    case ActorType::Rockman: return os::kFrmRok;
    case ActorType::Rockpile: return os::kFrmRok;
    case ActorType::Uziman: return os::kFrmUzi;
    case ActorType::Enemy: return os::kFrmUzi;
    case ActorType::Campfire: return os::kFrmCmp;
    case ActorType::Strongman: return os::kFrmStr;
    case ActorType::Boxer: return os::kFrmBox;
    case ActorType::Judo: return os::kFrmJud;
    case ActorType::Qualen: return os::kFrmQua;
    case ActorType::Travers: return os::kFrmTra;
    case ActorType::Rifleman2: return os::kFrmRfl;
    case ActorType::Log: return os::kFrmLog;
    case ActorType::Log2: return os::kFrmLog;
    case ActorType::Bat: return os::kFrmBat;
    case ActorType::Chopper: return os::kFrmRot;
    case ActorType::Choprfl: return os::kFrmRfl;
    case ActorType::Strngboss: return os::kFrmStr;
    case ActorType::Kfuboss: return os::kFrmKfu;
    case ActorType::Boxboss: return os::kFrmBox;
    default: return -1;
  }
}

// The *_anim routines select the sprite family (nme_handles
// in the source) immediately before nme_anim runs. Hybrid
// families (the strongman walks on str frames while its
// declared type is still rockman for one tick) need that
// selection, not the declared type, to pick the DMA table.
int NmeFrmTableForSpriteSet(int spriteSet) {
  switch (spriteSet) {
    case os::kSprRfl: return os::kFrmRfl;
    case os::kSprUzi: return os::kFrmUzi;
    case os::kSprKfu: return os::kFrmKfu;
    case os::kSprKnf: return os::kFrmKnf;
    case os::kSprExp: return os::kFrmExp;
    case os::kSprDyn: return os::kFrmDyn;
    case os::kSprRok: return os::kFrmRok;
    case os::kSprCmp: return os::kFrmCmp;
    case os::kSprLog: return os::kFrmLog;
    case os::kSprBat: return os::kFrmBat;
    case os::kSprStr: return os::kFrmStr;
    case os::kSprBox: return os::kFrmBox;
    case os::kSprJud: return os::kFrmJud;
    case os::kSprQua: return os::kFrmQua;
    case os::kSprTra: return os::kFrmTra;
    case os::kSprRot: return os::kFrmRot;
    default: return -1;
  }
}

namespace {

// ------------------------------------------------------------------
// Retail-ROM addresses (from the SYM table; see header note).
// ------------------------------------------------------------------
constexpr uint32_t kAddrPlrFrmspr = 0x20000;
constexpr uint32_t kFrmspr[16] = {
    0x60000,   // kfu
    0x6B3FC,   // rfl
    0x6F446,   // dyn
    0x7236A,   // exp
    0x7368E,   // knf
    0x80000,   // rok
    0x8AC4A,   // uzi
    0x942A6,   // cmp
    0x943F8,   // str
    0x98954,   // box
    0xA0000,   // jud
    0xA7EEA,   // qua
    0xB187C,   // tra
    0xBD9C4,   // log
    0xD6116,   // bat
    0xBF240,   // rot
};
constexpr uint32_t kAddrPanChr = 0xD0000;
constexpr uint32_t kAddrFaceData = 0xD0F40;  // face_data
constexpr uint32_t kAddrKynPal = 0xD23FC;
constexpr uint32_t kAddrPalVector = 0x11FE;  // pal_v
constexpr uint32_t kAddrSprVector = 0x8554;  // lev_spr_vec
constexpr uint32_t kAddrDatVector = 0x8590;  // lev_dat_vec
constexpr uint32_t kAddrPalOffVector = 0x85CC;  // lev_pal_vec
constexpr uint32_t kAddrCreditVect = 0x17AB2;   // creditstextvect
constexpr uint32_t kAddrDemoVec = 0x177A4;      // demo_vec
constexpr uint32_t kAddrFPnts = 0x18222;
constexpr uint32_t kAddrFXy = 0x18246;
constexpr uint32_t kAddrFChr = 0x1826A;
constexpr uint32_t kAddrFSl = 0x1828E;
constexpr uint32_t kAddrFTxt = 0x182A0;
constexpr uint32_t kAddrFontC = 0xE0000;
// FluffUploadAsset sources (SWD-packed .seg blobs).
constexpr uint32_t kFluffAssetAddr[6] = {0xDA0E2, 0xD8D8E, 0xD6E26,
                                         0xD8524, 0,      0xE00B8};
constexpr int kFluffAssetTile[6] = {1, 0, 0, 308, 0, 512};
// FluffText ids (enemies.h kTxt*).
constexpr uint32_t kFluffTextAddr[17] = {
    0x19D5C, 0x19D69, 0x19D75, 0x19D81, 0x19D8D, 0x19D99, 0x19DAD,
    0x19DC5, 0x19DDC, 0x19DF3, 0x19E09, 0x19E20, 0x19E3C, 0x19E57,
    0x19E73, 0x19E8D, 0x179D4};
// FluffBlockData ids (enemies.h kFluffData*).
constexpr uint32_t kFluffBlockAddr[5] = {0x19A84, 0xD884A + 4, 0xD6722 + 4,
                                         0xD8370 + 4, 0x199C6};
// FluffPaletteData ids (enemies.h kFluffPal*).
constexpr uint32_t kFluffPalAddr[5] = {0x19C5C, 0x19CDC, 0x186A6, 0x19A04,
                                       0x19B5A};

// ------------------------------------------------------------------
// Shell state.
// ------------------------------------------------------------------
os::RomImage gRom;
Blast16Renderer gFx;
openstallone::audio::GemsPlayer gPlayer;
SDL_AudioStream* gAudioStream = nullptr;
// Playback backend (--audio-backend): OpenAL Soft is the
// default when the build has it (John's call, 2026-12-02 —
// the SDL stream layer is where this shell's dropout
// history lived, P-28..P-42); the SDL stream remains one
// flag away and is the automatic fallback when OpenAL is
// absent or fails to start.
enum class AudioBackend { OpenAl, Sdl };
#ifdef OPENSTALLONE_HAVE_OPENAL
AudioBackend gAudioBackend = AudioBackend::OpenAl;
OpenAlOut gOpenAl;
#else
AudioBackend gAudioBackend = AudioBackend::Sdl;
#endif
int gAudioAcc = 0;  // fractional samples-per-frame accumulator
SDL_Window* gWindow = nullptr;
SDL_Renderer* gSdlRenderer = nullptr;
SDL_Texture* gTexture = nullptr;
bool gHeadless = false;
#ifdef __vita__
// Off on Vita: the log path is beside the executable
// (app0:, read-only) and the per-sample RMS pass costs CPU
// every frame for nothing. --audio-log still turns it on.
bool gAudioLog = false;
#else
bool gAudioLog = true;  // on by default while the Windows
                        // audio dropout is being hunted
#endif
bool gForceDemo = false;
std::string gCaptureDir;
int gCaptureEvery = 0;

bool gTrace = false;
bool gQuit = false;
bool gBackPress = false;  // Escape in the front-end: one B press
uint64_t gPumpFrames = 0;      // frames pumped (script clock)
// Diagnostic audio log (--audio-log): one line per event
// in openstallone-audio.log beside the executable's
// working directory, so a sound dropout on a tester's
// machine leaves evidence.
void AudioLog(const char* what) {
  if (!gAudioLog) return;
  // Beside the executable, not the working directory: a
  // shortcut with a different Start-in folder must not
  // lose the evidence file.
  static const std::string path = [] {
    if (const char* base = SDL_GetBasePath())
      return std::string(base) + "openstallone-audio.log";
    return std::string("openstallone-audio.log");
  }();
  static FILE* f = std::fopen(path.c_str(), "a");
  if (!f) return;
  std::fprintf(f, "frame %llu %s\n",
               static_cast<unsigned long long>(gPumpFrames), what);
  std::fflush(f);
}

// Rendered-audio level accumulators for the per-second log
// line: they separate "the driver rendered silence" from
// "the device consumed non-silent samples" on a tester's
// machine.
double gAudioSumSq = 0;
int64_t gAudioSamples = 0;
int64_t gRenderedFrames = 0;
int64_t gQueuedFrames = 0;
int64_t gDiscardedFrames = 0;
int gAudioPeak = 0;

uint64_t gLastTickNs = 0;      // pacing
#ifdef __vita__
// Vita timing instrumentation (vita-perf): per-frame costs
// accumulated and written once a second to perf.log.
struct PerfAcc {
  uint64_t frames = 0;
  uint64_t gameNs = 0, vblankNs = 0, renderNs = 0, presentNs = 0,
           audioNs = 0, waitNs = 0, totalNs = 0, maxTotalNs = 0;
  uint64_t lastEndNs = 0, windowStartNs = 0;
  int minQueued = 1 << 30;
  int underruns = 0;
} gPerf;
uint64_t gPerfRenderNs = 0;  // set by Present()
uint64_t gPerfUploadNs = 0;
#endif
uint8_t gPadBits[2] = {0, 0};  // raw pad bytes (PadReadRaw layout)
bool gWindowOn = false;        // HUD window plane visible

// Per-level caches (owned storage behind the loader's spans).
struct LevelCache {
  bool loaded = false;
  std::vector<uint8_t> patA, blkA, mapA, patB, blkB, mapB;
  std::array<uint16_t, 64> palettes{};
  std::array<uint8_t, 128> paletteBytes{};
  os::SpawnTables spawn;
  std::vector<uint8_t> dynTilesStore;
  std::vector<uint8_t> dynDatStore;
  std::vector<int16_t> dynPalStore;
  std::vector<os::DynSpriteSet> dynSets;
  // Editor pack v3 overrides.
  bool packDims = false;
  int packWide = 0, packDeep = 0;
  bool packHasStart = false;
  int16_t packStart[6]{};
  int packMusic = -1;
};
LevelCache gLevel;
int gLevelNum = -1;

// Pending sprite-tile DMA (programmed by NmeAnim/PlrAnim,
// executed by the DmaNme/DmaPlr vblank hooks).
struct TileDma {
  uint32_t srcRom;
  int dstTile;
  size_t bytes;
};
std::vector<TileDma> gDmaPlr;
// nme_anim programs one DMA slot per nme id (ob_stat2_a
// & $f); dma_nme services only slots 0-4, one per frame
// in slot order, last writer wins within a slot.
std::optional<TileDma> gDmaNmeSlots[8];

// Owned copies for ROM word data served to the game.
std::vector<uint16_t> gWordPool;  // scratch for swapped words
std::array<std::string, 17> gTextStore;
std::string gCreditStore;
std::vector<uint16_t> gBlockStore, gPalStore, gPicStore, gTabStore;
// Fluff pictures alternate between gPicStore and gTabStore:
// message_scroll saves frame_pnt as o_frame_pnt before
// loading the next picture, so the new load must not
// overwrite the store the old picture points into.
int gPicStoreNext = 0;  // 0 = gPicStore next, 1 = gTabStore
std::vector<uint8_t> gDemoStore;

const uint8_t* RomPtr(uint32_t addr) { return gRom.Data().data() + addr; }

uint16_t Swap16(const uint8_t* p) {
  return static_cast<uint16_t>((p[0] << 8) | p[1]);
}

// Copy `count` big-endian words out of the ROM into owned,
// host-order storage and return a pointer to them.
const uint16_t* RomWords(uint32_t addr, size_t count,
                         std::vector<uint16_t>& store) {
  store.assign(count, 0);
  if (addr >= gRom.Data().size()) return store.data();
  const size_t availWords = (gRom.Data().size() - addr) / 2;
  const size_t n = std::min(count, availWords);
  const uint8_t* p = RomPtr(addr);
  for (size_t i = 0; i < n; ++i) store[i] = Swap16(p + 2 * i);
  return store.data();
}

// SWD-decompress the ROM blob at `addr` (self-terminating).
std::vector<uint8_t> RomUnpack(uint32_t addr, size_t cap = 0x40000) {
  if (addr >= gRom.Data().size()) return {};
  std::vector<uint8_t> out(cap);
  const size_t avail = gRom.Data().size() - addr;
  const int n = os::DecompressSwd(RomPtr(addr), avail, out.data(), out.size());
  if (n < 0) return {};
  out.resize(static_cast<size_t>(n));
  return out;
}

// ------------------------------------------------------------------
// Frame pump: events + present + 60 Hz pacing. Used by the
// shell's main loop and by the game's own wait hooks (the
// front-end's blocking screens run inside game calls, so the
// waits pump from here).
// ------------------------------------------------------------------
EnemyWorld* gWorldPtr = nullptr;  // owned by main()

// Present's composited framebuffer (side bands and the
// avalanche clip are applied here, not in the nametable).
std::vector<uint8_t> gPresented;

void PaintWideMargins(const EnemyWorld& w, int shift, int mapPx) {
  if (shift == 0 || gPresented.empty() || w.fluffFlag != 0) return;
  const int width = gFx.DisplayWidth();
  if (width <= 256) return;
  // Level 14 keeps the classic 256px picture (shift 72).
  // Other narrow maps center the map; shift includes the
  // +16 bias, so the map itself starts 16px left of shift.
  const int viewL = w.levnum == 14 ? shift : shift - 16;
  const int viewR = w.levnum == 14 ? shift + 256 : viewL + mapPx;
  auto at = [&](uint8_t* base, int x, int y) {
    return base + (static_cast<size_t>(y) * width + x) * 4;
  };
  // Mirror the planes only. A second render with the
  // sprite list cleared supplies the backdrop, so a
  // character standing on the edge is not copied into
  // the side band.
  static std::vector<uint8_t> backdrop;  // reused: no per-frame malloc
  backdrop.clear();
  if (w.levnum != 14) {
    gFx.ClearSprites();
    gFx.Render();
    const size_t bytes = static_cast<size_t>(width) * 224 * 4;
    backdrop.assign(gFx.FrameData(), gFx.FrameData() + bytes);
  }
  for (int y = 32; y < 224; ++y) {
    for (int x = 0; x < width; ++x) {
      if (x >= viewL && x < viewR) continue;
      uint8_t* dst = at(gPresented.data(), x, y);
      if (w.levnum == 14 || backdrop.empty()) {
        dst[0] = dst[1] = dst[2] = 0;
        dst[3] = 255;
        continue;
      }
      const int src = x < viewL ? viewL + (viewL - 1 - x)
                                : viewR - 1 - (x - viewR);
      if (src < viewL || src >= viewR || src < 0 || src >= width) continue;
      std::memcpy(dst, at(backdrop.data(), src, y), 4);
    }
  }
}

// The avalanche replaces plane B with a 512px snow map
// authored for a 256px window. The extra 144px is a
// different slice of that map (often the wrap), so snow
// chunks sit where the level should be and the head
// sprites no longer meet the wall. Keep plane B inside
// the classic span; the wide strip shows plane A and sprites.
void RenderPresented(const EnemyWorld& w) {
  const int width = gFx.DisplayWidth();
  const int height = 224;
  const size_t bytes = static_cast<size_t>(width) * height * 4;
  const uint8_t emptyTile[32] = {};
  gFx.LoadTiles(2047, emptyTile, 32);
  const bool clipSnow =
      w.fluffFlag == 0 && w.bFxNum == 3 && width > 256;
  if (!clipSnow) {
    gFx.Render();
    gPresented.assign(gFx.FrameData(), gFx.FrameData() + bytes);
    return;
  }
  const int pw = gFx.PlaneWidthCells();
  const int ph = gFx.PlaneHeightCells();
  static std::vector<uint16_t> saved;  // reused: no per-frame malloc
  saved.resize(static_cast<size_t>(pw) * ph);
  for (int y = 0; y < ph; ++y)
    for (int x = 0; x < pw; ++x)
      saved[static_cast<size_t>(y) * pw + x] = gFx.GetCell(Plane::B, x, y);
    gFx.FillPlane(Plane::B, openstallone::kEmptyName);
    gFx.Render();
    static std::vector<uint8_t> noSnow;
    noSnow.assign(gFx.FrameData(), gFx.FrameData() + bytes);
  for (int y = 0; y < ph; ++y)
    for (int x = 0; x < pw; ++x)
      gFx.SetCell(Plane::B, x, y, saved[static_cast<size_t>(y) * pw + x]);
  gFx.Render();
  gPresented.assign(gFx.FrameData(), gFx.FrameData() + bytes);
  for (int y = 0; y < height; ++y) {
    std::memcpy(gPresented.data() + (static_cast<size_t>(y) * width + 256) * 4,
                noSnow.data() + (static_cast<size_t>(y) * width + 256) * 4,
                static_cast<size_t>(width - 256) * 4);
  }
}

void Present() {
  // Widescreen toggle (Tyler, 2026-12-04): switch the
  // display width live, keeping VRAM and game state.
  if (!gHeadless && gWorldPtr != nullptr && gTexture != nullptr) {
    const int want = gWorldPtr->widescreenOpt
                         ? daybreak::render::blast16::kWideWidth
                         : 256;
    static int retryCooldown = 0;
    if (retryCooldown > 0) --retryCooldown;
    if (gFx.DisplayWidth() != want && retryCooldown == 0) {
      // Create the replacement texture first; only swap
      // on success so a failed create can never leave a
      // null texture for SDL_UpdateTexture.
      SDL_Texture* next = SDL_CreateTexture(
          gSdlRenderer, SDL_PIXELFORMAT_RGBA32,
          SDL_TEXTUREACCESS_STREAMING, want, 224);
      if (next == nullptr) retryCooldown = 60;
      if (next != nullptr) {
        SDL_SetTextureScaleMode(next, SDL_SCALEMODE_NEAREST);
        SDL_DestroyTexture(gTexture);
        gTexture = next;
        gFx.SetDisplayWidth(want);
        const bool classic = want == 256;
        SDL_SetRenderLogicalPresentation(gSdlRenderer, want,
                                         classic ? 192 : 224,
                                         SDL_LOGICAL_PRESENTATION_LETTERBOX);
#ifndef __vita__
        if (!gWorldPtr->fullscreenOpt) {
          SDL_SetWindowSize(gWindow, want * 3,
                            classic ? want * 3 * 3 / 4 : 224 * 3);
        }
#endif
      }
    }
  }
  // Palettes: pal1 is the live CRAM buffer blitted each vblank.
  // fade_routs writes the scaled fade palette into it on
  // every step (see FadeRouts), and the game writes it
  // directly for palette cycling and boss swaps, so the
  // upload is a plain copy.
  EnemyWorld& w = *gWorldPtr;
  for (int bank = 0; bank < 4; ++bank)
    gFx.SetPalette(bank, w.pal1Cram + bank * 16);

  // Scroll (sampling offsets). In game the display scrolls are
  // pix_x/y and pix_xb/yb. While the front end owns the screen
  // (fluffFlag set) the hardware scroll table is written from
  // pix_x_copy / pix_y_copy instead — packed plane A in the
  // high word, plane B in the low word; SetFluffRegs puts
  // -4/-4 there and the story scroller animates them. Reading
  // the game scrolls during fluff left the legal/title screens
  // shifted by wherever the camera last was once a game had
  // run (P-17).
  // Game-mode center shift for maps narrower than 400px.
  // Applied to sprites via NarrowShift and to the planes
  // here; the side bands are painted on the framebuffer
  // after Render so a straddling tile is not rewritten.
  int wideShift = 0;
  int wideMapPx = 0;
  if (w.fluffFlag != 0) {
    // Wide mode centers the whole front-end stack
    // (logo, menus, story screens) in the 400px view
    // (Tyler, 2026-12-04): shift sampling left by the
    // 72px half-difference.
    const int centerShift = gFx.DisplayWidth() > 256 ? 72 : 0;
    // Same VDP-subtract conversion as the game branch: the
    // scroll table values are negated into sampling offsets.
    // Passing them raw ran the story scroller backwards and
    // wrapped a duplicated sliver onto the title's left edge.
    gFx.SetHScrollMode(daybreak::render::blast16::HScrollMode::Full);
    if (centerShift != 0) {
      // Wide front-end sides (Tyler, 2026-12-04): extend
      // each plane's edge columns outward so the menu
      // sits on its own background (white on the title)
      // instead of black bars.
      // Plane B rows 23-24 carry the scrolling story
      // text (Tyler, 2026-12-04): the side fill stops
      // above them so the text scrolls through the
      // wide sides untouched.
      // Side bands mirror the background art flipped
      // (Tyler, 2026-12-05): side cell c copies art
      // cell 63-c with the horizontal flip toggled, so
      // the menu background continues seamlessly.
      auto mirrorName = [](uint16_t n) {
        return static_cast<uint16_t>(n ^ 0x0800);
      };
      // The title menu (title song) has no story text
      // band, so its sides fill full height (Tyler,
      // 2026-12-05: no black bar at the bottom).
      // Only story screens carry the text band;
      // title, credits, and continue fill full
      // height (sweep P11).
      const bool storyText = w.musicNumber == 6 || w.lastMusic == 6 ||
                             w.musicNumber == 4 || w.lastMusic == 4;
      const int fillRows = storyText ? 23 : 32;
      for (int r = 0; r < 32; ++r) {
        for (int c = 55; c < 64; ++c) {
          if (r < fillRows)
            gFx.SetCell(Plane::B, c, r,
                        mirrorName(gFx.GetCell(Plane::B, 63 - c, r)));
          gFx.SetCell(Plane::A, c, r, openstallone::kEmptyName);
        }
        for (int c = 32; c < 41; ++c) {
          if (r < fillRows)
            gFx.SetCell(Plane::B, c, r,
                        mirrorName(gFx.GetCell(Plane::B, 63 - c, r)));
          gFx.SetCell(Plane::A, c, r, openstallone::kEmptyName);
        }
      }
    }
    gFx.SetScroll(Plane::A,
                  -static_cast<int16_t>(w.pixXCopy >> 16) - centerShift,
                  static_cast<int16_t>(w.pixYCopy >> 16));
    gFx.SetScroll(Plane::B,
                  -static_cast<int16_t>(w.pixXCopy & 0xFFFF) - centerShift,
                  static_cast<int16_t>(w.pixYCopy & 0xFFFF));
  } else {
    // The VDP subtracts the horizontal scroll value when
    // sampling (pix_x is the negated camera: it counts down as
    // the camera moves right), while vertical scroll is added.
    // Blast16 takes sampling offsets, so the horizontal values
    // are negated here.
    // The vblank blits pix_x_copy/pix_y_copy; fx4's packed B
    // words carry pix+pix_b, which pixXB/pixYB alone miss.
    // Qualen (level 14) centers the classic 256px view.
    // Other narrow maps center the map itself. +16 matches
    // NarrowShift: the sampler starts at mapXP+16.
    wideMapPx = w.mapWideBytes > 0 ? (w.mapWideBytes / 2) * 16 : 0;
    wideShift = !w.widescreenOpt
                    ? 0
                    : w.levnum == 14
                          ? 72
                          : (wideMapPx > 0 && wideMapPx < 400
                                 ? (400 - wideMapPx) / 2 + 16
                                 : 0);
    const int hA = -static_cast<int16_t>(w.pixXCopy >> 16) - wideShift;
    const int hB = -static_cast<int16_t>(w.pixXCopy & 0xFFFF) - wideShift;
    gFx.SetScroll(Plane::A, hA, static_cast<int16_t>(w.pixYCopy >> 16));
    gFx.SetScroll(Plane::B, hB, static_cast<int16_t>(w.pixYCopy & 0xFFFF));
    // Game mode is per-line H-scroll, but the vblank DMA
    // writes only lines 32-223 of the table; lines 0-31
    // (behind the panel window) keep stale values.
    gFx.SetHScrollMode(daybreak::render::blast16::HScrollMode::PerLine);
    for (int y = 0; y < 224; ++y) gFx.SetLineScroll(y, hA, y < 32 ? 0 : hB);
  }

  // HUD window plane.
  const bool wantWindow = gWindowOn && w.fluffFlag == 0;
  if (wantWindow) {
    // The panel window is the full 32-cell width of the
    // H32 display (VDP regs 17/18), four rows tall. In
    // wide mode the window pushes out to the full 50
    // cells, with the panel body tile filling the
    // extension (Tyler, 2026-12-04).
    if (gFx.DisplayWidth() > 256) {
      gFx.SetWindow(50, false, 4, false);
      // Layout names carry the panel bias (pan_off +
      // priority) when printed; the fill names do too.
      static constexpr uint16_t kExtFill[4] = {0xC781, 0xC78C, 0xC793,
                                               0xC795};
      for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 9; ++c)
          gFx.SetCell(Plane::Window, c, r, kExtFill[r]);
        for (int c = 41; c < 50; ++c)
          gFx.SetCell(Plane::Window, c, r, kExtFill[r]);
      }
    } else {
      gFx.SetWindow(32, false, 4, false);
    }
  } else {
    gFx.DisableWindow();
  }

  // Sprites from the built hardware list.
  auto uploadSprites = [&]() {
    gFx.ClearSprites();
    for (int k = 0; k < w.sprind && k < 80; ++k) {
      const auto& sp = w.sprtAttr[k];
      const int wc = ((sp.size >> 2) & 3) + 1;
      const int hc = (sp.size & 3) + 1;
      gFx.SetSprite(k, daybreak::render::blast16::MakeSprite(
                           sp.x - 128, sp.y - 128, wc, hc, sp.attr, sp.link));
    }
  };
  uploadSprites();
#ifdef __vita__
  const uint64_t renderStart = SDL_GetTicksNS();
#endif
  RenderPresented(w);
  PaintWideMargins(w, wideShift, wideMapPx);
#ifdef __vita__
  const uint64_t uploadStart = SDL_GetTicksNS();
  gPerfRenderNs = uploadStart - renderStart;
#endif
  if (gHeadless) return;
  const int width = gFx.DisplayWidth();
  const uint8_t* frame = gPresented.data();
  // Invincibility flicker: the original toggles the player's
  // Null bit every frame — Gabe flashes on the ground and
  // after a respawn, the same flash his knocked-out enemies
  // show before they come back (Tyler, 2026-11-29). Render
  // the true phase: flash, then immediately back alive.
  // Vita included: one 400x224 (or 256x224) upload to the
  // streaming texture, scaled to 960x544 on the GPU by the
  // native VITA gxm renderer.
  SDL_UpdateTexture(gTexture, nullptr, frame, width * 4);
  SDL_RenderClear(gSdlRenderer);
  SDL_RenderTexture(gSdlRenderer, gTexture, nullptr, nullptr);
  SDL_RenderPresent(gSdlRenderer);
#ifdef __vita__
  gPerfUploadNs = SDL_GetTicksNS() - uploadStart;
#endif
}

bool WriteBmp(const char* path, const uint8_t* rgba, int width,
              int height);

// Rebuild the playback stream on the default device. Used
// when the device changes under us (headphones, driver
// reset, device switch): SDL keeps the old stream bound to
// a dead device and Puts keep succeeding into silence.
int gWdLastQueued = 0;
int gWdStuck = 0;
void ReopenAudioStream() {
  SDL_AudioSpec spec{};
  spec.format = SDL_AUDIO_S16;
  spec.channels = 2;
  spec.freq = openstallone::audio::YM2612::kNativeRate;
#ifdef __vita__
  spec.freq = 48000;
#endif
  // Open first, swap only on success: destroying the old
  // stream before a failed open left the session silent
  // with no retry path.
  SDL_AudioStream* fresh = SDL_OpenAudioDeviceStream(
      SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
  if (!fresh) {
    char line[192];
    std::snprintf(line, sizeof(line), "stream rebuild FAILED: %s",
                  SDL_GetError());
    AudioLog(line);
    return;
  }
  if (gAudioStream) SDL_DestroyAudioStream(gAudioStream);
  gAudioStream = fresh;
#ifdef __vita__
  {
    SDL_AudioSpec srcSpec{};
    srcSpec.format = SDL_AUDIO_S16;
    srcSpec.channels = 2;
    srcSpec.freq = openstallone::audio::YM2612::kNativeRate;
    SDL_SetAudioStreamFormat(gAudioStream, &srcSpec, &spec);
  }
#endif
  SDL_ResumeAudioStreamDevice(gAudioStream);
  gWdLastQueued = 0;
  gWdStuck = 0;
  AudioLog("stream rebuild ok");
}


#ifdef __vita__
// ------------------------------------------------------------------
// Vita audio worker (vita-perf 8, 2026-12-05). The whole GEMS
// player -- the Z80 running the ROM's sound driver, the ymfm
// YM2612 and the PSG, unchanged -- runs on its own thread
// pinned to CPU core 1, so its ~60% of a core no longer sits
// in the main loop. The game thread only queues the 68k-side
// driver commands (start/stop song, pause/resume, stop all)
// into a lock-free single-producer ring; the worker drains
// the ring before each 256-sample chunk, writes the commands
// into the driver FIFO exactly as before, renders, and feeds
// the SDL stream, keeping ~45 ms queued. Music tempo stays
// sample-driven (the driver's 59.94 Hz heartbeat is raised
// from the sample count), so the sound itself is identical;
// only when a command lands moves, by at most one chunk
// (~5 ms) relative to the old frame-slice placement.
// ------------------------------------------------------------------
enum class SoundOp : uint8_t {
  StartSong, StartMusic, StopSong, PauseAll, ResumeAll, StopAll
};
struct SoundCmd {
  SoundOp op;
  int16_t arg;
};
struct AudioWorker {
  static constexpr uint32_t kRing = 256;  // power of two
  static constexpr int kChunk = 256;      // native frames per render
  static constexpr int kTarget = 2400;    // ~45 ms queued at 53267 Hz
  SoundCmd ring[kRing];
  std::atomic<uint32_t> head{0};  // written by the game thread
  std::atomic<uint32_t> tail{0};  // written by the worker
  std::atomic<bool> running{false};
  std::atomic<bool> soundOn{true};
  // Stats, read once a second by the perf log.
  std::atomic<uint64_t> busyNs{0};
  std::atomic<uint64_t> frames{0};
  std::atomic<int> minQueued{1 << 30};
  std::atomic<int> underruns{0};
  std::atomic<int> cpu{-1};
  std::atomic<int> putFailures{0};
  std::atomic<int> ringFull{0};
  SceUID thread = -1;
} gAudioWorker;

bool AudioWorkerActive() {
  return gAudioWorker.running.load(std::memory_order_acquire);
}

// Game thread: queue one driver command. A full ring (256
// pending commands, never seen in practice) waits briefly
// rather than drop a music change.
void QueueSoundCmd(SoundOp op, int arg) {
  AudioWorker& w = gAudioWorker;
  const uint32_t h = w.head.load(std::memory_order_relaxed);
  for (int spins = 0;
       h - w.tail.load(std::memory_order_acquire) >= AudioWorker::kRing;
       ++spins) {
    if (spins == 0) w.ringFull.fetch_add(1, std::memory_order_relaxed);
    if (spins > 200) return;  // worker gone: drop
    sceKernelDelayThread(500);
  }
  w.ring[h & (AudioWorker::kRing - 1)] =
      SoundCmd{op, static_cast<int16_t>(arg)};
  w.head.store(h + 1, std::memory_order_release);
}

void ApplySoundCmd(const SoundCmd& c) {
  switch (c.op) {
    case SoundOp::StartSong: gPlayer.StartSong(c.arg); break;
    case SoundOp::StartMusic: gPlayer.StartMusic(c.arg); break;
    case SoundOp::StopSong: gPlayer.StopSong(c.arg); break;
    case SoundOp::PauseAll: gPlayer.PauseAll(); break;
    case SoundOp::ResumeAll: gPlayer.ResumeAll(); break;
    case SoundOp::StopAll: gPlayer.StopAll(); break;
  }
}

int AudioWorkerMain(SceSize, void*) {
  AudioWorker& w = gAudioWorker;
  static int16_t buf[2 * AudioWorker::kChunk];
  static const int16_t silence[2 * AudioWorker::kChunk] = {};
  uint64_t chunks = 0;
  while (w.running.load(std::memory_order_acquire)) {
    // Commands first, in order, so a command queued before
    // this chunk's samples is in the FIFO when they render.
    uint32_t t = w.tail.load(std::memory_order_relaxed);
    const uint32_t h = w.head.load(std::memory_order_acquire);
    while (t != h) {
      ApplySoundCmd(w.ring[t & (AudioWorker::kRing - 1)]);
      ++t;
    }
    w.tail.store(t, std::memory_order_release);

    const int queued = SDL_GetAudioStreamQueued(gAudioStream) / 4;
    if (queued >= AudioWorker::kTarget) {
      sceKernelDelayThread(1000);
      continue;
    }
    if (chunks > 200) {  // past the start-up fill
      if (queued < w.minQueued.load(std::memory_order_relaxed))
        w.minQueued.store(queued, std::memory_order_relaxed);
      if (queued == 0) w.underruns.fetch_add(1, std::memory_order_relaxed);
    }
    const uint64_t t0 = SDL_GetTicksNS();
    gPlayer.Render(buf, AudioWorker::kChunk);
    // Sound off (Options): the driver keeps advancing exactly
    // as when on, and silence keeps the device paced.
    const bool on = w.soundOn.load(std::memory_order_relaxed);
    if (!SDL_PutAudioStreamData(gAudioStream, on ? buf : silence,
                                sizeof(buf)))
      w.putFailures.fetch_add(1, std::memory_order_relaxed);
    w.busyNs.fetch_add(SDL_GetTicksNS() - t0, std::memory_order_relaxed);
    w.frames.fetch_add(AudioWorker::kChunk, std::memory_order_relaxed);
    if ((chunks++ & 255) == 0)
      w.cpu.store(sceKernelGetCpuId(), std::memory_order_relaxed);
  }
  return 0;
}

void StopAudioWorker() {
  AudioWorker& w = gAudioWorker;
  if (!w.running.exchange(false)) return;
  if (w.thread >= 0) {
    sceKernelWaitThreadEnd(w.thread, nullptr, nullptr);
    sceKernelDeleteThread(w.thread);
    w.thread = -1;
  }
}

// Start once the SDL stream exists. Returns false (and the
// shell keeps the old main-thread path) if the thread
// cannot be created.
bool StartAudioWorker() {
  if (!gAudioStream || !gPlayer.Ready()) return false;
  AudioWorker& w = gAudioWorker;
  w.running.store(true, std::memory_order_release);
  w.thread = sceKernelCreateThread(
      "os_audio", AudioWorkerMain, 0x10000100 - 8,  // a little above the default user priority
      256 * 1024, 0, SCE_KERNEL_CPU_MASK_USER_1, nullptr);
  if (w.thread < 0 || sceKernelStartThread(w.thread, 0, nullptr) < 0) {
    w.running.store(false, std::memory_order_release);
    char line[96];
    std::snprintf(line, sizeof(line), "audio worker start FAILED 0x%08x",
                  static_cast<unsigned>(w.thread));
    VitaBootLog(line);
    return false;
  }
  VitaBootLog("audio worker started on core 1");
  return true;
}
#endif  // __vita__

// Backend-neutral views of the playback device for the
// frame pump: whether anything is live, and how many
// frames sit queued on it.
bool AudioDeviceLive() {
#ifdef OPENSTALLONE_HAVE_OPENAL
  if (gAudioBackend == AudioBackend::OpenAl) return gOpenAl.Ok();
#endif
  return gAudioStream != nullptr;
}
int AudioQueuedFrames() {
#ifdef OPENSTALLONE_HAVE_OPENAL
  if (gAudioBackend == AudioBackend::OpenAl)
    return gOpenAl.QueuedFrames();
#endif
  return gAudioStream ? SDL_GetAudioStreamQueued(gAudioStream) / 4 : 0;
}


// Keyboard controls, loaded from the [controls] section
// of openstallone.ini beside the executable (or the
// working directory) — one settings file for options and
// controls (Tyler, 2026-12-04). A legacy controls.txt is
// still read when the ini carries no control lines.
// Format: one "name = Key, Key" line per action; # starts
// a comment. Key names are SDL scancode names (Up, W, Z,
// Return, Space, F11, Escape...). Missing file or lines
// keep the engine defaults.
struct Controls {
  std::vector<SDL_Scancode> up{SDL_SCANCODE_UP, SDL_SCANCODE_W};
  std::vector<SDL_Scancode> down{SDL_SCANCODE_DOWN, SDL_SCANCODE_S};
  std::vector<SDL_Scancode> left{SDL_SCANCODE_LEFT, SDL_SCANCODE_A};
  std::vector<SDL_Scancode> right{SDL_SCANCODE_RIGHT, SDL_SCANCODE_D};
  std::vector<SDL_Scancode> a{SDL_SCANCODE_X};
  std::vector<SDL_Scancode> b{SDL_SCANCODE_Z};
  std::vector<SDL_Scancode> c{SDL_SCANCODE_C, SDL_SCANCODE_SPACE};
  std::vector<SDL_Scancode> start{SDL_SCANCODE_RETURN};
  std::vector<SDL_Scancode> fullscreen{SDL_SCANCODE_F};
  std::vector<SDL_Scancode> quit{SDL_SCANCODE_ESCAPE};
};
Controls gControls;

std::string Trim(const std::string& v) {
  const size_t b = v.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return "";
  const size_t e = v.find_last_not_of(" \t\r\n");
  return v.substr(b, e - b + 1);
}

std::string SettingsPath(bool forWrite);  // defined below

std::string ReadTextFile(const std::string& path) {
  std::string text;
  if (FILE* f = std::fopen(path.c_str(), "rb")) {
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
      text.append(buf, n);
    std::fclose(f);
  }
  return text;
}

bool ParseControls(const std::string& text) {
  bool found = false;
  size_t pos = 0;
  while (pos < text.size()) {
    const size_t nl = text.find('\n', pos);
    std::string line = Trim(text.substr(
        pos, nl == std::string::npos ? std::string::npos : nl - pos));
    pos = nl == std::string::npos ? text.size() : nl + 1;
    if (line.empty() || line[0] == '#') continue;
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string name = Trim(line.substr(0, eq));
    std::vector<SDL_Scancode>* target = nullptr;
    if (name == "up") target = &gControls.up;
    else if (name == "down") target = &gControls.down;
    else if (name == "left") target = &gControls.left;
    else if (name == "right") target = &gControls.right;
    else if (name == "a") target = &gControls.a;
    else if (name == "b") target = &gControls.b;
    else if (name == "c") target = &gControls.c;
    else if (name == "start") target = &gControls.start;
    else if (name == "fullscreen") target = &gControls.fullscreen;
    else if (name == "quit" || name == "back") target = &gControls.quit;
    if (!target) continue;
    std::vector<SDL_Scancode> keys;
    const std::string rest = line.substr(eq + 1);
    size_t kp = 0;
    while (kp < rest.size()) {
      const size_t comma = rest.find(',', kp);
      const std::string keyName = Trim(rest.substr(
          kp, comma == std::string::npos ? std::string::npos
                                          : comma - kp));
      kp = comma == std::string::npos ? rest.size() : comma + 1;
      if (keyName.empty()) continue;
      const SDL_Scancode sc = SDL_GetScancodeFromName(keyName.c_str());
      if (sc != SDL_SCANCODE_UNKNOWN) keys.push_back(sc);
    }
    if (!keys.empty()) {
      *target = keys;
      found = true;
    }
  }
  return found;
}

void LoadControls() {
  if (!ParseControls(ReadTextFile(SettingsPath(false)))) {
    // Legacy fallback: a controls.txt from before the merge.
    std::string path;
    if (std::filesystem::exists("controls.txt")) {
      path = "controls.txt";
    } else if (const char* base = SDL_GetBasePath()) {
      path = std::string(base) + "controls.txt";
    }
    if (!path.empty()) ParseControls(ReadTextFile(path));
  }
  // Spacebar is a second jump (C) button (Tyler,
  // 2026-12-04): appended after loading so an older
  // ini with c = C alone still gets it; the next
  // settings save writes it into the ini.
  if (std::find(gControls.c.begin(), gControls.c.end(),
                SDL_SCANCODE_SPACE) == gControls.c.end())
    gControls.c.push_back(SDL_SCANCODE_SPACE);
}

// Settings persistence: the options page values
// (difficulty, sound, fullscreen, skip-logos) and the
// keyboard controls share openstallone.ini beside the
// executable (working directory first) and reload on the
// next launch. Saved the moment a value changes, so
// quitting mid-menu keeps them.
std::string SettingsPath(bool /*forWrite*/) {
  // One resolved path for read and write: an existing
  // working-directory ini wins for both.
  if (std::filesystem::exists("openstallone.ini"))
    return "openstallone.ini";
  if (const char* base = SDL_GetBasePath())
    return std::string(base) + "openstallone.ini";
  return "openstallone.ini";
}

struct SavedOptions {
  int difficulty = -1;
  int sound = -1;
  int fullscreen = -1;
  int skipLogos = -1;
  int shadowBlend = -1;
  int cinemaDialog = -1;
  int widescreen = -1;
};
SavedOptions gSavedOptions;

void SaveSettings() {
  if (!gWorldPtr) return;
  const EnemyWorld& w = *gWorldPtr;
  const std::string path = SettingsPath(true);
  if (FILE* f = std::fopen(path.c_str(), "wb")) {
    std::fprintf(f, "# OpenStallone settings\n");
    std::fprintf(f, "[options]\n");
    std::fprintf(f, "difficulty=%d\n", static_cast<int>(w.difficulty));
    std::fprintf(f, "sound=%d\n", w.soundOn ? 1 : 0);
    std::fprintf(f, "fullscreen=%d\n", w.fullscreenOpt ? 1 : 0);
    std::fprintf(f, "skip_logos=%d\n", w.skipLogosOpt ? 1 : 0);
    std::fprintf(f, "shadow_blend=%d\n", w.shadowBlendOpt ? 1 : 0);
    std::fprintf(f, "cinema_dialog=%d\n", w.cinemaDialogOpt ? 1 : 0);
    std::fprintf(f, "widescreen=%d\n", w.widescreenOpt ? 1 : 0);
    std::fprintf(f, "\n[controls]\n");
    auto writeKeys = [&](const char* name,
                         const std::vector<SDL_Scancode>& keys) {
      std::fprintf(f, "%s = ", name);
      bool first = true;
      for (SDL_Scancode sc : keys) {
        std::fprintf(f, "%s%s", first ? "" : ", ",
                     SDL_GetScancodeName(sc));
        first = false;
      }
      std::fprintf(f, "\n");
    };
    writeKeys("up", gControls.up);
    writeKeys("down", gControls.down);
    writeKeys("left", gControls.left);
    writeKeys("right", gControls.right);
    writeKeys("a", gControls.a);
    writeKeys("b", gControls.b);
    writeKeys("c", gControls.c);
    writeKeys("start", gControls.start);
    writeKeys("fullscreen", gControls.fullscreen);
    writeKeys("back", gControls.quit);
    std::fclose(f);
  }
  gSavedOptions = {static_cast<int>(w.difficulty), w.soundOn ? 1 : 0,
                   w.fullscreenOpt ? 1 : 0, w.skipLogosOpt ? 1 : 0,
                   w.shadowBlendOpt ? 1 : 0, w.cinemaDialogOpt ? 1 : 0, w.widescreenOpt ? 1 : 0};
}

void LoadSettings() {
  if (!gWorldPtr) return;
  EnemyWorld& w = *gWorldPtr;
  const std::string path = SettingsPath(false);
  std::string text;
  if (FILE* f = std::fopen(path.c_str(), "rb")) {
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
      text.append(buf, n);
    std::fclose(f);
  }
  size_t pos = 0;
  bool inOptions = true;  // legacy files have no section header
  while (pos < text.size()) {
    const size_t nl = text.find('\n', pos);
    const std::string line = Trim(text.substr(
        pos, nl == std::string::npos ? std::string::npos : nl - pos));
    pos = nl == std::string::npos ? text.size() : nl + 1;
    if (line.empty() || line[0] == '#') continue;
    if (line[0] == '[') {
      inOptions = line == "[options]";
      continue;
    }
    if (!inOptions) continue;  // [controls] has its own parser
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string name = Trim(line.substr(0, eq));
    const int value = std::atoi(Trim(line.substr(eq + 1)).c_str());
    if (name == "difficulty" && value >= 0 && value <= 2)
      w.difficulty = static_cast<uint8_t>(value);
    else if (name == "sound")
      w.soundOn = value != 0;
    else if (name == "fullscreen")
      w.fullscreenOpt = value != 0;
    else if (name == "skip_logos")
      w.skipLogosOpt = value != 0;
    else if (name == "shadow_blend")
      w.shadowBlendOpt = value != 0;
    else if (name == "cinema_dialog")
      w.cinemaDialogOpt = value != 0;
    else if (name == "widescreen")
      w.widescreenOpt = value != 0;
  }
  gSavedOptions = {static_cast<int>(w.difficulty), w.soundOn ? 1 : 0,
                   w.fullscreenOpt ? 1 : 0, w.skipLogosOpt ? 1 : 0,
                   w.shadowBlendOpt ? 1 : 0, w.cinemaDialogOpt ? 1 : 0, w.widescreenOpt ? 1 : 0};
}

void SaveSettingsIfChanged() {
  if (!gWorldPtr) return;
  const EnemyWorld& w = *gWorldPtr;
  if (static_cast<int>(w.difficulty) != gSavedOptions.difficulty ||
      (w.soundOn ? 1 : 0) != gSavedOptions.sound ||
      (w.fullscreenOpt ? 1 : 0) != gSavedOptions.fullscreen ||
      (w.skipLogosOpt ? 1 : 0) != gSavedOptions.skipLogos ||
      (w.shadowBlendOpt ? 1 : 0) != gSavedOptions.shadowBlend ||
      (w.cinemaDialogOpt ? 1 : 0) != gSavedOptions.cinemaDialog ||
      (w.widescreenOpt ? 1 : 0) != gSavedOptions.widescreen)
    SaveSettings();
}

bool AnyDown(const bool* keys, const std::vector<SDL_Scancode>& list) {
  for (SDL_Scancode sc : list)
    if (keys[sc]) return true;
  return false;
}
bool AnyPressed(SDL_Scancode sc, const std::vector<SDL_Scancode>& list) {
  for (SDL_Scancode k : list)
    if (k == sc) return true;
  return false;
}

void PollInput() {
  if (gHeadless) {
    // Scripted attract-mode run: press Start once the title
    // menu is up, then let the game play itself out.
    gPadBits[0] = (gPumpFrames >= 1500 && gPumpFrames < 1560) ? 0x80 : 0;
    gPadBits[1] = 0;
    return;
  }
  SDL_Event ev;
  while (SDL_PollEvent(&ev)) {
    if (ev.type == SDL_EVENT_QUIT) gQuit = true;
    if ((ev.type == SDL_EVENT_AUDIO_DEVICE_ADDED ||
         ev.type == SDL_EVENT_AUDIO_DEVICE_REMOVED) &&
        !ev.adevice.recording) {
      // SDL migrates default-playback streams itself;
      // destroying/reopening on every hotplug only adds
      // gaps and failure chances. The watchdog + retry
      // cover a genuinely dead stream.
      char line[96];
      std::snprintf(line, sizeof(line), "audio device %s id=%u",
                    ev.type == SDL_EVENT_AUDIO_DEVICE_ADDED ? "added"
                                                            : "removed",
                    static_cast<unsigned>(ev.adevice.which));
      AudioLog(line);
    }
    if (ev.type == SDL_EVENT_KEY_DOWN &&
        AnyPressed(ev.key.scancode, gControls.quit)) {
      // Escape backs out one menu level instead of closing
      // the game (Tyler, 2026-12-04): in the front-end it
      // presses B (Options page -> title, Level Select ->
      // title); in play it returns to the title menu. The
      // window close button still quits.
      if (gWorldPtr && gWorldPtr->fluffFlag != 0)
        gBackPress = true;
      else if (gWorldPtr)
        gWorldPtr->escapeToTitle = true;
      else
        gQuit = true;
    }
    if (ev.type == SDL_EVENT_KEY_DOWN &&
        AnyPressed(ev.key.scancode, gControls.fullscreen)) {
      if (gWorldPtr) gWorldPtr->fullscreenOpt = !gWorldPtr->fullscreenOpt;
    }
  }
#ifndef __vita__  // the Vita window is always fullscreen
  if (gWindow && gWorldPtr) {
    const bool fs =
        (SDL_GetWindowFlags(gWindow) & SDL_WINDOW_FULLSCREEN) != 0;
    if (fs != gWorldPtr->fullscreenOpt)
      SDL_SetWindowFullscreen(gWindow, gWorldPtr->fullscreenOpt);
  }
#endif
#ifdef __vita__
  // Front-end vs play is fluffFlag: logos, title, Options,
  // Level Select, story/fluff screens, continue and credits
  // set it; gameplay (including pause and the attract demo)
  // clears it. Menu bindings apply only while it is set.
  uint8_t vitaBits = VitaPadBits();
  const uint32_t raw = VitaRawButtons();
  const bool inFrontEnd = gWorldPtr && gWorldPtr->fluffFlag != 0;
  // Face and Start bits held in the front-end stay suppressed
  // after a game starts until each is released, so an X press
  // that confirms START GAME cannot also kick on the first
  // play frame (and a held Start cannot immediately pause).
  static uint8_t suppress = 0;
  // An X that ended the attract demo stays dead in the
  // front-end until released, so it cannot also confirm
  // START GAME on the title it just returned to.
  static bool demoXLatch = false;
  const bool crossDown = (raw & SCE_CTRL_CROSS) != 0;
  if (!crossDown) demoXLatch = false;
  if (inFrontEnd) {
    suppress = static_cast<uint8_t>(vitaBits & 0xF0);
    // X = confirm (Genesis Start), including starting a game
    // from the title and skipping clips that Start can skip.
    // Triangle is not confirm (it is only a block shortcut
    // in play); only the physical Cross button counts.
    if (crossDown && !demoXLatch) {
      vitaBits |= 0x80;
      vitaBits &= static_cast<uint8_t>(~0x10);
    } else if (crossDown) {
      vitaBits &= static_cast<uint8_t>(~0x10);  // latched: no B either
    }
    // Circle = back one menu (Genesis B). On the title B
    // does nothing, so Circle is harmless there.
    if (raw & SCE_CTRL_CIRCLE) {
      vitaBits |= 0x10;
      vitaBits &= static_cast<uint8_t>(~0x20);
    }
  } else {
    const uint8_t held = vitaBits;
    vitaBits = static_cast<uint8_t>(held & ~suppress);
    suppress = static_cast<uint8_t>(suppress & held);
    // Attract demo: X acts as Start, so it ends the demo
    // through the game's own Start-edge exit (PlayRecordDemo
    // -> DemoExit, same as pressing Start). The rising edge
    // comes from the game's debounce of the live pad.
    if (gWorldPtr && gWorldPtr->demoMode && crossDown) {
      vitaBits |= 0x80;
      vitaBits &= static_cast<uint8_t>(~0x10);
      demoXLatch = true;
    }
  }
  // Select is not a Genesis button. On a rising edge it
  // uses the same path as Escape on PC: in the front-end
  // it presses B (backs out of Options / Level Select; on
  // the title itself B does nothing), and in play it sets
  // escapeToTitle, which MainPhase already uses to fade,
  // stop music through the audio command ring, and
  // FullRestart into Intro. The pause screen has no quit
  // option, so Select goes straight to the title.
  static bool selectHeld = false;
  const bool selectDown = VitaSelectDown();
  if (selectDown && !selectHeld) {
    if (inFrontEnd)
      gBackPress = true;
    else if (gWorldPtr)
      gWorldPtr->escapeToTitle = true;
  }
  selectHeld = selectDown;
  if (gBackPress) {
    vitaBits |= 0x10;  // B
    gBackPress = false;
  }
  gPadBits[0] = vitaBits;
  gPadBits[1] = 0;
  return;
#endif
  const bool* keys = SDL_GetKeyboardState(nullptr);
  uint8_t bits = 0;
  if (AnyDown(keys, gControls.up)) bits |= 0x01;
  if (AnyDown(keys, gControls.down)) bits |= 0x02;
  if (AnyDown(keys, gControls.left)) bits |= 0x04;
  if (AnyDown(keys, gControls.right)) bits |= 0x08;
  if (AnyDown(keys, gControls.b)) bits |= 0x10;
  if (AnyDown(keys, gControls.c)) bits |= 0x20;
  if (AnyDown(keys, gControls.a)) bits |= 0x40;
  if (AnyDown(keys, gControls.start)) bits |= 0x80;
  if (gBackPress) {  // Escape in the front-end = B (back)
    bits |= 0x10;
    gBackPress = false;
  }
  gPadBits[0] = bits;
  gPadBits[1] = 0;
}

void PumpFrame() {
  if (gTrace && gWorldPtr && (gPumpFrames % 600) == 0)
    std::fprintf(stderr,
                 "[pump %llu] lev %d phase %d fluff %d faded %d pfader %d\n",
                 static_cast<unsigned long long>(gPumpFrames),
                 gWorldPtr->levnum, gWorldPtr->nmiPhase, gWorldPtr->fluffFlag,
                 gWorldPtr->fadedFlg, gWorldPtr->pfader);
#ifdef __vita__
  const uint64_t pumpStart = SDL_GetTicksNS();
  if (gPerf.lastEndNs != 0) gPerf.gameNs += pumpStart - gPerf.lastEndNs;
  if (gPerf.windowStartNs == 0) gPerf.windowStartNs = pumpStart;
#endif
  PollInput();
  // The vblank service tick (v_blank): pad reads with
  // debounce, the GEMS sfx/music dispatch, the sprite DMA
  // flushes, the panel dump and the fluff fade step. The
  // game code was written expecting the shell to run this
  // once per frame (see VBlankService's header in
  // game/main.cpp); without it the front-end never sees a
  // pad press and sprite tiles never reach the renderer.
  if (gWorldPtr) os::VBlankService(*gWorldPtr);
  SaveSettingsIfChanged();
#ifdef __vita__
  const uint64_t presentStart = SDL_GetTicksNS();
  gPerf.vblankNs += presentStart - pumpStart;
#endif
  Present();
#ifdef __vita__
  const uint64_t audioStart = SDL_GetTicksNS();
  gPerf.renderNs += gPerfRenderNs;
  gPerf.presentNs += gPerfUploadNs;
#endif
  if (gCaptureEvery > 0 && (gPumpFrames % gCaptureEvery) == 0) {
    char path[512];
    std::snprintf(path, sizeof(path), "%s/frame_%06llu.bmp",
                  gCaptureDir.c_str(),
                  static_cast<unsigned long long>(gPumpFrames));
    WriteBmp(path, gPresented.empty() ? gFx.FrameData() : gPresented.data(),
             gFx.DisplayWidth(), 224);
  }
  // Audio: render this frame's slice of sound (53267 Hz /
  // 60 fps, fractionally accumulated). Headless runs render
  // and discard, so the sound driver's state advances exactly
  // as it does windowed.
#ifdef __vita__
  if (AudioWorkerActive()) {
    // The worker on core 1 renders and feeds the device;
    // the main thread only passes on the sound toggle.
    gAudioWorker.soundOn.store(!gWorldPtr || gWorldPtr->soundOn,
                               std::memory_order_relaxed);
  } else
#endif
  {
    gAudioAcc += openstallone::audio::YM2612::kNativeRate;
    int frames = gAudioAcc / 60;
    gAudioAcc %= 60;
    // Windowed: keep ~100 ms queued so host pacing jitter
    // never starves the device into crackle. Extra samples
    // advance the sound driver in real time; the queue
    // drains back to the target on its own.
    const bool soundOnTop = !gWorldPtr || gWorldPtr->soundOn;
    if (!gHeadless && AudioDeviceLive() && soundOnTop) {
      const int queued = AudioQueuedFrames();
#ifdef __vita__
      // ~75 ms: SDL's Vita device pulls 1024 frames at 48 kHz
      // (~1136 native frames) per period, so 50 ms left too
      // little margin for one slow frame.
      constexpr int kQueueTarget = 4000;
      if (queued < gPerf.minQueued) gPerf.minQueued = queued;
      if (queued == 0 && gPumpFrames > 120) ++gPerf.underruns;
#else
      constexpr int kQueueTarget = 2667;
#endif
      if (queued < kQueueTarget) frames += kQueueTarget - std::max(queued, 0);
    }
    // Retry a failed (re)open once a second: a transient
    // device failure must not silence the session. (SDL
    // backend only: an OpenAL start failure already fell
    // back to SDL at startup.)
    if (!gHeadless && gAudioBackend == AudioBackend::Sdl &&
        !gAudioStream && (gPumpFrames % 60) == 0)
      ReopenAudioStream();
    static std::array<int16_t, 2 * 8192> buf;
    if (frames <= 8192) {
      gPlayer.Render(buf.data(), frames);
      if (gAudioLog) {
        for (int i = 0; i < frames * 2; ++i) {
          const int v = buf[i];
          gAudioSumSq += static_cast<double>(v) * v;
          if (std::abs(v) > gAudioPeak) gAudioPeak = std::abs(v);
        }
        gAudioSamples += frames * 2;
        if ((gPumpFrames % 60) == 0 && gAudioSamples > 0) {
          const double rms =
              std::sqrt(gAudioSumSq / static_cast<double>(gAudioSamples));
          char line[224];
          std::snprintf(
              line, sizeof(line),
              "render rms=%.0f peak=%d sound=%d music=%d pending=%d "
              "gate=%d fluff=%d wedge=%d",
              rms, gAudioPeak,
              gWorldPtr && gWorldPtr->soundOn ? 1 : 0,
              gWorldPtr ? static_cast<int>(gWorldPtr->lastMusic) : -99,
              gWorldPtr ? static_cast<int>(gWorldPtr->musicNumber) : -99,
              gWorldPtr ? static_cast<int>(gWorldPtr->segasonyFlg) : -1,
              gWorldPtr ? static_cast<int>(gWorldPtr->fluffFlag) : -1,
              gPlayer.WedgeRecoveries());
          AudioLog(line);
          gAudioSumSq = 0;
          gAudioSamples = 0;
          gAudioPeak = 0;
        }
      }
      if (gAudioStream) {
        // Stall watchdog: a device that stops consuming (lost
        // or paused device) never fails a Put — the queue just
        // stops draining and sound stays out. Sample the queue
        // once a second; a queue stuck above half a second gets
        // cleared and resumed, and a second stuck sample
        // rebuilds the stream outright.
        int& lastQueued = gWdLastQueued;
        int& stuckSamples = gWdStuck;
        if ((gPumpFrames % 60) == 0) {
          if (SDL_GetAudioStreamDevice(gAudioStream) == 0) {
            ReopenAudioStream();
          } else if (SDL_AudioStreamDevicePaused(gAudioStream)) {
            SDL_ResumeAudioStreamDevice(gAudioStream);
          }
          const int queued = SDL_GetAudioStreamQueued(gAudioStream);
          const int halfSecond =
              openstallone::audio::YM2612::kNativeRate * 2;
          if (queued > halfSecond && lastQueued >= 0 &&
              queued >= lastQueued) {
            // stuckSamples survives the clear below: after a
            // clear the queue regrows from zero, so keying the
            // rebuild off a fresh stuck count would never
            // reach it. lastQueued stays at the threshold so
            // regrowth past half a second counts as stuck
            // again.
            if (++stuckSamples >= 2) {
              ReopenAudioStream();  // resets watchdog state
            } else {
              AudioLog("watchdog: queue stuck, clearing");
            SDL_ClearAudioStream(gAudioStream);
              SDL_ResumeAudioStreamDevice(gAudioStream);
              lastQueued = halfSecond;
            }
          } else if (queued <= halfSecond && stuckSamples == 0) {
            lastQueued = queued;
          } else if (queued <= halfSecond) {
            // Draining again after a clear: the device
            // recovered, stand down. Only a queue back
            // near the target counts as recovered, so a
            // partially-stalled device still rebuilds.
            if (queued < 6400) stuckSamples = 0;
            lastQueued = queued;
          }
        }
      }
#ifdef OPENSTALLONE_HAVE_OPENAL
      if (gAudioBackend == AudioBackend::OpenAl &&
          (gPumpFrames % 60) == 0)
        gOpenAl.Housekeep();
#endif
      // Options page sound toggle: render-and-discard keeps
      // the GEMS driver's state advancing exactly as when on.
      const bool soundOn = !gWorldPtr || gWorldPtr->soundOn;
      gRenderedFrames += frames;
      bool fed = false;
      if (soundOn && gAudioBackend == AudioBackend::Sdl &&
          gAudioStream &&
          SDL_GetAudioStreamQueued(gAudioStream) <
              openstallone::audio::YM2612::kNativeRate * 4) {
        gQueuedFrames += frames;
        if (!SDL_PutAudioStreamData(gAudioStream, buf.data(),
                                    frames * 2 * sizeof(int16_t))) {
          // The device stream died (device change, driver
          // reset): rebuild it so sound recovers instead of
          // staying silent for the rest of the session.
          // Throttled: a persistently failing Put must not
          // reopen (and log) every frame.
          static uint64_t lastReopenFrame = 0;
          if (gPumpFrames - lastReopenFrame >= 60) {
            lastReopenFrame = gPumpFrames;
            ReopenAudioStream();
          }
        }
        fed = true;
      }
#ifdef OPENSTALLONE_HAVE_OPENAL
      else if (soundOn && gAudioBackend == AudioBackend::OpenAl &&
               gOpenAl.Ok() &&
               gOpenAl.QueuedFrames() <
                   openstallone::audio::YM2612::kNativeRate * 4) {
        if (gOpenAl.Feed(buf.data(), frames))
          gQueuedFrames += frames;
        fed = true;
      }
#endif
      if (!fed) gDiscardedFrames += frames;
      if (gAudioLog && (gPumpFrames % 60) == 0) {
        char line[224];
        if (gAudioBackend == AudioBackend::OpenAl) {
          std::snprintf(line, sizeof(line),
                        "state backend=openal queued=%d playing=%d "
                        "rendered=%lld queuedframes=%lld discarded=%lld",
                        AudioQueuedFrames(),
#ifdef OPENSTALLONE_HAVE_OPENAL
                        gOpenAl.Playing() ? 1 : 0,
#else
                        0,
#endif
                        static_cast<long long>(gRenderedFrames),
                        static_cast<long long>(gQueuedFrames),
                        static_cast<long long>(gDiscardedFrames));
        } else {
          std::snprintf(line, sizeof(line),
                        "state queued=%d device=%u paused=%d "
                        "rendered=%lld queuedframes=%lld discarded=%lld",
                        gAudioStream
                            ? SDL_GetAudioStreamQueued(gAudioStream)
                            : -1,
                        gAudioStream
                            ? static_cast<unsigned>(
                                  SDL_GetAudioStreamDevice(gAudioStream))
                            : 0u,
                        (gAudioStream &&
                         SDL_AudioStreamDevicePaused(gAudioStream))
                            ? 1
                            : 0,
                        static_cast<long long>(gRenderedFrames),
                        static_cast<long long>(gQueuedFrames),
                        static_cast<long long>(gDiscardedFrames));
        }
        AudioLog(line);
        gRenderedFrames = 0;
        gQueuedFrames = 0;
        gDiscardedFrames = 0;
      }
    }
  }
  ++gPumpFrames;
  if (gHeadless) return;
#ifdef __vita__
  const uint64_t waitStart = SDL_GetTicksNS();
  gPerf.audioNs += waitStart - audioStart;
  // With vsync on, SDL_RenderPresent already waited for the
  // vblank (59.94 Hz). The deadline sleep below would then
  // stack on top of it: it releases just after a vblank and
  // the next present waits a whole extra one, halving the
  // frame rate. So the Vita paces on vsync alone, and only
  // falls back to the deadline when vsync is unavailable.
  static int vsyncOn = -1;
  if (vsyncOn < 0) {
    int v = 0;
    vsyncOn = (gSdlRenderer && SDL_GetRenderVSync(gSdlRenderer, &v) && v != 0)
                  ? 1 : 0;
  }
  if (vsyncOn == 1) {
    const uint64_t end = SDL_GetTicksNS();
    const uint64_t total = end - pumpStart;
    gPerf.totalNs += total;
    if (total > gPerf.maxTotalNs) gPerf.maxTotalNs = total;
    ++gPerf.frames;
    gPerf.lastEndNs = end;
    if (end - gPerf.windowStartNs >= 1000000000ull) {
      const double n = static_cast<double>(gPerf.frames ? gPerf.frames : 1);
      const double secs = (end - gPerf.windowStartNs) / 1e9;
      // Audio worker (core 1): busy time per 1/60 s of audio
      // rendered and share of the core, since the last line.
      const bool awActive = AudioWorkerActive();
      const uint64_t awBusy = gAudioWorker.busyNs.exchange(0);
      const uint64_t awFrames = gAudioWorker.frames.exchange(0);
      const int awMinQ = gAudioWorker.minQueued.exchange(1 << 30);
      const int awUnder = gAudioWorker.underruns.exchange(0);
      const int awPutFail = gAudioWorker.putFailures.exchange(0);
      const int awRingFull = gAudioWorker.ringFull.exchange(0);
      const int awCore = awActive ? gAudioWorker.cpu.load() : -1;
      const double awMsPer60th =
          awFrames ? (awBusy / 1e6) / (awFrames / (53267.0 / 60.0)) : 0.0;
      const double awLoad = awBusy / 1e7 / secs;  // percent of one core
      char line[480];
      std::snprintf(line, sizeof(line),
                    "t=%llus fps=%.1f ms/frame: game=%.2f vblank=%.2f "
                    "blast16=%.2f upload+present=%.2f audio=%.2f "
                    "pump=%.2f max=%.2f | audio queued min=%d underruns=%d "
                    "| audthread core=%d ms/60th=%.2f load=%.0f%% "
                    "rendered=%llu putfail=%d ringfull=%d "
                    "fluff=%d lev=%d wide=%d",
                    static_cast<unsigned long long>(end / 1000000000ull),
                    gPerf.frames / secs, gPerf.gameNs / n / 1e6,
                    gPerf.vblankNs / n / 1e6, gPerf.renderNs / n / 1e6,
                    gPerf.presentNs / n / 1e6, gPerf.audioNs / n / 1e6,
                    gPerf.totalNs / n / 1e6, gPerf.maxTotalNs / 1e6,
                    awActive ? (awMinQ == (1 << 30) ? -1 : awMinQ)
                             : (gPerf.minQueued == (1 << 30) ? -1
                                                             : gPerf.minQueued),
                    awActive ? awUnder : gPerf.underruns,
                    awCore, awMsPer60th, awLoad,
                    static_cast<unsigned long long>(awFrames), awPutFail,
                    awRingFull,
                    gWorldPtr ? static_cast<int>(gWorldPtr->fluffFlag) : -1,
                    gWorldPtr ? static_cast<int>(gWorldPtr->levnum) : -1,
                    gFx.DisplayWidth() > 256 ? 1 : 0);
      VitaPerfLog(line);
      const uint64_t keepLast = gPerf.lastEndNs;
      gPerf = PerfAcc{};
      gPerf.lastEndNs = keepLast;
      gPerf.windowStartNs = end;
    }
    return;
  }
#endif
  // Pace to ~60 Hz (the game's own waits call this too; a
  // simple deadline keeps the whole shell on one clock).
  const uint64_t now = SDL_GetTicksNS();
  const uint64_t frameNs = 16688155ull;  // NTSC 59.9227 Hz
  if (gLastTickNs != 0 && now - gLastTickNs < frameNs) {
    SDL_DelayNS(frameNs - (now - gLastTickNs));
  }
  gLastTickNs = SDL_GetTicksNS();
}

// Run one TileDma list into the renderer.
void FlushDma(std::vector<TileDma>& list) {
  for (const TileDma& d : list) {
    if (d.bytes == 0) continue;
    gFx.LoadTiles(static_cast<uint32_t>(d.dstTile), RomPtr(d.srcRom),
                  d.bytes);
  }
  list.clear();
}

// Editor override pack (levelNN.oslevel, written by
// OSE): when present beside the working
// directory, its art replaces the ROM's for that level.
// Spawn/collision tables still come from the ROM.
bool LoadLevelPack(int level) {
  char path[32];
  std::snprintf(path, sizeof(path), "level%02d.oslevel", level);
  FILE* f = std::fopen(path, "rb");
  if (!f) return false;
  std::vector<uint8_t> all;
  uint8_t buf[8192];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
    all.insert(all.end(), buf, buf + n);
  std::fclose(f);
  LevelCache tmp;
  if (all.size() < 4 + 4 * 10 + 128 || std::memcmp(all.data(), "OSLV", 4))
    return false;
  auto u32 = [&](size_t off) {
    return static_cast<uint32_t>(all[off]) |
           (static_cast<uint32_t>(all[off + 1]) << 8) |
           (static_cast<uint32_t>(all[off + 2]) << 16) |
           (static_cast<uint32_t>(all[off + 3]) << 24);
  };
  if (static_cast<int>(u32(8)) != level) return false;
  std::vector<uint8_t>* blobs[6] = {&tmp.patA, &tmp.blkA,
                                    &tmp.mapA, &tmp.patB,
                                    &tmp.blkB, &tmp.mapB};
  size_t off = 4 + 4 * 10;
  for (int i = 0; i < 6; ++i) {
    const uint32_t sz = u32(20 + 4 * i);
    if (off + sz > all.size()) return false;
    blobs[i]->assign(all.begin() + off, all.begin() + off + sz);
    off += sz;
  }
  if (off + 128 > all.size()) return false;
  std::memcpy(tmp.paletteBytes.data(), all.data() + off, 128);
  for (int i = 0; i < 64; ++i)
    tmp.palettes[i] = Swap16(&tmp.paletteBytes[2 * i]);
  off += 128;
  if (u32(4) >= 2 && off + 4 <= all.size()) {
    const uint32_t count = u32(off);
    off += 4;
    if (off + static_cast<size_t>(count) * 22 + 4 > all.size()) return false;
    // Stored terminators (pal == -1) are dropped: the walk
    // stops at the first one, stranding any spawn saved
    // after it. The final terminator is appended below.
    std::vector<char> keep(count, 1);
    for (uint32_t i = 0; i < count; ++i) {
      os::TriggerDef def;
      const uint8_t* b = &all[off + i * 8];
      def.pal = static_cast<int8_t>(b[0]);
      def.typ = b[1];
      def.x = static_cast<int16_t>(Swap16(b + 2));
      def.y = static_cast<int16_t>(Swap16(b + 4));
      def.nrg = b[6];
      def.varia = b[7];
      if (def.pal == -1) { keep[i] = 0; continue; }
      tmp.spawn.defs.push_back(def);
    }
    off += count * 8;
    for (uint32_t i = 0; i < count; ++i) {
      if (!keep[i]) continue;
      os::TriggerDat dat;
      const uint8_t* b = &all[off + i * 14];
      dat.st = Swap16(b); dat.st1 = Swap16(b + 2);
      dat.st2 = Swap16(b + 4); dat.ram = Swap16(b + 6);
      dat.tmp1 = b[8]; dat.tmp1a = b[9]; dat.tmp2 = b[10];
      dat.tmp2a = b[11]; dat.tmp3 = b[12]; dat.tmp3a = b[13];
      tmp.spawn.dats.push_back(dat);
    }
    // The walk ends on the pal/typ == -1 terminator.
    tmp.spawn.defs.push_back(os::TriggerDef{-1, 0xff, 0, 0, 0, 0});
    tmp.spawn.dats.push_back(os::TriggerDat{});
    off += count * 14;
    const uint32_t detSize = u32(off);
    off += 4;
    if (off + detSize > all.size()) return false;
    tmp.spawn.detectTab.assign(all.begin() + off,
                                  all.begin() + off + detSize);
    off += detSize;
  }
  tmp.packDims = true;
  tmp.packWide = static_cast<int>(u32(12));
  tmp.packDeep = static_cast<int>(u32(16));
  if (tmp.packWide <= 0 || tmp.packWide > 1024 ||
      tmp.packDeep <= 0 || tmp.packDeep > 1024 || tmp.mapA.empty())
    return false;
  if (u32(4) >= 3 && off + 4 + 12 + 2 <= all.size()) {
    auto i16 = [&](size_t o) {
      return static_cast<int16_t>(static_cast<uint16_t>(
          all[o] | (all[o + 1] << 8)));
    };
    tmp.packHasStart = u32(off) != 0;
    off += 4;
    for (int i = 0; i < 6; ++i) tmp.packStart[i] = i16(off + 2 * i);
    off += 12;
    tmp.packMusic = i16(off);
  }
  gLevel = tmp;  // commit only on full success
  std::printf("OpenStallone: level %d art override from %s\n", level,
              path);
  return true;
}

// Load (once) and cache a level's assets.
LevelCache& LoadLevel(int level) {
  if (gLevel.loaded && gLevelNum == level) return gLevel;
  gLevel = LevelCache{};
  gLevelNum = level;
  const bool packLoaded = LoadLevelPack(level);
  const os::LevelVectors v = os::ReadLevelVectors(gRom, level);
  auto unpack = [](uint32_t addr) {
    std::vector<uint8_t> out;
    if (addr >= gRom.Data().size()) return out;
    // Packed size = distance to the next asset is unknown;
    // SWD self-terminates, so feed it the ROM tail.
    out.resize(0x40000);
    const int n = os::DecompressSwd(
        RomPtr(addr), gRom.Data().size() - addr, out.data(), out.size());
    out.resize(n > 0 ? static_cast<size_t>(n) : 0);
    return out;
  };
  if (!packLoaded) {
    gLevel.patA = unpack(v.patternsA);
    gLevel.blkA = unpack(v.blocksA);
    gLevel.mapA = unpack(v.mapA);
    gLevel.patB = unpack(v.patternsB);
    gLevel.blkB = unpack(v.blocksB);
    gLevel.mapB = unpack(v.mapB);
    // Palettes: pal_v[level] -> 4 banks of CRAM words.
    const uint32_t palAddr = gRom.Read32(kAddrPalVector + 4 * level);
    for (int i = 0; i < 64; ++i)
      gLevel.palettes[i] = gRom.Read16(palAddr + 2 * i);
    if (palAddr + 128 <= gRom.Data().size())
      std::memcpy(gLevel.paletteBytes.data(), RomPtr(palAddr), 128);
  }
  // map_buff is 39,424 cleared bytes in the original; pad so
  // edge/detect reads past the map return 0.
  if (gLevel.mapA.size() < 39424)
    gLevel.mapA.resize(39424, 0);
  else if (packLoaded)
    gLevel.mapA.resize(gLevel.mapA.size() + 39424, 0);
  // Spawn/collision tables (detect size from the block sets).
  size_t maxOff = 0;
  for (size_t i = 0; i + 1 < gLevel.mapA.size(); i += 2)
    maxOff = std::max(maxOff, static_cast<size_t>(Swap16(&gLevel.mapA[i])));
  for (size_t i = 0; i + 1 < gLevel.mapB.size(); i += 2)
    maxOff = std::max(maxOff, static_cast<size_t>(Swap16(&gLevel.mapB[i])));
  if (gLevel.spawn.defs.empty())
    gLevel.spawn = os::LoadSpawnTables(gRom, level, (maxOff >> 3) + 64);
  else if (gLevel.spawn.detectTab.size() < (maxOff >> 3) + 64)
    gLevel.spawn.detectTab.resize((maxOff >> 3) + 64, 0);
  gLevel.loaded = true;
  return gLevel;
}

}  // namespace

// ==================================================================
// Engine-service hooks (definitions for the game's declared
// hooks). All in namespace openstallone, matching enemies.h.
// ==================================================================
namespace openstallone {

// ---- audio: the GEMS player (Z80 + YM2612 + PSG emulation
// running the driver taken from the ROM; see audio/) ----
void PlaySfx(int id) {
  char line[48];
  std::snprintf(line, sizeof(line), "sfx start %d", id);
  AudioLog(line);
#ifdef __vita__
  if (AudioWorkerActive()) {
    QueueSoundCmd(SoundOp::StartSong, id);
    return;
  }
#endif
  gPlayer.StartSong(id);
}
void PlayMusic(int id) {
  char line[64];
  std::snprintf(line, sizeof(line), "music start %d", id);
  AudioLog(line);
#ifdef __vita__
  if (AudioWorkerActive()) {
    QueueSoundCmd(SoundOp::StartMusic, id);
    return;
  }
#endif
  gPlayer.StartMusic(id);
}
void StopSfx(int id) {
  char line[48];
  std::snprintf(line, sizeof(line), "sfx stop %d", id);
  AudioLog(line);
#ifdef __vita__
  if (AudioWorkerActive()) {
    QueueSoundCmd(SoundOp::StopSong, id);
    return;
  }
#endif
  gPlayer.StopSong(id);
}
void StopMusic(int id) {
  char line[64];
  std::snprintf(line, sizeof(line), "music stop %d", id);
  AudioLog(line);
#ifdef __vita__
  if (AudioWorkerActive()) {
    QueueSoundCmd(SoundOp::StopSong, id);
    return;
  }
#endif
  gPlayer.StopSong(id);
}
void GemsStopAll(EnemyWorld& w) {
  AudioLog("music stop all");
  // Stop-all means nothing is playing any more, so the
  // dispatcher's last_music must not keep claiming the
  // stopped song is current — otherwise a pending request
  // for the same song (fluff 1 re-requesting fluff_m after
  // its stop-all) compares equal and never restarts.
  w.lastMusic = -1;
#ifdef __vita__
  if (AudioWorkerActive()) {
    QueueSoundCmd(SoundOp::StopAll, 0);
    return;
  }
#endif
  gPlayer.StopAll();
}
void GemsPauseAll(EnemyWorld&) {
  AudioLog("music pause all");
#ifdef __vita__
  if (AudioWorkerActive()) {
    QueueSoundCmd(SoundOp::PauseAll, 0);
    return;
  }
#endif
  gPlayer.PauseAll();
}
void GemsResumeAll(EnemyWorld&) {
  AudioLog("music resume all");
#ifdef __vita__
  if (AudioWorkerActive()) {
    QueueSoundCmd(SoundOp::ResumeAll, 0);
    return;
  }
#endif
  gPlayer.ResumeAll();
}

// ---- fades ----
// fade_routs (MAIN.S:2139): step the armed fade once per
// vblank (rate-limited by the fade_dex mask), writing the
// faded colours toward pal1 — the shell keeps the faded
// result for Present() in the world's own fields; the
// stepping + finish bookkeeping lives here, the colour math
// in Present() (it owns the CRAM upload).
void FadeRouts(EnemyWorld& w) {
  static bool fadeWasArmed = false;
  w.fadeCnt = static_cast<int16_t>((w.fadeCnt + 1) & 0xFF);
  if ((w.fadeCnt & w.fadeDex) != 0) return;
  if (!w.blackinFlg && !w.blackoutFlg && !w.whiteinFlg && !w.whiteoutFlg) {
    fadeWasArmed = false;
    return;
  }
  // fade_routs writes the scaled fade_palette into pal1 (the
  // live CRAM buffer) on every call while a fade is armed --
  // 32 words while frame_flg is set, else 64 (MAIN.S:2156) --
  // including the completing call. pal1 is separate from
  // game_palette (the fade source setup_palette reloads), so
  // a resurrect setup never flashes the full palette before
  // the fade-in's first write, and banks the fader does not
  // touch keep their previous contents (the fluff frame
  // machine relies on this for its crossfades).
  auto writePal1 = [&]() {
    if (w.fadePalette == nullptr) return;
    const uint16_t* src = w.fadePalette;
    const int count = w.frameFlg != 0 ? 32 : 64;
    for (int i = 0; i < count; ++i) {
      const uint16_t c = src[i];
      int n0 = (c & 0xF) - w.pfader;
      int n1 = ((c >> 4) & 0xF) - w.pfader;
      int n2 = ((c >> 8) & 0xF) - w.pfader;
      n0 = std::clamp(n0, 0, 0xE);
      n1 = std::clamp(n1, 0, 0xE);
      n2 = std::clamp(n2, 0, 0xE);
      w.pal1[i] =
          static_cast<uint16_t>(n0 | (n1 << 4) | (n2 << 8));
    }
  };
  if (w.pfader == w.pfaderD) {
    w.fadedFlg = 0xFF;
    w.whiteinFlg = 0;
    w.blackinFlg = 0;
    w.whiteoutFlg = 0;
    w.blackoutFlg = 0;
    writePal1();
    return;
  }
  // Direction follows fade_routs' priority chain (MAIN.S:2113):
  // blackin steps down, then blackout up, whitein up, whiteout
  // down — NOT a flag OR: when a fade-out is armed while a
  // fade-in is still flagged (death during the start fade-in),
  // the chain still steps toward the CURRENT pfader_d.
  if (w.blackinFlg)
    w.pfader = static_cast<int16_t>(w.pfader - 2);
  else if (w.blackoutFlg || w.whiteinFlg)
    w.pfader = static_cast<int16_t>(w.pfader + 2);
  else if (w.whiteoutFlg)
    w.pfader = static_cast<int16_t>(w.pfader - 2);
  writePal1();
}

// ---- pads & timing ----
uint8_t PadReadRaw(EnemyWorld&, int port) {
  PollInput();
  return gPadBits[port & 1];
}
void WaitFrame(EnemyWorld& w) { PumpFrame(); }
bool FrameDelay(EnemyWorld& w, int frames) {
  // frame_delay (MAIN.S): dbra runs frames+1 waits and
  // exits the frame Start is pressed. Tests joy1, which
  // vblank does not refresh from the live pad in demo mode.
  for (int i = 0; i <= frames; ++i) {
    PumpFrame();
    if ((w.joy1 & 0x80) != 0) return true;
  }
  return false;
}
void FrameDelay2(EnemyWorld&, int frames) {
  for (int i = 0; i <= frames; ++i) PumpFrame();  // dbra
}

// (The front-end screen hooks — FluffScreen / ContinueScreen
// / CreditsScreen — are implemented by game/fluff.cpp itself.)

// ---- triggers ----
void TrigAll(EnemyWorld& w) {
  // trig_all: ot_cnt = $FF around a lock-bypassing walk.
  const uint8_t savedOtCnt = w.otCnt;
  w.otCnt = 0xFF;
  GTrigArea(w);
  Tobs2(w);
  w.otCnt = savedOtCnt;
}

// ---- level data & uploads ----
void LoadLevelTables(EnemyWorld& w) {
  LevelCache& lv = LoadLevel(w.levnum);
  w.mapBuff = lv.mapA.data();
  w.blockBuffA = lv.blkA.data();
  const LevelDims dims = ReadLevelDims(gRom, w.levnum);
  w.mapWideBytes = dims.mapRowBytes;
  if (lv.packDims && (lv.packWide * 2 != w.mapWideBytes ||
                      lv.packDeep * 2 != w.mapDeep)) {
    // Editor-resized map: dims and scroll limits follow the
    // pack (limit formulas from CLIFHANG.S rlim/blim macros).
    w.mapWideBytes = static_cast<int16_t>(lv.packWide * 2);
    w.mapDeep = static_cast<int16_t>(lv.packDeep * 2);
    w.lftLim = 0;
    w.topLim = 0;
    w.rteLim = static_cast<int16_t>(
        std::max(0, ((lv.packWide * 2 + 4 - 40) * 8) - 16));
    w.botLim = static_cast<int16_t>(
        std::max(0, ((lv.packDeep * 2 - 28) * 8) + 4));
  }
  w.detectTab = lv.spawn.detectTab.data();
  w.trigList = lv.spawn.defs.data();
  w.trigDat = lv.spawn.dats.data();
  // The boss face panel blocks (data audit wiring note).
  w.faceBlockA = kNface;
  w.faceBlockB = kNnface;
  w.faceBlockWipe = kWface;
}
const uint16_t* LevelPaletteData(EnemyWorld& w) {
  return LoadLevel(w.levnum).palettes.data();
}
bool PackStartOverride(int level, int16_t out[6]) {
  LevelCache& lv = LoadLevel(level);
  if (!lv.packHasStart) return false;
  for (int i = 0; i < 6; ++i) out[i] = lv.packStart[i];
  return true;
}
int PackMusicOverride(int level) { return LoadLevel(level).packMusic; }
const uint16_t* PanelLayout(EnemyWorld&) { return kPanel; }
void UploadPanelTiles(EnemyWorld&) {
  // dnld_bits (MAIN.S:709): a RAW word copy of pan_chr
  // (panel2.seg is stored uncompressed) — 128 tiles, 4096
  // bytes — to pan_cbase (tile pan_off 0x780). An earlier
  // version SWD-decompressed it; the decompressor rightly
  // failed on raw data and the panel never appeared (P-12).
  const std::span<const uint8_t> rom = gRom.Data();
  if (kAddrPanChr + 4096 <= rom.size())
    gFx.LoadTiles(0x780, rom.data() + kAddrPanChr, 4096);
}
void SetCharsetA(EnemyWorld& w) {
  LevelCache& lv = LoadLevel(w.levnum);
  gFx.LoadTiles(0, lv.patA.data(), lv.patA.size());
}
void SetCharsetB(EnemyWorld& w) {
  LevelCache& lv = LoadLevel(w.levnum);
  const uint32_t base =
      static_cast<uint32_t>(lv.patA.size() / 32);
  gFx.LoadTiles(base, lv.patB.data(), lv.patB.size());
}
void SetScrlA(EnemyWorld& w) {
  // set_scrl_a (MAIN.S:1189): the level's blocks and map are
  // already decompressed into the world buffers (LoadLevelTables,
  // via SetTab2), and the original finishes with a tail jump
  // into unzip_scrl_a — the full streamed redraw that fills
  // plane A at the torus addresses the scroll registers expect.
  // There is no origin build on hardware; building one here put
  // the whole playfield one camera offset out of step with the
  // sprites, so characters stood in front of a wrapped wall
  // band instead of on the ground (P-15).
  // Cells the stream does not cover used to keep the previous
  // level's names. On a 400px view those cells are on screen.
  const uint8_t emptyTile[32] = {};
  gFx.LoadTiles(2047, emptyTile, 32);
  gFx.FillPlane(Plane::A, kEmptyName);
  UnzipScrlA(w);
}
void SetScrlB(EnemyWorld& w) {
  LevelCache& lv = LoadLevel(w.levnum);
  const LevelArt art{lv.patB, lv.blkB, lv.mapB, lv.paletteBytes};
  const int base = static_cast<int>(lv.patA.size() / 32);
  const uint8_t emptyTile[32] = {};
  gFx.LoadTiles(2047, emptyTile, 32);
  gFx.FillPlane(Plane::B, kEmptyName);
  BuildPlane(gFx, Plane::B, art, 32, base);
}
void UploadAvalancheBg(EnemyWorld& w) {
  // set_avalanche (MAIN.S:1412): blit char12ba to the
  // scroll-B charset base, then prnt_scrl_b with the
  // avalanche blocks/map — plane B becomes the snow wall.
  // The old no-op left the level background showing
  // through where the avalanche should be.
  LevelCache& lv = LoadLevel(w.levnum);
  const std::span<const uint8_t> rom = gRom.Data();
  const int base = static_cast<int>(lv.patA.size() / 32);
  const LevelArt art{rom.subspan(0x45282, 0x2000),  // blit_vr length is words
                     rom.subspan(0xc1c58, 0x260),
                     rom.subspan(0xc1eb8, 0x400), lv.paletteBytes};
  gFx.FillPlane(Plane::B, kEmptyName);
  BuildPlane(gFx, Plane::B, art, 32, base);
}
void UploadAnimTile(EnemyWorld&, int, int) {
  // anim_chars is a dead feature in the shipped game
  // (char_an_num is never set nonzero — BUGS.md O-54).
}
void DnldDynaLevel(EnemyWorld& w) {
  LevelCache& lv = LoadLevel(w.levnum);
  lv.dynSets.clear();
  lv.dynTilesStore.clear();
  lv.dynDatStore.clear();
  lv.dynPalStore.clear();
  const uint32_t sprVec = gRom.Read32(kAddrSprVector + 4 * w.levnum);
  const uint32_t datVec = gRom.Read32(kAddrDatVector + 4 * w.levnum);
  const uint32_t palVec = gRom.Read32(kAddrPalOffVector + 4 * w.levnum);
  // Each vector entry is itself a table of per-set pointers,
  // terminated by a zero longword.
  std::vector<uint32_t> sprPtrs, datPtrs, palPtrs;
  for (int i = 0; i < 16; ++i) {
    const uint32_t p = gRom.Read32(sprVec + 4 * i);
    if (p == 0 || p >= gRom.Data().size()) break;
    sprPtrs.push_back(p);
  }
  for (size_t i = 0; i < sprPtrs.size(); ++i) {
    datPtrs.push_back(gRom.Read32(datVec + 4 * i));
    palPtrs.push_back(gRom.Read32(palVec + 4 * i));
  }
  std::vector<size_t> tileOff, datOff, palOff;
  for (size_t s = 0; s < sprPtrs.size(); ++s) {
    tileOff.push_back(lv.dynTilesStore.size());
    const std::vector<uint8_t> tiles = RomUnpack(sprPtrs[s]);
    lv.dynTilesStore.insert(lv.dynTilesStore.end(), tiles.begin(),
                            tiles.end());
    datOff.push_back(lv.dynDatStore.size());
    // dat table: 4-byte records until a negative word.
    for (int r = 0; r < 64; ++r) {
      const uint32_t a = datPtrs[s] + 4 * r;
      if (a + 4 > gRom.Data().size()) break;
      if (static_cast<int16_t>(gRom.Read16(a)) < 0) break;
      for (int b = 0; b < 4; ++b) lv.dynDatStore.push_back(gRom.Data()[a + b]);
    }
    palOff.push_back(lv.dynPalStore.size());
    for (int r = 0; r < 64; ++r) {
      const int16_t v = static_cast<int16_t>(gRom.Read16(palPtrs[s] + 2 * r));
      lv.dynPalStore.push_back(v);
      if (v < 0) break;
    }
  }
  for (size_t s = 0; s < sprPtrs.size(); ++s) {
    const size_t tEnd = (s + 1 < sprPtrs.size()) ? tileOff[s + 1]
                                                 : lv.dynTilesStore.size();
    const size_t dEnd = (s + 1 < sprPtrs.size()) ? datOff[s + 1]
                                                 : lv.dynDatStore.size();
    const size_t pEnd = (s + 1 < sprPtrs.size()) ? palOff[s + 1]
                                                 : lv.dynPalStore.size();
    lv.dynSets.push_back(DynSpriteSet{
        std::span<const uint8_t>(lv.dynTilesStore.data() + tileOff[s],
                                 tEnd - tileOff[s]),
        std::span<const uint8_t>(lv.dynDatStore.data() + datOff[s],
                                 dEnd - datOff[s]),
        std::span<const int16_t>(lv.dynPalStore.data() + palOff[s],
                                 pEnd - palOff[s])});
  }
  DnldDyna(w, lv.dynSets);
}
void A2F(EnemyWorld&) {}  // sound-test/debug font path only
void BlitScrollPlanes(EnemyWorld&) {
  // Scroll registers are applied in Present() from the
  // world's pix fields.
}
void DmaPlr(EnemyWorld& w) {
  FlushDma(gDmaPlr);
  w.animPlrFlag = 0;  // dma_plr clears anim_plr_flag (MAIN.S)
}
void DmaNme(EnemyWorld&) {
  for (int id = 0; id < 5; ++id) {
    if (!gDmaNmeSlots[id]) continue;
    const TileDma& d = *gDmaNmeSlots[id];
    if (d.bytes != 0)
      gFx.LoadTiles(static_cast<uint32_t>(d.dstTile), RomPtr(d.srcRom),
                    d.bytes);
    gDmaNmeSlots[id].reset();
  }
}

// ---- frame.cpp hooks ----
void BlitEdge(EnemyWorld& w, const uint16_t* buf, bool lr, uint16_t addr1,
              uint16_t addr2) {
  // VRAM byte addresses in plane A's 0xC000 page (64-wide).
  auto cellOf = [](int addr) {
    const int cell = ((addr & 0xFFF) >> 1);
    return std::pair<int, int>(cell & 63, (cell >> 6) & 31);
  };
  const auto [x1, y1] = cellOf(addr1);
  const auto [x2, y2] = cellOf(addr2);
  if (lr) {
    // dml/dma_lft: two separate column transfers — words
    // 0..31 down addr1, words 32..63 down addr2 (the edge
    // buffers are column-major; see UnzipLrEdge).
    for (int r = 0; r < 32; ++r) {
      gFx.SetCell(Plane::A, x1, (y1 + r) & 31, buf[r]);
      gFx.SetCell(Plane::A, x2, (y1 + r) & 31, buf[32 + r]);
    }
  } else {
    // dma_top/dma_bot: two row transfers — words 0..43
    // along addr1, words 44..87 along addr2 (see
    // UnzipTbEdge; 62-word rows in wide mode).
    const int words = w.WideStream() ? 62 : 44;
    for (int c = 0; c < words; ++c) {
      gFx.SetCell(Plane::A, (x1 + c) & 63, y1, buf[c]);
      gFx.SetCell(Plane::A, (x1 + c) & 63, y2, buf[words + c]);
    }
  }
}
void PanelWrite(EnemyWorld& w, int cellOffset, uint16_t name) {
  // The panel lives on the window plane, 32 cells wide.
  // Wide mode centers it in the 50-cell window (Tyler,
  // 2026-12-04): +9 cells on each side.
  const int col = (cellOffset & 31) + (w.widescreenOpt ? 9 : 0);
  gFx.SetCell(Plane::Window, col, (cellOffset >> 5) & 31, name);
}
void UploadFaceTiles(EnemyWorld&, int srcOffset) {
  // dnld_face (GAME.S:4515): copy the boss's 12 face tiles
  // (384 bytes) from face_data + srcOffset to face_base in
  // the panel tile area — tile pan_off + 0x5d, where the
  // nnface inset names (0x5d..0x68) point. face_data is
  // 2,336 bytes of raw patterns: one tile, then six faces
  // of 12 tiles each at 384-byte spacing.
  const std::span<const uint8_t> rom = gRom.Data();
  if (srcOffset < 0) return;
  const uint32_t src = kAddrFaceData + static_cast<uint32_t>(srcOffset);
  if (src + 384 <= rom.size())
    gFx.LoadTiles(0x780 + 0x5d, rom.data() + src, 384);
}
void UploadDynTiles(EnemyWorld&, int firstTile, const uint8_t* data,
                    size_t bytes) {
  gFx.LoadTiles(static_cast<uint32_t>(firstTile), data, bytes);
}

// ---- sprite animation DMA programming ----
// nme_anim (GAME.S:4647): set the object's frame and program
// the vblank DMA of that frame's tiles from the type's ROM
// art blob into the object's VRAM slot (obram >> 5).
void NmeAnim(EnemyWorld& w, int i, int frame) {
  w.ob.frm[i] = static_cast<int16_t>(frame);
  int table = ::NmeFrmTableForSpriteSet(w.spriteSet);
  if (table < 0) table = ::NmeFrmTableFor(w.ob.types[i]);
  // nme_anim's tail (GAME.S): every call copies the frame's
  // handle pair into ob_xoff/ob_yoff, even for static objects.
  if (table >= 0 && table < 16 && frame >= 0 &&
      frame < static_cast<int>(os::kNmeHandles[table].size())) {
    w.ob.xoff[i] = static_cast<int8_t>(os::kNmeHandles[table][frame].xoff);
    w.ob.yoff[i] = static_cast<int8_t>(os::kNmeHandles[table][frame].yoff);
  }
  if ((w.ob.stat[i] & 0x0004) != 0) return;  // Static (stat_a bit 2)
  if (table < 0 || table >= 16) return;
  if (frame < 0 || frame >= static_cast<int>(kNmeFrmdat[table].size()))
    return;
  const FrmInfo info = kNmeFrmdat[table][frame];
  const int wc = info.dims >> 8, dc = info.dims & 0xFF;
  if (wc == 0 || dc == 0) return;
  const int id = w.ob.stat2[i] & 0xF;
  if (id < 8)
    gDmaNmeSlots[id] = TileDma{kFrmspr[table] + info.tileOff * 32,
                               w.ob.ram[i] >> 5,
                               static_cast<size_t>(wc * dc * 32)};
}
// plr_anim (GAME.S:4579): same for the player, from the
// player art blob + the cumulative plr_frm_offs table.
void PlrAnim(EnemyWorld& w, int frame) {
  const int i = w.plr;
  if (i < 0) return;
  w.ob.frm[i] = static_cast<int16_t>(frame);
  // plr_anim's tail (GAME.S): copy the frame's handle pair
  // into ob_xoff/ob_yoff.
  if (frame >= 0 && frame < static_cast<int>(std::size(os::kPlrHandles))) {
    w.ob.xoff[i] = static_cast<int8_t>(os::kPlrHandles[frame].xoff);
    w.ob.yoff[i] = static_cast<int8_t>(os::kPlrHandles[frame].yoff);
  }
  int wc = 0, dc = 0;
  if (!PlrFrmInfo(frame, wc, dc)) return;
  if (frame < 0 || frame >= 128) return;
  gDmaPlr.push_back(TileDma{kAddrPlrFrmspr + w.plrFrmOffs[frame] * 32,
                            w.pSprtArea,
                            static_cast<size_t>(wc * dc * 32)});
  w.animPlrFlag = 0xff;  // st.b anim_plr_flag (GAME.S plr_anim)
}
void SetKynettePalette(EnemyWorld& w) {
  // Spawn-time copy goes to game_palette (the fade
  // source), not live CRAM (TRIGGER.S:167-175).
  for (int i = 0; i < 16; ++i)
    w.gamePalette[48 + i] = gRom.Read16(kAddrKynPal + 2 * i);
}
void SetKynettePaletteLive(EnemyWorld& w) {
  for (int i = 0; i < 16; ++i)
    w.pal1[48 + i] = gRom.Read16(kAddrKynPal + 2 * i);
}
void SetChopPalette(EnemyWorld& w, bool flash) {
  const uint16_t* pal = flash ? kChopPalF : kChopPal;
  for (int i = 0; i < 16; ++i) w.pal1[16 + i] = pal[i];
}

// ---- fluff.cpp hooks: planes, uploads, data ----
void FluffWriteCell(EnemyWorld&, int plane, int cellOff, uint16_t name) {
  gFx.SetCell(plane == 0 ? Plane::A : Plane::B, cellOff & 63,
              (cellOff >> 6) & 31, name);
}
void ClrScrlA(EnemyWorld&) { gFx.FillPlane(Plane::A, 0); }
void ClrScrlB(EnemyWorld&) { gFx.FillPlane(Plane::B, 0); }
void WipeSprts(EnemyWorld& w) {
  // MAIN.S wipe_sprts zeroes the whole sprite attribute table.
  // Clearing only the renderer's transient list is not enough:
  // Present rebuilds it from w.sprtAttr/w.sprind every frame, so
  // the last game sprites came back on the front-end screens (P-23).
  w.sprind = 0;
  for (auto& sp : w.sprtAttr) sp = {};
  gFx.ClearSprites();
}
void WipeBot(EnemyWorld&) {
  for (int y = 16; y < 30; ++y)
    for (int x = 0; x < 64; ++x) gFx.SetCell(Plane::B, x, y, 0);
}
void WaitFade(EnemyWorld& w) {
  // The fade steps inside the vblank service, which
  // PumpFrame now runs once per frame; just pump until the
  // fader reports completion.
  while (w.fadedFlg == 0 && !gQuit) {
    PumpFrame();
  }
}
void CopyPal1ToPal3(EnemyWorld& w) {
  // frame_palette (FLUFF.S:766): pal1 words 0-31 (banks 0-1)
  // copied into words 32-63 (banks 2-3), so the old picture
  // stamped in cp3 keeps the faded colours while the new one
  // fades up in cp1.
  for (int i = 0; i < 32; ++i) w.pal1[32 + i] = w.pal1[i];
}
void FluffWritePalette(EnemyWorld& w, int firstColor,
                       const uint16_t* words, int count) {
  for (int i = 0; i < count && firstColor + i < 64; ++i)
    w.pal1[firstColor + i] = words[i];
}
void FluffUploadAsset(EnemyWorld& w, int assetId) {
  if (assetId == kFluffAssetFrameChr) {
    // The frame charset for this fluff number (FLUFF.S fluff1):
    // decompressswd on f_chr[n]'s packed blob, then dma_data to
    // VRAM 0 for frame_chrlen+1 words (dbra semantics).
    const std::vector<uint8_t> tiles =
        RomUnpack(static_cast<uint32_t>(w.frameChrSet));
    if (!tiles.empty()) {
      const size_t want =
          (static_cast<size_t>(w.frameChrlen) + 1) * 2;
      gFx.LoadTiles(0, tiles.data(),
                    tiles.size() < want ? tiles.size() : want);
    }
    return;
  }
  if (assetId < 0 || assetId > 5) return;
  const std::vector<uint8_t> tiles = RomUnpack(kFluffAssetAddr[assetId]);
  if (!tiles.empty())
    gFx.LoadTiles(static_cast<uint32_t>(kFluffAssetTile[assetId]),
                  tiles.data(), tiles.size());
}
const char* FluffText(EnemyWorld&, int textId) {
  if (textId < 0 || textId > 16) return "";
  std::string& s = gTextStore[textId];
  if (s.empty()) {
    const uint8_t* p = RomPtr(kFluffTextAddr[textId]);
    size_t n = 0;
    while (n < 200 && p[n] != 0) ++n;
    s.assign(reinterpret_cast<const char*>(p), n);
  }
  return s.c_str();
}
const char* CreditText(EnemyWorld&, int index) {
  if (index < 0) return nullptr;  // ROM null entry terminates
  const uint32_t addr = gRom.Read32(kAddrCreditVect + 4 * index);
  if (addr == 0 || addr >= gRom.Data().size()) return nullptr;
  const uint8_t* p = RomPtr(addr);
  size_t n = 0;
  while (n < 200 && p[n] != 0) ++n;
  if (n == 0) return nullptr;
  gCreditStore.assign(reinterpret_cast<const char*>(p), n);
  return gCreditStore.c_str();
}
const uint16_t* FluffBlockData(EnemyWorld&, int dataId) {
  if (dataId < 0 || dataId > 4) return nullptr;
  return RomWords(kFluffBlockAddr[dataId], 4096, gBlockStore);
}
const uint16_t* FluffPaletteData(EnemyWorld&, int palId) {
  if (palId < 0 || palId > 4) return nullptr;
  return RomWords(kFluffPalAddr[palId], 64, gPalStore);
}
const uint8_t* DemoStream(EnemyWorld&, int demoDex) {
  if (demoDex < 0 || demoDex > 15) return nullptr;
  const uint32_t addr = gRom.Read32(kAddrDemoVec + 4 * demoDex);
  if (addr == 0 || addr >= gRom.Data().size()) return nullptr;
  return RomPtr(addr);
}
uint16_t FluffFontTile(EnemyWorld&, int glyph, bool bottomHalf) {
  // font_c (FLUFF.S message_scroll): the top halves of the 45
  // glyphs sit at font_c+4, the bottom halves 45 words later
  // (font_c+4+$5A) — two rows, not interleaved pairs.
  if (glyph < 0 || glyph > 255) return 0;
  return gRom.Read16(kAddrFontC + 4 + 2 * glyph + (bottomHalf ? 90 : 0));
}
const uint16_t* FluffPictureData(EnemyWorld&, uint32_t romAddress) {
  if (romAddress == 0 || romAddress >= gRom.Data().size()) return nullptr;
  std::vector<uint16_t>& store = gPicStoreNext == 0 ? gPicStore : gTabStore;
  gPicStoreNext ^= 1;
  return RomWords(romAddress, 4096, store);
}
void FluffLoadTables(EnemyWorld& w, int fluffNumber) {
  if (fluffNumber < 0 || fluffNumber > 15) return;
  w.frameChrlen = gRom.Read16(kAddrFSl + 2 * fluffNumber);
  w.frameChrSet = static_cast<int>(gRom.Read32(kAddrFChr + 4 * fluffNumber));
  const uint32_t pic = gRom.Read32(kAddrFPnts + 4 * fluffNumber);
  w.framePnt = RomWords(pic, 4096, gTabStore);
  gPicStoreNext = 0;  // first picture record loads into gPicStore
  const uint32_t xy = kAddrFXy + 4 * fluffNumber;
  w.frameX = static_cast<int16_t>(gRom.Read16(xy));
  w.frameY = static_cast<int16_t>(gRom.Read16(xy + 2));
  const uint32_t txt = gRom.Read32(kAddrFTxt + 4 * fluffNumber);
  w.frameTxt = (txt < gRom.Data().size()) ? RomPtr(txt) : nullptr;
}

}  // namespace openstallone

// ==================================================================
// main
// ==================================================================
namespace {

bool WriteBmp(const char* path, const uint8_t* rgba, int width, int height) {
  FILE* f = std::fopen(path, "wb");
  if (f == nullptr) return false;
  const int rowBytes = width * 3;
  const int pad = (4 - (rowBytes % 4)) % 4;
  const uint32_t dataSize = static_cast<uint32_t>((rowBytes + pad) * height);
  const uint32_t fileSize = 54 + dataSize;
  uint8_t hdr[54] = {'B', 'M'};
  auto put32 = [&](int off, uint32_t v) {
    hdr[off] = v & 0xFF;
    hdr[off + 1] = (v >> 8) & 0xFF;
    hdr[off + 2] = (v >> 16) & 0xFF;
    hdr[off + 3] = (v >> 24) & 0xFF;
  };
  auto put16 = [&](int off, uint16_t v) {
    hdr[off] = v & 0xFF;
    hdr[off + 1] = (v >> 8) & 0xFF;
  };
  put32(2, fileSize);
  put32(10, 54);
  put32(14, 40);
  put32(18, static_cast<uint32_t>(width));
  put32(22, static_cast<uint32_t>(height));
  put16(26, 1);
  put16(28, 24);
  put32(34, dataSize);
  std::fwrite(hdr, 1, 54, f);
  std::vector<uint8_t> row(rowBytes);
  for (int y = height - 1; y >= 0; --y) {
    const uint8_t* src = rgba + static_cast<size_t>(y) * width * 4;
    for (int x = 0; x < width; ++x) {
      row[x * 3 + 0] = src[x * 4 + 2];
      row[x * 3 + 1] = src[x * 4 + 1];
      row[x * 3 + 2] = src[x * 4 + 0];
    }
    std::fwrite(row.data(), 1, rowBytes, f);
    for (int p = 0; p < pad; ++p) std::fputc(0, f);
  }
  std::fclose(f);
  return true;
}

// Load the GEMS driver + banks out of the ROM into the audio
// player (the BRIANS_INIT layout: header at 0xF0000, driver
// code right after it). If the header doesn't parse, the game
// still runs — the audio hooks just stay silent.
void InitAudio(openstallone::audio::YmCore ymCore) {
  gPlayer.SetYmCore(ymCore);
  if (gPlayer.Init(gRom.Data())) {
    std::printf("audio: GEMS driver loaded from ROM; playback live "
                "(YM core: %s)\n",
                ymCore == openstallone::audio::YmCore::Ymfm ? "ymfm"
                                                             : "cleanroom");
  } else {
    std::printf("audio: GEMS header at 0xF0000 did not parse; "
                "sound disabled\n");
  }
}

}  // namespace

int main(int argc, char** argv) {
#ifdef __vita__
  VitaBoostClocks();
  std::string romPath = "ux0:data/openstallone/Cliffhanger (USA).md";
#else
  std::string romPath = "Cliffhanger (USA).md";
#endif
  bool wide = false;
  int headlessFrames = 0;
  std::string dumpPath;
  openstallone::audio::YmCore ymCore = openstallone::audio::YmCore::Ymfm;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--wide") {
      wide = true;
    } else if (a.rfind("--ym-core=", 0) == 0 || a == "--ym-core") {
      const std::string v =
          a == "--ym-core" ? (i + 1 < argc ? argv[++i] : "") : a.substr(10);
      if (v == "cleanroom" || v == "clean-room")
        ymCore = openstallone::audio::YmCore::CleanRoom;
      else if (v == "ymfm")
        ymCore = openstallone::audio::YmCore::Ymfm;
      else
        std::fprintf(stderr,
                     "OpenStallone: unknown --ym-core '%s' "
                     "(want ymfm or cleanroom); using ymfm\n",
                     v.c_str());
    } else if (a.rfind("--audio-backend=", 0) == 0 ||
               a == "--audio-backend") {
      const std::string v = a == "--audio-backend"
                                ? (i + 1 < argc ? argv[++i] : "")
                                : a.substr(16);
      if (v == "openal")
        gAudioBackend = AudioBackend::OpenAl;
      else if (v == "sdl")
        gAudioBackend = AudioBackend::Sdl;
      else
        std::fprintf(stderr,
                     "OpenStallone: unknown --audio-backend '%s' "
                     "(want openal or sdl); keeping the default\n",
                     v.c_str());
    } else if (a == "--headless" && i + 1 < argc) {
      gHeadless = true;
      headlessFrames = std::atoi(argv[++i]);
    } else if (a == "--dump" && i + 1 < argc) {
      dumpPath = argv[++i];
    } else if (a == "--demo") {
      gForceDemo = true;
    } else if (a == "--audio-log") {
      gAudioLog = true;
    } else if (a == "--capture" && i + 2 < argc) {
      gCaptureDir = argv[++i];
      gCaptureEvery = std::atoi(argv[++i]);
      if (gCaptureEvery < 1) gCaptureEvery = 1;
      std::error_code ec;
      std::filesystem::create_directories(gCaptureDir, ec);
    } else if (!a.empty() && a[0] != '-') {
      romPath = a;
    }
  }

#ifdef __vita__
  VitaBootLog("boot: loading ROM");
#endif
  if (!gRom.Load(romPath)) {
    std::fprintf(stderr, "OpenStallone: cannot load ROM '%s': %s\n",
                 romPath.c_str(), gRom.Error().c_str());
    return 1;
  }
  if (!gRom.IsKnownRetail()) {
    std::fprintf(stderr,
                 "OpenStallone: warning: this is not the verified US "
                 "retail dump (CRC %08x); data addresses may not "
                 "match.\n",
                 gRom.Crc32());
  }
  std::printf("OpenStallone: %s (CRC %08x)\n", gRom.HeaderTitle().c_str(),
              gRom.Crc32());
  InitAudio(ymCore);

  daybreak::render::blast16::Blast16Config cfg;
  // The original runs in the VDP's H32 mode: a 256x224
  // picture (32-cell panel and title art, player screen
  // bounds at 18..232). The wide mode widens the view.
  if (wide && gWorldPtr != nullptr) gWorldPtr->widescreenOpt = true;
  cfg.displayWidth =
      (wide || (gWorldPtr != nullptr && gWorldPtr->widescreenOpt))
          ? daybreak::render::blast16::kWideWidth
          : 256;
  cfg.strictSpriteLimits = true;  // H32: 256 sprite px/line
  gFx.Reset(cfg);

  if (!gHeadless) {
#ifdef __vita__
    // Native Sony renderer only (Vita Tower policy): force
    // the "VITA gxm" driver before any window exists, no
    // OpenGL window flag, no vitaGL, no runtime shaders.
    SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, "VITA gxm",
                            SDL_HINT_OVERRIDE);
    SDL_SetHint(SDL_HINT_RENDER_VSYNC, "1");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
      char line[256];
      std::snprintf(line, sizeof(line), "SDL_Init failed: %s",
                    SDL_GetError());
      VitaBootLog(line);
      return 1;
    }
    VitaBootLog("boot: ROM ok, SDL video+audio ok");
    gWindow = SDL_CreateWindow("OpenStallone", 960, 544,
                               SDL_WINDOW_FULLSCREEN);
    if (!gWindow) {
      char line[256];
      std::snprintf(line, sizeof(line), "SDL_CreateWindow failed: %s",
                    SDL_GetError());
      VitaBootLog(line);
      return 1;
    }
    gSdlRenderer = VitaCreateNativeRenderer(gWindow);
    if (!gSdlRenderer) return 1;  // logged + message box shown
    SDL_SetRenderVSync(gSdlRenderer, 1);
    {
      // Same picture shapes as before: classic 256 wide is
      // 4:3 (725x544), wide 400x224 keeps square pixels
      // (960x537), both centred.
      const bool classic = gFx.DisplayWidth() == 256;
      SDL_SetRenderLogicalPresentation(gSdlRenderer, gFx.DisplayWidth(),
                                       classic ? 192 : 224,
                                       SDL_LOGICAL_PRESENTATION_LETTERBOX);
    }
    gTexture = SDL_CreateTexture(gSdlRenderer, SDL_PIXELFORMAT_RGBA32,
                                 SDL_TEXTUREACCESS_STREAMING,
                                 gFx.DisplayWidth(), 224);
    if (!gTexture) {
      char line[256];
      std::snprintf(line, sizeof(line), "SDL_CreateTexture failed: %s",
                    SDL_GetError());
      VitaBootLog(line);
      return 1;
    }
    SDL_SetTextureScaleMode(gTexture, SDL_SCALEMODE_NEAREST);
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    VitaBootLog("boot: VITA gxm renderer ready 960x544");
    LoadControls();
#else
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
      std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
      return 1;
    }
    const int scale = 3;
    // The classic 256x224 picture is presented at exactly 4:3,
    // as on the original hardware's display: the logical size
    // is 256x192 (4:3) and the 224-line frame is stretched
    // into it, letterboxed so the 4:3 shape holds at any
    // window size or fullscreen. The wide mode keeps its
    // square-pixel letterbox.
    const bool classic = gFx.DisplayWidth() == 256;
    const int windowW = gFx.DisplayWidth() * scale;
    const int windowH = classic ? windowW * 3 / 4 : 224 * scale;
    LoadControls();
    gWindow = SDL_CreateWindow("OpenStallone", windowW, windowH, 0);
    gSdlRenderer = SDL_CreateRenderer(gWindow, nullptr);
    // Present on the display's refresh so 60 Hz motion does
    // not judder against it; the frame pacing below still
    // caps the rate on faster displays.
    SDL_SetRenderVSync(gSdlRenderer, 1);
    SDL_SetRenderLogicalPresentation(
        gSdlRenderer, gFx.DisplayWidth(), classic ? 192 : 224,
        SDL_LOGICAL_PRESENTATION_LETTERBOX);
    gTexture = SDL_CreateTexture(gSdlRenderer, SDL_PIXELFORMAT_RGBA32,
                                 SDL_TEXTUREACCESS_STREAMING,
                                 gFx.DisplayWidth(), 224);
    SDL_SetTextureScaleMode(gTexture, SDL_SCALEMODE_NEAREST);
    if (gWindow == nullptr || gSdlRenderer == nullptr ||
        gTexture == nullptr) {
      std::fprintf(stderr, "SDL setup: %s\n", SDL_GetError());
      return 1;
    }
#endif
    // Audio out: the player renders at the YM2612's native
    // rate; the backend resamples to the device. Backend per
    // --audio-backend (default openal when built in, else
    // sdl). An OpenAL start failure falls back to the SDL
    // stream — a bad device must never silence the session.
    bool openAlLive = false;
#ifdef OPENSTALLONE_HAVE_OPENAL
    if (gAudioBackend == AudioBackend::OpenAl) {
      if (gOpenAl.Start(openstallone::audio::YM2612::kNativeRate)) {
        openAlLive = true;
        std::printf("audio: playback backend openal (device: %s)\n",
                    gOpenAl.DeviceName().c_str());
        AudioLog("audio backend openal");
      } else {
        std::fprintf(stderr,
                     "audio: OpenAL start failed (%s); falling "
                     "back to the SDL stream\n",
                     gOpenAl.Error().c_str());
        AudioLog("openal start FAILED; falling back to sdl");
        gAudioBackend = AudioBackend::Sdl;
      }
    }
#else
    if (gAudioBackend == AudioBackend::OpenAl) {
      std::fprintf(stderr,
                   "audio: this build has no OpenAL; using the "
                   "SDL stream\n");
      gAudioBackend = AudioBackend::Sdl;
    }
#endif
    if (!openAlLive) {
      SDL_AudioSpec spec{};
      spec.format = SDL_AUDIO_S16;
      spec.channels = 2;
      spec.freq = openstallone::audio::YM2612::kNativeRate;
#ifdef __vita__
      // SceAudioOut only accepts 48000 Hz; opening at the
      // YM2612 native rate fails with 80260008. Open at
      // 48 kHz and let the stream convert from native.
      spec.freq = 48000;
#endif
      gAudioStream = SDL_OpenAudioDeviceStream(
          SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
      if (gAudioStream) {
#ifdef __vita__
        SDL_AudioSpec srcSpec{};
        srcSpec.format = SDL_AUDIO_S16;
        srcSpec.channels = 2;
        srcSpec.freq = openstallone::audio::YM2612::kNativeRate;
        SDL_SetAudioStreamFormat(gAudioStream, &srcSpec, &spec);
#endif
        SDL_ResumeAudioStreamDevice(gAudioStream);
        AudioLog("audio backend sdl");
#ifdef __vita__
        // Main/game thread on core 0, sound emulation on
        // core 1 (SDL's own device thread stays unpinned).
        sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(),
                                             SCE_KERNEL_CPU_MASK_USER_0);
        StartAudioWorker();
#endif
      } else {
        char line[192];
        std::snprintf(line, sizeof(line), "audio out unavailable: %s",
                      SDL_GetError());
        AudioLog(line);
        std::fprintf(stderr, "%s\n", line);
      }
    }
  }

  EnemyWorld world;
  gWorldPtr = &world;
  gTrace = std::getenv("OS_TRACE") != nullptr;
  const bool trace = gTrace;
  os::BootDefaults(world);
  LoadSettings();
  if (wide) world.widescreenOpt = true;
  // --wide is a run flag, not a settings change
  // (sweep P9): keep the saved snapshot in step so
  // it does not persist itself into the ini.
  gSavedOptions.widescreen = world.widescreenOpt ? 1 : 0;
  // Headless runs skip the live swap, so apply the
  // ini width directly (sweep D13).
  if (gHeadless) {
    gFx.SetDisplayWidth(world.widescreenOpt
                            ? daybreak::render::blast16::kWideWidth
                            : 256);
  }

  // Boot flow (maincode): intro (logos + title menu), then
  // the game; the attract demo and full restarts loop here.
  while (!gQuit) {
    if (trace) std::fprintf(stderr, "[trace] intro...\n");
    world.forceDemo = gForceDemo;
    const os::TitleExit exit = os::Intro(world);
    if (exit == os::TitleExit::Quit) break;
    if (trace) std::fprintf(stderr, "[trace] intro done %d\n", static_cast<int>(exit));
    if (gQuit) break;
    world.demoMode = (exit == os::TitleExit::Demo);
    os::StartGame(world);
    if (trace) std::fprintf(stderr, "[trace] startgame done, lev %d\n", world.levnum);
    gWindowOn = true;
    os::MainFlow flow = os::MainFlow::Normal;
    while (!gQuit && flow == os::MainFlow::Normal) {
      // MainPhase, not MainStep: the phase machine owns the
      // death/resurrect, level-change and game-over flows —
      // calling the phase-0 step directly wedges the game in
      // the resurrect phase after the first death (P-13).
      flow = os::MainPhase(world);
      PumpFrame();
      if (gHeadless && gPumpFrames >= static_cast<uint64_t>(headlessFrames))
        gQuit = true;
    }
    gWindowOn = false;
    if (flow == os::MainFlow::DemoEnd) continue;  // back to title
    if (flow == os::MainFlow::FullRestart) continue;
  }

  if (gHeadless && !dumpPath.empty()) {
    if (WriteBmp(dumpPath.c_str(),
                 gPresented.empty() ? gFx.FrameData() : gPresented.data(),
                 gFx.DisplayWidth(), 224)) {
      std::printf("headless: %llu frames, hash %016llx, frame -> %s\n",
                  static_cast<unsigned long long>(gPumpFrames),
                  static_cast<unsigned long long>(gFx.FrameHash()),
                  dumpPath.c_str());
    }
  }
  if (!gHeadless) {
#ifdef __vita__
    StopAudioWorker();  // before the stream it feeds goes away
#endif
    SDL_DestroyTexture(gTexture);
    SDL_DestroyRenderer(gSdlRenderer);
    SDL_DestroyWindow(gWindow);
    SDL_Quit();
  }
  return 0;
}
