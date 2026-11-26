#ifndef R3D_FRAMEBUF_H
#define R3D_FRAMEBUF_H

#include <stdint.h>
#include <stdbool.h>
#include "r3d_config.h"

void r3dPresentInit(void);

// Render target lifecycle (single-core or dual-core handoff).
uint8_t* r3dTargetAcquire(void);
void r3dTargetCommit(void);
void r3dPresentSource(const uint8_t* src);

// Scanline LUT expansion + DMA streaming.
bool r3dPresentStep(void);
void r3dPresentAll(void);
void r3dPresentDrain(void);
uint32_t r3dPresentGetUs(void);

// 8-bit paletted HUD helpers.
void r3dFill8(uint8_t* target, uint8_t color);
void r3dDrawRect8(uint8_t* target, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color);
void r3dDrawText8(uint8_t* target, int16_t x, int16_t y, const char* text,
                  uint8_t color, uint8_t scale);

const uint16_t* r3dPaletteRGB565(void);

#endif // R3D_FRAMEBUF_H
