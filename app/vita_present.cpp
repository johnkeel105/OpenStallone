#include "vita_present.h"

#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/gxm.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/sysmem.h>
#include <vitashark.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

// Direct Sony sceGxm presentation (Tyler, 2026-12-05):
// no vitaGL. The Blast16 framebuffer uploads to a GXM
// texture and draws as one quad into a 960x544 render
// target matching the console resolution. Shaders are
// compiled at boot through Sony's shader compiler
// (vitashark over libshacccg.suprx).

namespace {
constexpr int kDispW = 960;
constexpr int kDispH = 544;
constexpr int kTexW = 512;
constexpr int kTexH = 256;

SceGxmContext* gCtx = nullptr;
SceGxmRenderTarget* gTarget = nullptr;
SceGxmShaderPatcher* gPatcher = nullptr;
SceGxmVertexProgram* gVertProg = nullptr;
SceGxmFragmentProgram* gFragProg = nullptr;
SceGxmTexture gTex{};
void* gTexMem = nullptr;
void* gVertMem = nullptr;
void* gIdxMem = nullptr;

struct DisplayBuffer {
  SceGxmColorSurface surface;
  SceGxmSyncObject* sync = nullptr;
  void* mem = nullptr;
};
DisplayBuffer gBuffers[2];
int gBack = 0;

void* AllocMem(int type, size_t size, size_t align, SceUID* uid) {
  const SceUID id = sceKernelAllocMemBlock(
      "gxm", static_cast<SceKernelMemBlockType>(type),
      (size + 0xFFF) & ~0xFFFu, nullptr);
  if (id < 0) return nullptr;
  void* mem = nullptr;
  sceKernelGetMemBlockBase(id, &mem);
  sceGxmMapMemory(mem, (size + 0xFFF) & ~0xFFFu,
                  SCE_GXM_MEMORY_ATTRIB_RW);
  *uid = id;
  (void)align;
  return mem;
}

void DisplayCallback(const void* cbData) {
  const DisplayBuffer* buf = static_cast<const DisplayBuffer*>(cbData);
  SceDisplayFrameBuf fb{};
  fb.size = sizeof(fb);
  fb.base = buf->mem;
  fb.pitch = kDispW;
  fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
  fb.width = kDispW;
  fb.height = kDispH;
  sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
  sceDisplayWaitVblankStart();
}

const char* kVertSrc = R"(
void main(float2 aPosition : POSITION,
          float2 aTexcoord : TEXCOORD0,
          float4 &vPosition : POSITION,
          float2 &vTexcoord : TEXCOORD0)
{
  vPosition = float4(aPosition, 0.0f, 1.0f);
  vTexcoord = aTexcoord;
}
)";

const char* kFragSrc = R"(
float4 main(float2 vTexcoord : TEXCOORD0,
            uniform sampler2D uTex : TEXUNIT0) : COLOR
{
  return tex2D(uTex, vTexcoord);
}
)";
}  // namespace

void VitaBootLog(const char* line) {
  FILE* f = std::fopen("ux0:data/openstallone/boot.log", "a");
  if (f) {
    std::fprintf(f, "%s\n", line);
    std::fclose(f);
  }
}

