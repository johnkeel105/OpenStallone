#include "vita_present.h"

#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/gxm.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/sysmem.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

// Direct Sony sceGxm presentation (Tyler, 2026-12-05):
// no vitaGL and no runtime shader compilation. sceGxm
// has no fixed-function pipeline, so a textured quad
// would need compiled GXP programs; test 3 compiled
// them at boot through libshacccg.suprx and failed to
// launch where that module was absent. Instead the
// Blast16 framebuffer is nearest-neighbour scaled on
// the CPU into a 960x544 GXM display buffer (the
// console resolution) and queued through the sceGxm
// display queue. Nothing beyond the console's own
// modules is required.

namespace {
// vita-elf-create needs room for SCE import data at
// the end of the text segment; without this padding
// the data segment starts too close and conversion
// fails. Keep a few KiB of rodata in the text segment.
[[maybe_unused]] const char kSegmentPadding[4096] = {1};

constexpr int kDispW = 960;
constexpr int kDispH = 544;

struct DisplayBuffer {
  SceGxmSyncObject* sync = nullptr;
  void* mem = nullptr;
};
DisplayBuffer gBuffers[2];
int gBack = 0;
uint32_t* gStage = nullptr;

void* AllocCdram(size_t size) {
  // CDRAM blocks allocate in 256 KiB units.
  const size_t allocSize = (size + 0x3FFFF) & ~0x3FFFFu;
  const SceUID id = sceKernelAllocMemBlock(
      "gxm", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, allocSize,
      nullptr);
  if (id < 0) return nullptr;
  void* mem = nullptr;
  sceKernelGetMemBlockBase(id, &mem);
  sceGxmMapMemory(mem, allocSize, SCE_GXM_MEMORY_ATTRIB_RW);
  return mem;
}

void DisplayCallback(const void* cbData) {
  // The display queue copies callbackDataSize bytes of
  // cbData, so the queued data is the buffer pointer
  // itself, not the DisplayBuffer struct.
  void* base = *static_cast<void* const*>(cbData);
  SceDisplayFrameBuf fb{};
  fb.size = sizeof(fb);
  fb.base = base;
  fb.pitch = kDispW;
  fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
  fb.width = kDispW;
  fb.height = kDispH;
  sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
  sceDisplayWaitVblankStart();
}
}  // namespace

void VitaBootLog(const char* line) {
  sceIoMkdir("ux0:data/openstallone", 0777);
  FILE* f = std::fopen("ux0:data/openstallone/boot.log", "a");
  if (f) {
    std::fprintf(f, "%s\n", line);
    std::fclose(f);
  }
}

bool VitaPresentInit() {
  VitaBootLog("gxm present init");
  sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);

  SceGxmInitializeParams init{};
  init.flags = 0;
  init.displayQueueMaxPendingCount = 2;
  init.displayQueueCallback = DisplayCallback;
  init.displayQueueCallbackDataSize = sizeof(void*);
  init.parameterBufferSize = SCE_GXM_DEFAULT_PARAMETER_BUFFER_SIZE;
  if (sceGxmInitialize(&init) < 0) {
    VitaBootLog("sceGxmInitialize failed");
    return false;
  }

  for (int i = 0; i < 2; ++i) {
    gBuffers[i].mem = AllocCdram(kDispW * kDispH * 4);
    if (!gBuffers[i].mem) {
      VitaBootLog("display buffer alloc failed");
      return false;
    }
    std::memset(gBuffers[i].mem, 0, kDispW * kDispH * 4);
    if (sceGxmSyncObjectCreate(&gBuffers[i].sync) < 0) {
      VitaBootLog("sync object create failed");
      return false;
    }
  }
  // Scale into cached RAM, then let the GXM transfer
  // engine copy to the CDRAM display buffer: CPU writes
  // straight into CDRAM crawl.
  {
    // GXM-mapped memory must be page aligned; a malloc
    // block is not, and the transfer engine faults on it.
    const SceUID stageUid = sceKernelAllocMemBlock(
        "stage", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,
        (kDispW * kDispH * 4 + 0xFFF) & ~0xFFFu, nullptr);
    if (stageUid < 0) {
      VitaBootLog("stage alloc failed");
      return false;
    }
    void* stageMem = nullptr;
    sceKernelGetMemBlockBase(stageUid, &stageMem);
    gStage = static_cast<uint32_t*>(stageMem);
    sceGxmMapMemory(gStage, kDispW * kDispH * 4,
                    SCE_GXM_MEMORY_ATTRIB_RW);
  }
  VitaBootLog("gxm present ready 960x544");
  return true;
}

void VitaPresentFrame(const uint8_t* rgba, int width, int height) {
  // Destination rect at the console resolution: classic
  // 256-wide output keeps the original 4:3 shape, wide
  // output keeps square pixels, both centred.
  int destW, destH;
  if (width == 256) {
    destW = 725;
    destH = kDispH;
  } else if (width * kDispH <= height * kDispW) {
    destH = kDispH;
    destW = width * kDispH / height;
  } else {
    destW = kDispW;
    destH = height * kDispW / width;
  }
  const int destX = (kDispW - destW) / 2;
  const int destY = (kDispH - destH) / 2;

  DisplayBuffer& buf = gBuffers[gBack];
  std::memset(gStage, 0, kDispW * kDispH * 4);
  const uint32_t* src = reinterpret_cast<const uint32_t*>(rgba);
  int xmap[kDispW];
  for (int x = 0; x < destW; ++x) xmap[x] = x * width / destW;
  for (int y = 0; y < destH; ++y) {
    const uint32_t* srow = src + (y * height / destH) * width;
    uint32_t* drow = gStage + (destY + y) * kDispW + destX;
    for (int x = 0; x < destW; ++x) drow[x] = srow[xmap[x]];
  }
  sceGxmTransferCopy(kDispW, kDispH, 0, 0,
                     SCE_GXM_TRANSFER_COLORKEY_NONE,
                     SCE_GXM_TRANSFER_FORMAT_U8U8U8U8_ABGR,
                     SCE_GXM_TRANSFER_LINEAR, gStage, 0, 0,
                     kDispW * 4,
                     SCE_GXM_TRANSFER_FORMAT_U8U8U8U8_ABGR,
                     SCE_GXM_TRANSFER_LINEAR, buf.mem, 0, 0,
                     kDispW * 4, buf.sync, 0, nullptr);
  sceGxmDisplayQueueAddEntry(buf.sync, buf.sync, &buf.mem);
  gBack ^= 1;
}

uint8_t VitaPadBits() {
  SceCtrlData pad{};
  sceCtrlPeekBufferPositive(0, &pad, 1);
  uint8_t bits = 0;
  if (pad.buttons & SCE_CTRL_UP) bits |= 0x01;
  if (pad.buttons & SCE_CTRL_DOWN) bits |= 0x02;
  if (pad.buttons & SCE_CTRL_LEFT) bits |= 0x04;
  if (pad.buttons & SCE_CTRL_RIGHT) bits |= 0x08;
  if (pad.buttons & SCE_CTRL_CROSS) bits |= 0x10;    // B
  if (pad.buttons & SCE_CTRL_SQUARE) bits |= 0x20;   // C
  if (pad.buttons & SCE_CTRL_CIRCLE) bits |= 0x40;   // A
  if (pad.buttons & SCE_CTRL_START) bits |= 0x80;
  if (pad.buttons & SCE_CTRL_SELECT) bits |= 0x10;   // back = B
  return bits;
}
