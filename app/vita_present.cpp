#include "vita_present.h"

#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/modulemgr.h>
#include <cstdio>
#include <vitaGL.h>

namespace {
GLuint gTex = 0;
constexpr int kTexW = 512;
constexpr int kTexH = 256;
}  // namespace

void VitaBootLog(const char* line) {
  FILE* f = std::fopen("ux0:data/openstallone/boot.log", "a");
  if (f) {
    std::fprintf(f, "%s\n", line);
    std::fclose(f);
  }
}

bool VitaPresentInit() {
  VitaBootLog("present init");
  // vitaGL compiles its shaders through Sony's shader
  // compiler module; without libshacccg.suprx present
  // the first draw crashes. Load it when available and
  // fail cleanly (with a log line) when it is not.
  const SceUID fd = sceIoOpen("ux0:data/libshacccg.suprx",
                              SCE_O_RDONLY, 0);
  if (fd < 0) {
    VitaBootLog("libshacccg.suprx missing");
    return false;
  }
  sceIoClose(fd);
  sceKernelLoadStartModule("ux0:data/libshacccg.suprx", 0,
                           nullptr, 0, nullptr, nullptr);
  VitaBootLog("shacccg loaded");
  if (!vglInit(0x100000)) {
    VitaBootLog("vglInit failed");
    return false;
  }
  VitaBootLog("vglInit ok");
  sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
  glGenTextures(1, &gTex);
  glBindTexture(GL_TEXTURE_2D, gTex);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, kTexW, kTexH, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, nullptr);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  return true;
}

void VitaPresentFrame(const uint8_t* rgba, int width, int height) {
  glBindTexture(GL_TEXTURE_2D, gTex);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA,
                  GL_UNSIGNED_BYTE, rgba);
  // Fill the 544px height. Classic keeps the original
  // 4:3 shape; wide keeps square pixels.
  const int destH = 544;
  const int destW = width == 256 ? 725 : width * 544 / 224;
  const int destX = (960 - destW) / 2;
  glViewport(destX, 0, destW, destH);
  glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  glEnable(GL_TEXTURE_2D);
  const float u = static_cast<float>(width) / kTexW;
  const float v = static_cast<float>(height) / kTexH;
  glBegin(GL_TRIANGLE_STRIP);
  glTexCoord2f(0.0f, v);
  glVertex2f(-1.0f, -1.0f);
  glTexCoord2f(u, v);
  glVertex2f(1.0f, -1.0f);
  glTexCoord2f(0.0f, 0.0f);
  glVertex2f(-1.0f, 1.0f);
  glTexCoord2f(u, 0.0f);
  glVertex2f(1.0f, 1.0f);
  glEnd();
  vglSwapBuffers(GL_FALSE);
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