bool VitaPresentInit() {
  VitaBootLog("gxm present init");
  sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
  const SceUID fd =
      sceIoOpen("ux0:data/libshacccg.suprx", SCE_O_RDONLY, 0);
  if (fd < 0) {
    VitaBootLog("libshacccg.suprx missing");
    return false;
  }
  sceIoClose(fd);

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

  SceGxmContextParams ctxParams{};
  SceUID hostUid = 0;
  ctxParams.hostMem =
      AllocMem(SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, 1024 * 1024, 0,
               &hostUid);
  ctxParams.hostMemSize = 1024 * 1024;
  ctxParams.vdmRingBufferMemSize =
      SCE_GXM_DEFAULT_VDM_RING_BUFFER_SIZE;
  ctxParams.vertexRingBufferMemSize =
      SCE_GXM_DEFAULT_VERTEX_RING_BUFFER_SIZE;
  ctxParams.fragmentRingBufferMemSize =
      SCE_GXM_DEFAULT_FRAGMENT_RING_BUFFER_SIZE;
  ctxParams.fragmentUsseRingBufferMemSize =
      SCE_GXM_DEFAULT_FRAGMENT_USSE_RING_BUFFER_SIZE;
  if (sceGxmCreateContext(&ctxParams, &gCtx) < 0) {
    VitaBootLog("sceGxmCreateContext failed");
    return false;
  }

  SceGxmRenderTargetParams rtParams{};
  rtParams.flags = 0;
  rtParams.width = kDispW;
  rtParams.height = kDispH;
  rtParams.scenesPerFrame = 1;
  rtParams.multisampleMode = SCE_GXM_MULTISAMPLE_NONE;
  rtParams.multisampleLocations = 0;
  SceUID rtUid = 0;
  rtParams.driverMemBlock = AllocMem(
      SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, 1024 * 1024, 0, &rtUid)
      ? rtUid
      : 0;
  if (sceGxmCreateRenderTarget(&rtParams, &gTarget) < 0) {
    VitaBootLog("sceGxmCreateRenderTarget failed");
    return false;
  }

  for (int i = 0; i < 2; ++i) {
    SceUID uid = 0;
    gBuffers[i].mem = AllocMem(SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
                               kDispW * kDispH * 4, 0, &uid);
    if (!gBuffers[i].mem) {
      VitaBootLog("display buffer alloc failed");
      return false;
    }
    sceGxmColorSurfaceInit(&gBuffers[i].surface,
                           SCE_GXM_COLOR_FORMAT_A8B8G8R8,
                           SCE_GXM_COLOR_SURFACE_LINEAR,
                           SCE_GXM_COLOR_SURFACE_SCALE_MSAA_DOWNSCALE,
                           SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT, kDispW,
                           kDispH, kDispW, gBuffers[i].mem);
    sceGxmSyncObjectCreate(&gBuffers[i].sync);
  }

  SceGxmShaderPatcherParams patcherParams{};
  patcherParams.hostAllocCallback =
      [](void*, SceSize size) -> void* { return std::malloc(size); };
  patcherParams.hostFreeCallback =
      [](void*, void* mem) { std::free(mem); };
  patcherParams.bufferAllocCallback =
      [](void*, SceSize size) -> void* {
    SceUID uid = 0;
    return AllocMem(SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, size, 0,
                    &uid);
  };
  patcherParams.bufferFreeCallback = [](void*, void*) {};
  patcherParams.vertexUsseAllocCallback =
      [](void*, SceSize size, unsigned int* offset) -> void* {
    SceUID uid = 0;
    void* mem =
        AllocMem(SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, size, 0, &uid);
    if (mem) sceGxmMapVertexUsseMemory(mem, size, offset);
    return mem;
  };
  patcherParams.vertexUsseFreeCallback = [](void*, void*) {};
  patcherParams.fragmentUsseAllocCallback =
      [](void*, SceSize size, unsigned int* offset) -> void* {
    SceUID uid = 0;
    void* mem =
        AllocMem(SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, size, 0, &uid);
    if (mem) sceGxmMapFragmentUsseMemory(mem, size, offset);
    return mem;
  };
  patcherParams.fragmentUsseFreeCallback = [](void*, void*) {};
  if (sceGxmShaderPatcherCreate(&patcherParams, &gPatcher) < 0) {
    VitaBootLog("shader patcher create failed");
    return false;
  }

  if (shark_init("ux0:data/libshacccg.suprx") < 0) {
    VitaBootLog("shark_init failed");
    return false;
  }
  uint32_t vertSize = 0, fragSize = 0;
  SceGxmProgram* vertProg =
      shark_compile_shader(kVertSrc, &vertSize, SHARK_VERTEX_SHADER);
  SceGxmProgram* fragProg = shark_compile_shader(
      kFragSrc, &fragSize, SHARK_FRAGMENT_SHADER);
  if (!vertProg || !fragProg) {
    VitaBootLog("shader compile failed");
    return false;
  }
  SceGxmShaderPatcherId vertId = 0, fragId = 0;
  sceGxmShaderPatcherRegisterProgram(gPatcher, vertProg, &vertId);
  sceGxmShaderPatcherRegisterProgram(gPatcher, fragProg, &fragId);

  const SceGxmProgramParameter* posParam =
      sceGxmProgramFindParameterByName(vertProg, "aPosition");
  const SceGxmProgramParameter* texParam =
      sceGxmProgramFindParameterByName(vertProg, "aTexcoord");
  SceGxmVertexAttribute attrs[2]{};
  attrs[0].streamIndex = 0;
  attrs[0].offset = 0;
  attrs[0].format = SCE_GXM_ATTRIBUTE_FORMAT_F32;
  attrs[0].componentCount = 2;
  attrs[0].regIndex = sceGxmProgramParameterGetResourceIndex(posParam);
  attrs[1].streamIndex = 0;
  attrs[1].offset = 8;
  attrs[1].format = SCE_GXM_ATTRIBUTE_FORMAT_F32;
  attrs[1].componentCount = 2;
  attrs[1].regIndex = sceGxmProgramParameterGetResourceIndex(texParam);
  SceGxmVertexStream stream{};
  stream.stride = 16;
  stream.indexSource = SCE_GXM_INDEX_SOURCE_INDEX_16BIT;
  if (sceGxmShaderPatcherCreateVertexProgram(
          gPatcher, vertId, attrs, 2, &stream, 1, &gVertProg) < 0) {
    VitaBootLog("vertex program create failed");
    return false;
  }
  SceGxmBlendInfo blend{};
  blend.colorMask = SCE_GXM_COLOR_MASK_ALL;
  blend.colorFunc = SCE_GXM_BLEND_FUNC_NONE;
  blend.alphaFunc = SCE_GXM_BLEND_FUNC_NONE;
  blend.colorSrc = SCE_GXM_BLEND_FACTOR_ONE;
  blend.colorDst = SCE_GXM_BLEND_FACTOR_ZERO;
  blend.alphaSrc = SCE_GXM_BLEND_FACTOR_ONE;
  blend.alphaDst = SCE_GXM_BLEND_FACTOR_ZERO;
  if (sceGxmShaderPatcherCreateFragmentProgram(
          gPatcher, fragId, SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4,
          SCE_GXM_MULTISAMPLE_NONE, &blend, vertProg, &gFragProg) < 0) {
    VitaBootLog("fragment program create failed");
    return false;
  }

  SceUID texUid = 0;
  gTexMem = AllocMem(SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
                     kTexW * kTexH * 4, 0, &texUid);
  if (!gTexMem) return false;
  sceGxmTextureInitLinear(&gTex, gTexMem,
                          SCE_GXM_TEXTURE_FORMAT_A8B8G8R8, kTexW, kTexH,
                          0);
  sceGxmTextureSetMinFilter(&gTex, SCE_GXM_TEXTURE_FILTER_POINT);
  sceGxmTextureSetMagFilter(&gTex, SCE_GXM_TEXTURE_FILTER_POINT);

  SceUID vertUid = 0, idxUid = 0;
  gVertMem = AllocMem(SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, 4 * 16, 0,
                      &vertUid);
  gIdxMem = AllocMem(SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, 4 * 2, 0,
                     &idxUid);
  const uint16_t idx[4] = {0, 1, 2, 3};
  std::memcpy(gIdxMem, idx, sizeof(idx));
  VitaBootLog("gxm present ready 960x544");
  return true;
}

