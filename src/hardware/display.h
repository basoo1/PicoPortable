#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdint.h>
#include <stdbool.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/dma.h"

#define DISPLAY_WIDTH  240
#define DISPLAY_HEIGHT 320

#define DISPLAY_DMA_SLOTS 4

#define COLOR_BLACK   0x0000
#define COLOR_WHITE   0xFFFF
#define COLOR_RED     0xF800
#define COLOR_GREEN   0x07E0
#define COLOR_BLUE    0x001F
#define COLOR_YELLOW  0xFFE0
#define COLOR_CYAN    0x07FF
#define COLOR_PURPLE  0x780F

void initDisplay(void);
void setDisplayWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
void fillDisplayScreen(uint16_t color);

// Raises or lowers the SPI1 baud rate at runtime; returns the achieved rate.
uint32_t displaySetSpiClock(uint32_t hz);

// Asynchronous DMA and SPI Control Helpers
void startDisplayData(void);
void startDisplayDmaTransfer(const void* data, uint32_t numBytes);
void waitForDisplayDma(void);
void endDisplayData(void);

// Explicit slot control (3D streaming pipeline).
void startDisplayDmaTransferSlot(uint8_t slot, const void* data, uint32_t numBytes);
bool displayDmaSlotBusy(uint8_t slot);
void waitDisplayDmaSlot(uint8_t slot);

#endif // DISPLAY_H