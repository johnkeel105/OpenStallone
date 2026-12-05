#include "vita_present.h"

#include <SDL3/SDL.h>
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/power.h>

#include <cstdio>
#include <cstring>

// The test 1-6 presenters drove sceGxm directly and scaled
// the 400x224 framebuffer to 960x544 on the CPU every frame
// (a 2 MB clear plus ~520k pixel copies, then a transfer
// copy). That is gone: SDL's native GXM renderer scales on
// the GPU, and SDL owns sceGxm (it must not be initialised
// twice).

// vita-elf-create needs room for SCE import data at the
// end of the text segment; without this padding the data
// segment starts too close and conversion fails. Keep a
// few KiB of rodata in the text segment.
// `used` + external linkage: at -O3 an unreferenced const
// array is otherwise discarded and the padding disappears.
extern const char kOpenStalloneSegmentPadding[4096];
__attribute__((used)) const char kOpenStalloneSegmentPadding[4096] = {1};

namespace {
constexpr const char* kDataDir = "ux0:data/openstallone";
}  // namespace

void VitaBoostClocks() {
  // The Vita boots apps at 333 MHz ARM; 444 is the
  // standard homebrew ceiling. Bus/GPU/crossbar at their
  // maximums as well.
  scePowerSetArmClockFrequency(444);
  scePowerSetBusClockFrequency(222);
  scePowerSetGpuClockFrequency(222);
  scePowerSetGpuXbarClockFrequency(166);
}

void VitaBootLog(const char* line) {
  sceIoMkdir(kDataDir, 0777);
  FILE* f = std::fopen("ux0:data/openstallone/boot.log", "a");
  if (f) {
    std::fprintf(f, "%s\n", line);
    std::fclose(f);
  }
}

SDL_Renderer* VitaCreateNativeRenderer(SDL_Window* window) {
  char line[256];
  bool found = false;
  const int n = SDL_GetNumRenderDrivers();
  for (int i = 0; i < n; ++i) {
    const char* name = SDL_GetRenderDriver(i);
    std::snprintf(line, sizeof(line), "SDL render driver %d: %s", i,
                  name ? name : "?");
    VitaBootLog(line);
    if (name && std::strcmp(name, "VITA gxm") == 0) found = true;
  }
  const char* why = nullptr;
  SDL_Renderer* r = nullptr;
  if (!found) {
    why = "this SDL3 build has no native VITA gxm renderer";
  } else if (SDL_GetWindowFlags(window) & SDL_WINDOW_OPENGL) {
    why = "window has SDL_WINDOW_OPENGL; refusing to mix GL and GXM";
  } else {
    r = SDL_CreateRenderer(window, "VITA gxm");
    if (!r) why = SDL_GetError();
  }
  if (!r) {
    std::snprintf(line, sizeof(line),
                  "FATAL: native VITA gxm renderer failed: %s",
                  why ? why : "unknown");
    VitaBootLog(line);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenStallone", line,
                             window);
    return nullptr;
  }
  std::snprintf(line, sizeof(line), "renderer: %s", SDL_GetRendererName(r));
  VitaBootLog(line);
  return r;
}

void VitaPerfLog(const char* line) {
  static FILE* f = [] {
    sceIoMkdir(kDataDir, 0777);
    return std::fopen("ux0:data/openstallone/perf.log", "w");
  }();
  if (!f) return;
  std::fprintf(f, "%s\n", line);
  std::fflush(f);
}

// One peek per frame serves both the pad bits and Select.
SceCtrlData gVitaPad{};

uint8_t VitaPadBits() {
  sceCtrlPeekBufferPositive(0, &gVitaPad, 1);
  uint8_t bits = 0;
  if (gVitaPad.buttons & SCE_CTRL_UP) bits |= 0x01;
  if (gVitaPad.buttons & SCE_CTRL_DOWN) bits |= 0x02;
  if (gVitaPad.buttons & SCE_CTRL_LEFT) bits |= 0x04;
  if (gVitaPad.buttons & SCE_CTRL_RIGHT) bits |= 0x08;
  // Genesis row (Tyler, 2026-12-05): Square=A, Cross=B,
  // Circle=C, so Square+Cross is super kick and Cross+Circle
  // is block. Triangle is a block shortcut (B+C together).
  // Select is not a pad bit (it returns to the title).
  if (gVitaPad.buttons & SCE_CTRL_SQUARE) bits |= 0x40;   // A
  if (gVitaPad.buttons & SCE_CTRL_CROSS) bits |= 0x10;    // B
  if (gVitaPad.buttons & SCE_CTRL_CIRCLE) bits |= 0x20;   // C
  if (gVitaPad.buttons & SCE_CTRL_TRIANGLE)
    bits |= 0x10 | 0x20;  // B+C, block
  if (gVitaPad.buttons & SCE_CTRL_START) bits |= 0x80;
  return bits;
}

bool VitaSelectDown() {
  return (gVitaPad.buttons & SCE_CTRL_SELECT) != 0;
}

uint32_t VitaRawButtons() {
  return gVitaPad.buttons;
}