void VitaPresentFrame(const uint8_t* rgba, int width, int height) {
  // Upload the framebuffer (RGBA rows) into the texture.
  for (int y = 0; y < height; ++y)
    std::memcpy(static_cast<uint8_t*>(gTexMem) + y * kTexW * 4,
                rgba + y * width * 4, width * 4);
  // Quad in NDC filling the 544px height; classic keeps
  // the original 4:3 shape, wide keeps square pixels.
  const float destW = width == 256 ? 725.0f : width * 544.0f / 224.0f;
  const float halfW = destW / kDispW;
  const float u = static_cast<float>(width) / kTexW;
  const float v = static_cast<float>(height) / kTexH;
  float verts[4][4] = {
      {-halfW, 1.0f, 0.0f, 0.0f},
      {halfW, 1.0f, u, 0.0f},
      {-halfW, -1.0f, 0.0f, v},
      {halfW, -1.0f, u, v},
  };
  std::memcpy(gVertMem, verts, sizeof(verts));

  DisplayBuffer& buf = gBuffers[gBack];
  sceGxmBeginScene(gCtx, 0, gTarget, nullptr, nullptr, buf.sync,
                   &buf.surface, nullptr);
  sceGxmSetVertexProgram(gCtx, gVertProg);
  sceGxmSetFragmentProgram(gCtx, gFragProg);
  sceGxmSetVertexStream(gCtx, 0, gVertMem);
  sceGxmSetFragmentTexture(gCtx, 0, &gTex);
  sceGxmSetCullMode(gCtx, SCE_GXM_CULL_NONE);
  sceGxmDraw(gCtx, SCE_GXM_PRIMITIVE_TRIANGLE_STRIP,
             SCE_GXM_INDEX_FORMAT_U16, gIdxMem, 4);
  sceGxmEndScene(gCtx, nullptr, nullptr);
  sceGxmDisplayQueueAddEntry(buf.sync, buf.sync, &buf);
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
