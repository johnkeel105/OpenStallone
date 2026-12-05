#pragma once
#include <cstdint>

// PS Vita presentation on Sony's sceGxm (through vitaGL,
// which is built directly on sceGxm): the Blast16 CPU
// framebuffer uploads to a texture and draws as one
// scaled quad at 960x544 (Tyler, 2026-12-05).
bool VitaPresentInit();
void VitaBootLog(const char* line);
void VitaPresentFrame(const uint8_t* rgba, int width, int height);
// Pad bits in the shell's layout: up/down/left/right,
// B, C, A, Start.
uint8_t VitaPadBits();
