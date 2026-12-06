#pragma once
#include <cstdint>

struct SDL_Window;
struct SDL_Renderer;

// PS Vita platform glue (Tyler, 2026-12-05, vita-perf):
// presentation goes through SDL3's native Sony renderer
// ("VITA gxm"), the same policy as Vita Tower: no vitaGL,
// no OpenGL window or context, no runtime shader compiler
// (libshacccg.suprx is never needed). The Sarah 2D CPU
// framebuffer is uploaded to one streaming texture per
// frame and the GPU scales it to 960x544.

// Max CPU/bus/GPU clocks (444/222/222/166 MHz). Call first.
void VitaBoostClocks();
void VitaBootLog(const char* line);
// Creates the renderer by the "VITA gxm" driver name. On
// failure logs why to ux0:data/openstallone/boot.log, shows
// a message box and returns nullptr; it never falls back
// to another driver.
SDL_Renderer* VitaCreateNativeRenderer(SDL_Window* window);
// Pad bits in the shell's layout: up/down/left/right,
// B, C, A, Start. Select is not a pad bit; use VitaSelectDown.
uint8_t VitaPadBits();
// True while the Vita Select button is held.
bool VitaSelectDown();
// Raw sceCtrl button mask from the same peek as VitaPadBits.
uint32_t VitaRawButtons();
// Once-a-second performance line, appended to
// ux0:data/openstallone/perf.log (truncated at boot).
void VitaPerfLog(const char* line);
