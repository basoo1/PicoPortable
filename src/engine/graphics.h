#ifndef GRAPHICS_H
#define GRAPHICS_H

#include <stdint.h>
#include "hardware/display.h"

// Engine Software Chroma-Key Mask (Magenta)
#define COLOR_TRANSPARENT 0xF81F

// 5x7 bitmap font (' ' .. 'Z'), shared with the 8-bit r3d HUD renderer.
extern const uint8_t font5x7[][5];

void drawRect(int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t color);
void drawSprite(int16_t x, int16_t y, uint16_t width, uint16_t height, const uint16_t* pixelData);
void drawSpriteScaled(int16_t x, int16_t y, uint16_t width, uint16_t height, uint8_t scale, const uint16_t* pixelData);

// Bitmap Text Rendering
void drawChar(int16_t x, int16_t y, char c, uint16_t color, uint8_t scale);
void drawText(int16_t x, int16_t y, const char* text, uint16_t color, uint8_t scale);

#endif // GRAPHICS_H