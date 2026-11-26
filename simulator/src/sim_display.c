#include <string.h>
#include "hardware/display.h"
#include "sim_platform.h"

static uint16_t winX0 = 0;
static uint16_t winY0 = 0;
static uint16_t winX1 = DISPLAY_WIDTH - 1;
static uint16_t winY1 = DISPLAY_HEIGHT - 1;

static uint16_t curX = 0;
static uint16_t curY = 0;

static uint16_t simScreen[DISPLAY_WIDTH * DISPLAY_HEIGHT];

void initDisplay(void) {
    memset(simScreen, 0, sizeof(simScreen));
    winX0 = 0;
    winY0 = 0;
    winX1 = DISPLAY_WIDTH - 1;
    winY1 = DISPLAY_HEIGHT - 1;
    curX = 0;
    curY = 0;
}

void setDisplayWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    if (x0 >= DISPLAY_WIDTH) x0 = DISPLAY_WIDTH - 1;
    if (y0 >= DISPLAY_HEIGHT) y0 = DISPLAY_HEIGHT - 1;
    if (x1 >= DISPLAY_WIDTH) x1 = DISPLAY_WIDTH - 1;
    if (y1 >= DISPLAY_HEIGHT) y1 = DISPLAY_HEIGHT - 1;

    winX0 = x0;
    winY0 = y0;
    winX1 = x1;
    winY1 = y1;

    curX = x0;
    curY = y0;
}

void startDisplayData(void) {
    // Mode switch on physical ILI9341; no-op in simulation
}

// --- DMA slot API (3D streaming pipeline) ---------------------------------
// The simulator has no real DMA: transfers commit synchronously, so slots are
// always "free" and every slot behaves like the default transfer.
void startDisplayDmaTransferSlot(uint8_t slot, const void* data, uint32_t numBytes) {
    (void)slot;
    startDisplayDmaTransfer(data, numBytes);
}

bool displayDmaSlotBusy(uint8_t slot) {
    (void)slot;
    return false;
}

void waitDisplayDmaSlot(uint8_t slot) {
    (void)slot;
}

uint32_t displaySetSpiClock(uint32_t hz) {
    return hz; // no SPI clock to manage on the host; report the request
}

void startDisplayDmaTransfer(const void* data, uint32_t numBytes) {
    if (!data || numBytes < 2) return;

    uint32_t pixelCount = numBytes / 2;
    const uint8_t* bytes = (const uint8_t*)data;

    for (uint32_t p = 0; p < pixelCount; p++) {
        // Un-swap big-endian bytes sent for SPI transmission
        uint16_t color = ((uint16_t)bytes[p * 2] << 8) | bytes[p * 2 + 1];

        if (curX < DISPLAY_WIDTH && curY < DISPLAY_HEIGHT) {
            simScreen[curY * DISPLAY_WIDTH + curX] = color;
        }

        curX++;
        if (curX > winX1) {
            curX = winX0;
            curY++;
            if (curY > winY1) {
                curY = winY0;
            }
        }
    }
}

void waitForDisplayDma(void) {
    // In simulation, DMA transfers are synchronous with host RAM
}

void endDisplayData(void) {
    // Transfer complete
}

void fillDisplayScreen(uint16_t color) {
    for (int i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++) {
        simScreen[i] = color;
    }
}

void simDisplayPresent(void) {
    simPlatformPresentRGB565(simScreen, DISPLAY_WIDTH, DISPLAY_HEIGHT);
}

const uint16_t* simDisplayGetFramebuffer(void) {
    return simScreen;
}

