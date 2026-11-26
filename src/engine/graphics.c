#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/display.h"
#include "engine/graphics.h"

// Dual Line Buffers for Single-Core Ping-Pong DMA (2 x 240 x 2 bytes = 960 bytes SRAM)
static uint16_t pingPongBuffer[2][DISPLAY_WIDTH];
static uint8_t activeBufIdx = 0;

// Basic 5x7 ASCII Font Bitmaps (0x20 ' ' through 0x5A 'Z')
// Shared with the r3d 8-bit HUD renderer (see engine/graphics.h).
const uint8_t font5x7[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, // Space
    {0x00, 0x00, 0x5F, 0x00, 0x00}, // !
    {0x00, 0x07, 0x00, 0x07, 0x00}, // "
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, // #
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, // $
    {0x23, 0x13, 0x08, 0x64, 0x62}, // %
    {0x36, 0x49, 0x55, 0x22, 0x50}, // &
    {0x00, 0x05, 0x03, 0x00, 0x00}, // '
    {0x00, 0x1C, 0x22, 0x41, 0x00}, // (
    {0x00, 0x41, 0x22, 0x1C, 0x00}, // )
    {0x14, 0x08, 0x3E, 0x08, 0x14}, // *
    {0x08, 0x08, 0x3E, 0x08, 0x08}, // +
    {0x00, 0x50, 0x30, 0x00, 0x00}, // ,
    {0x08, 0x08, 0x08, 0x08, 0x08}, // -
    {0x00, 0x60, 0x60, 0x00, 0x00}, // .
    {0x20, 0x10, 0x08, 0x04, 0x02}, // /
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // 0
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // 1
    {0x42, 0x61, 0x51, 0x49, 0x46}, // 2
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // 3
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // 4
    {0x27, 0x45, 0x45, 0x45, 0x39}, // 5
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // 6
    {0x01, 0x71, 0x09, 0x05, 0x03}, // 7
    {0x36, 0x49, 0x49, 0x49, 0x36}, // 8
    {0x06, 0x49, 0x49, 0x29, 0x1E}, // 9
    {0x00, 0x36, 0x36, 0x00, 0x00}, // :
    {0x00, 0x56, 0x36, 0x00, 0x00}, // ;
    {0x08, 0x14, 0x22, 0x41, 0x00}, // <
    {0x14, 0x14, 0x14, 0x14, 0x14}, // =
    {0x00, 0x41, 0x22, 0x14, 0x08}, // >
    {0x02, 0x01, 0x51, 0x09, 0x06}, // ?
    {0x32, 0x49, 0x79, 0x41, 0x3E}, // @
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, // A
    {0x7F, 0x49, 0x49, 0x49, 0x36}, // B
    {0x3E, 0x41, 0x41, 0x41, 0x22}, // C
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, // D
    {0x7F, 0x49, 0x49, 0x49, 0x41}, // E
    {0x7F, 0x09, 0x09, 0x09, 0x01}, // F
    {0x3E, 0x41, 0x49, 0x49, 0x7A}, // G
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, // H
    {0x00, 0x41, 0x7F, 0x41, 0x00}, // I
    {0x20, 0x40, 0x41, 0x3F, 0x01}, // J
    {0x7F, 0x08, 0x14, 0x22, 0x41}, // K
    {0x7F, 0x40, 0x40, 0x40, 0x40}, // L
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, // M
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, // N
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, // O
    {0x7F, 0x09, 0x09, 0x09, 0x06}, // P
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, // Q
    {0x7F, 0x09, 0x19, 0x29, 0x46}, // R
    {0x46, 0x49, 0x49, 0x49, 0x31}, // S
    {0x01, 0x01, 0x7F, 0x01, 0x01}, // T
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, // U
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, // V
    {0x3F, 0x40, 0x38, 0x40, 0x3F}, // W
    {0x63, 0x14, 0x08, 0x14, 0x63}, // X
    {0x07, 0x08, 0x70, 0x08, 0x07}, // Y
    {0x61, 0x51, 0x49, 0x45, 0x43}  // Z
};

static inline uint16_t* getRenderBuffer(void) {
    return pingPongBuffer[activeBufIdx];
}

static inline void flushAndSwapLineBuffer(uint16_t pixelCount) {
    // 1. Wait for preceding DMA scanline transfer to complete
    waitForDisplayDma();

    // 2. Start asynchronous DMA transfer for the active buffer
    startDisplayDmaTransfer(pingPongBuffer[activeBufIdx], pixelCount * 2);

    // 3. Swap active buffer so CPU can work on the alternate buffer
    activeBufIdx ^= 1;
}

void drawRect(int16_t x, int16_t y, uint16_t width, uint16_t height, uint16_t color) {
    if (x >= DISPLAY_WIDTH || y >= DISPLAY_HEIGHT || x + width <= 0 || y + height <= 0) return;

    int16_t x0 = (x < 0) ? 0 : x;
    int16_t y0 = (y < 0) ? 0 : y;
    int16_t x1 = (x + width > DISPLAY_WIDTH) ? DISPLAY_WIDTH - 1 : x + width - 1;
    int16_t y1 = (y + height > DISPLAY_HEIGHT) ? DISPLAY_HEIGHT - 1 : y + height - 1;
    uint16_t drawW = x1 - x0 + 1;

    uint16_t byteSwappedColor = (color >> 8) | (color << 8);

    // Pre-fill both line buffers once; eliminates per-row CPU write loops
    for (uint16_t i = 0; i < drawW; i++) {
        pingPongBuffer[0][i] = byteSwappedColor;
        pingPongBuffer[1][i] = byteSwappedColor;
    }

    setDisplayWindow((uint16_t)x0, (uint16_t)y0, (uint16_t)x1, (uint16_t)y1);
    startDisplayData();

    for (int16_t row = y0; row <= y1; row++) {
        flushAndSwapLineBuffer(drawW);
    }

    endDisplayData();
}

void drawSpriteScaled(int16_t x, int16_t y, uint16_t width, uint16_t height, uint8_t scale, const uint16_t* pixelData) {
    if (scale == 0) scale = 1;

    int16_t scaledW = width * scale;
    int16_t scaledH = height * scale;

    if (x >= DISPLAY_WIDTH || y >= DISPLAY_HEIGHT || (x + scaledW) <= 0 || (y + scaledH) <= 0) return;

    int16_t x0 = (x < 0) ? 0 : x;
    int16_t y0 = (y < 0) ? 0 : y;
    int16_t x1 = ((x + scaledW) > DISPLAY_WIDTH) ? DISPLAY_WIDTH - 1 : (x + scaledW - 1);
    int16_t y1 = ((y + scaledH) > DISPLAY_HEIGHT) ? DISPLAY_HEIGHT - 1 : (y + scaledH - 1);

    setDisplayWindow((uint16_t)x0, (uint16_t)y0, (uint16_t)x1, (uint16_t)y1);
    startDisplayData();

    int16_t drawW = x1 - x0 + 1;

    for (int16_t sy = y0; sy <= y1; sy++) {
        uint16_t srcY = (scale == 2) ? ((sy - y) >> 1) : ((sy - y) / scale);
        uint16_t rowOffset = srcY * width;
        uint16_t bufIdx = 0;

        uint16_t* renderBuf = getRenderBuffer();

        for (int16_t sx = x0; sx <= x1; sx++) {
            uint16_t srcX = (scale == 2) ? ((sx - x) >> 1) : ((sx - x) / scale);
            uint16_t color = pixelData[rowOffset + srcX];
            if (color == COLOR_TRANSPARENT) color = COLOR_BLACK;

            renderBuf[bufIdx++] = (color >> 8) | (color << 8);
        }

        flushAndSwapLineBuffer(drawW);
    }

    endDisplayData();
}

void drawSprite(int16_t x, int16_t y, uint16_t width, uint16_t height, const uint16_t* pixelData) {
    drawSpriteScaled(x, y, width, height, 1, pixelData);
}

void drawChar(int16_t x, int16_t y, char c, uint16_t color, uint8_t scale) {
    if (scale == 0) scale = 1;
    if (c >= 'a' && c <= 'z') c -= 32; // Fold lowercase to uppercase font glyphs
    if (c < ' ' || c > 'Z') c = '?';

    uint8_t idx = c - ' ';

    // Batch horizontal pixel spans per font row to eliminate single-pixel draw commands
    for (uint8_t row = 0; row < 7; row++) {
        int8_t startCol = -1;
        uint8_t spanLen = 0;

        for (uint8_t col = 0; col < 5; col++) {
            bool bitSet = (font5x7[idx][col] & (1 << row)) != 0;
            if (bitSet) {
                if (startCol == -1) {
                    startCol = col;
                    spanLen = 1;
                } else {
                    spanLen++;
                }
            } else {
                if (startCol != -1) {
                    drawRect(x + startCol * scale, y + row * scale, spanLen * scale, scale, color);
                    startCol = -1;
                    spanLen = 0;
                }
            }
        }
        if (startCol != -1) {
            drawRect(x + startCol * scale, y + row * scale, spanLen * scale, scale, color);
        }
    }
}

void drawText(int16_t x, int16_t y, const char* text, uint16_t color, uint8_t scale) {
    if (!text) return;
    if (scale == 0) scale = 1;
    int16_t curX = x;
    while (*text) {
        drawChar(curX, y, *text, color, scale);
        curX += 6 * scale;
        text++;
    }
}