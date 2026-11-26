#include <string.h>
#include "r3d_framebuf.h"
#include "r3d_hw.h"
#include "hardware/display.h"
#include "engine/graphics.h"

static uint8_t frameBuf[R3D_FRAME_BUFFERS][R3D_FRAME_PIXELS];
static uint8_t renderIdx;      // buffer being rasterized by core 0
static volatile uint32_t presentUs;   // last streamed frame, µs (HUD PRES)
#if R3D_FRAME_BUFFERS > 1
static uint8_t busyBuf[R3D_FRAME_BUFFERS];
static void r3dDualCoreInit(void);   // starts core 1 (defined with the handoff below)
#endif

// ---------------------------------------------------------------------------
// Palette generation
// ---------------------------------------------------------------------------
// 16 texture hues x 15 brightness levels fill palette entries 0..239.
// Entries 240..247 are dedicated UI colors, 248..255 are spare bright hues.
static const uint8_t baseColors[16][3] = {
    {   0,   0,   0 },  //  0 void / outline
    {  46,  38,  34 },  //  1 darkest brown
    { 107,  74,  43 },  //  2 wood / dirt
    { 139,  90,  43 },  //  3 light wood / sand
    {  60,  68,  80 },  //  4 dark slate
    {  94, 102, 114 },  //  5 slate / stone
    { 148, 156, 168 },  //  6 light stone
    { 232, 232, 224 },  //  7 off-white marble
    { 132,  28,  24 },  //  8 brick red
    { 176,  76,  32 },  //  9 copper / rust
    { 208, 168,  48 },  // 10 gold
    {  48,  88,  44 },  // 11 moss green
    {  84, 136,  64 },  // 12 leaf green
    {  32,  60,  96 },  // 13 deep blue
    {  64, 104, 152 },  // 14 mid blue
    { 112, 168, 208 },  // 15 ice blue
};

// Brightness ramp (x/255) for shading bands 0..14 — a mild gamma curve so the
// dark bands keep some separation instead of collapsing to black.
static const uint8_t shadeRamp[15] = {
    28, 36, 46, 56, 68, 80, 92, 104, 118, 132, 146, 162, 178, 197, 220
};

// Dedicated UI colors (entries 240..247).
static const uint8_t uiColors[8][3] = {
    { 255, 255, 255 },  // white
    {   8,   8,  12 },  // black
    { 224,  48,  40 },  // red
    {  72, 224,  88 },  // green
    { 240, 216,  64 },  // yellow
    {  80, 224, 232 },  // cyan
    { 232,  80, 216 },  // magenta
    { 168, 168, 176 },  // gray
};

static uint16_t palette[256];
static uint16_t lutSwapped[256];   // palette pre-swapped for SPI (big-endian)

static inline uint16_t packRGB565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

static inline uint16_t swap16(uint16_t v) {
    return (uint16_t)((v >> 8) | (v << 8));
}

void r3dPresentInit(void) {
    for (int band = 0; band < 15; band++) {
        uint32_t scale = shadeRamp[band];
        for (int c = 0; c < 16; c++) {
            uint8_t r = (uint8_t)((baseColors[c][0] * scale) / 255);
            uint8_t g = (uint8_t)((baseColors[c][1] * scale) / 255);
            uint8_t b = (uint8_t)((baseColors[c][2] * scale) / 255);
            palette[band * 16 + c] = packRGB565(r, g, b);
        }
    }
    for (int i = 0; i < 8; i++) {
        palette[R3D_UI_BASE + i] = packRGB565(uiColors[i][0], uiColors[i][1], uiColors[i][2]);
    }
    for (int i = 0; i < 8; i++) {
        // 248..255: spare bright hues (colors 8..15 of the top band).
        uint8_t r = (uint8_t)((baseColors[8 + i][0] * shadeRamp[14]) / 255);
        uint8_t g = (uint8_t)((baseColors[8 + i][1] * shadeRamp[14]) / 255);
        uint8_t b = (uint8_t)((baseColors[8 + i][2] * shadeRamp[14]) / 255);
        palette[248 + i] = packRGB565(r, g, b);
    }
    for (int i = 0; i < 256; i++) {
        lutSwapped[i] = swap16(palette[i]);
    }
    for (int i = 0; i < R3D_FRAME_BUFFERS; i++) {
#if R3D_FRAME_BUFFERS > 1
        busyBuf[i] = 0;
#endif
    }
    renderIdx = 0;
#if R3D_FRAME_BUFFERS > 1
    r3dDualCoreInit();   // core 1 becomes the SPI streaming engine
#endif
}

const uint16_t* r3dPaletteRGB565(void) {
    return palette;
}

// ---------------------------------------------------------------------------
// Render target handoff
// ---------------------------------------------------------------------------
#if R3D_FRAME_BUFFERS > 1
#include "pico/multicore.h"
#include "hardware/structs/sio.h"

#define R3D_DONE_TOKEN 1

static uint8_t pushedOrder[R3D_FRAME_BUFFERS];
static uint8_t pushedHead;
static uint8_t pushedCount;
static bool core1Started;

// Full memory barrier for the FIFO handoff: the SIO FIFO does not order
// ordinary SRAM accesses (RP2040 has no caches, but the compiler and the
// store path still need a formal ordering point).
#define r3dDualCoreBarrier() __asm volatile ("dmb sy" ::: "memory")

// SRAM-resident FIFO pop. Between frames core 1 parks *in SRAM* inside this
// loop — that is what makes flash operations on core 0 safe while the engine
// is idle (flash erase/program disables XIP for the whole chip, so any core
// executing from flash would crash).
static uint32_t __not_in_flash_func(r3dFifoPopBlocking)(void) {
    while (!multicore_fifo_rvalid()) {
        tight_loop_contents();
    }
    return sio_hw->fifo_rd;
}

// Core 1: pop a render target, expand + stream it, signal completion.
static void r3dCore1Entry(void) {
    while (true) {
        uint32_t msg = r3dFifoPopBlocking();
        const uint8_t* src = (const uint8_t*)msg;
        r3dDualCoreBarrier();   // order the pop before reading the framebuffer

        uint64_t t0 = time_us_64();
        r3dPresentSource(src);
        while (r3dPresentStep()) {
            tight_loop_contents();
        }
        presentUs = (uint32_t)(time_us_64() - t0);

        r3dDualCoreBarrier();   // all pixels streamed before the DONE token
        multicore_fifo_push_blocking(R3D_DONE_TOKEN);
    }
}

static void r3dDualCoreInit(void) {
    pushedHead = 0;
    pushedCount = 0;
    if (!core1Started) {
        // Launch exactly once: later game entries reuse the parked worker
        // (relaunching would reset core 1 mid-FIFO-protocol).
        core1Started = true;
        multicore_launch_core1(r3dCore1Entry);
    }
}
#endif

#if R3D_FRAME_BUFFERS > 1
// Pop one completion token and mark its buffer free (tokens return in push
// order, so the head of `pushedOrder` is always the token's buffer).
static void r3dDualCoreRetireOne(void) {
    (void)r3dFifoPopBlocking();
    r3dDualCoreBarrier();
    busyBuf[pushedOrder[pushedHead]] = 0;
    pushedHead = (uint8_t)((pushedHead + 1) % R3D_FRAME_BUFFERS);
    pushedCount--;
}
#endif

uint8_t* r3dTargetAcquire(void) {
#if R3D_FRAME_BUFFERS > 1
    // Wait until the buffer we are about to rasterize is no longer being
    // streamed by core 1.
    while (busyBuf[renderIdx]) {
        r3dDualCoreRetireOne();
    }
#endif
    return frameBuf[renderIdx];
}

void r3dTargetCommit(void) {
#if R3D_FRAME_BUFFERS > 1
    busyBuf[renderIdx] = 1;
    pushedOrder[(pushedHead + pushedCount) % R3D_FRAME_BUFFERS] = renderIdx;
    pushedCount++;
    r3dDualCoreBarrier();   // framebuffer stores visible before the handoff
    multicore_fifo_push_blocking((uint32_t)(uintptr_t)frameBuf[renderIdx]);
    renderIdx = (uint8_t)((renderIdx + 1) % R3D_FRAME_BUFFERS);
#else
    r3dPresentSource(frameBuf[renderIdx]);
#endif
}

void r3dPresentDrain(void) {
#if R3D_FRAME_BUFFERS > 1
    // Wait for every committed frame to finish streaming; afterwards core 1 is
    // parked in SRAM and the SPI bus is owned by core 0 again. MUST be called
    // before the game hands the display back (clock changes, 2D repaints).
    while (pushedCount > 0) {
        r3dDualCoreRetireOne();
    }
#endif
}

// ---------------------------------------------------------------------------
// Streaming state machine: scanline LUT expansion + DMA
// ---------------------------------------------------------------------------
// ONE scanline DMA is kept in flight at a time — deliberately.
// All display slots are paced by the same SPI1_TX DREQ, and the DMA arbiter
// services one transfer per DREQ assertion: multiple channels waiting on a
// shared DREQ have their byte streams interleaved, which scrambles the image.
// Serializing costs nothing measurable because the CPU expands line N+1 while
// line N is still transmitting; kicking the next transfer immediately after
// the previous one completes leaves the 8-byte SPI FIFO never empty.
static const uint8_t* presentSrc;
static int16_t presentLine;      // next scanline to expand + kick
static int16_t inFlightLine;     // scanline currently on the wire (-1 = none)
static bool presentActive;
static uint16_t lineBuf[R3D_LINE_BUFFERS][R3D_VIEW_W];

// Invariants the presenter relies on (checked at compile time).
_Static_assert(R3D_LINE_BUFFERS >= 2,
               "r3d presenter needs >= 2 scanline buffers for expand-ahead");
_Static_assert(R3D_LINE_BUFFERS <= DISPLAY_DMA_SLOTS,
               "R3D_LINE_BUFFERS must not exceed the display DMA slot ring");

static inline uint8_t lineSlot(int16_t line) {
    return (uint8_t)(line % R3D_LINE_BUFFERS);
}

// Called by commit (single core) or core 1 (dual core) to start a frame.
void r3dPresentSource(const uint8_t* src) {
    presentSrc = src;
    presentLine = 0;
    inFlightLine = -1;
    presentActive = true;
}

// Expand one 240-pixel palette scanline to big-endian RGB565.
// ~4 cycles/pixel on Cortex-M0+; kept in SRAM to avoid XIP stalls.
static void __not_in_flash_func(r3dExpandLine)(uint16_t* __restrict dst,
                                                const uint8_t* __restrict src) {
    for (int i = 0; i < R3D_VIEW_W; i++) {
        dst[i] = lutSwapped[src[i]];
    }
}

bool r3dPresentStep(void) {
    if (!presentActive) return false;

    if (presentLine == 0) {
        setDisplayWindow(0, 0, R3D_VIEW_W - 1, R3D_VIEW_H - 1);
        startDisplayData();
    }
    if (presentLine >= R3D_VIEW_H) {
        // Retire the last scanline and close the frame (CS high).
        if (inFlightLine >= 0) {
            waitDisplayDmaSlot(lineSlot(inFlightLine));
            inFlightLine = -1;
        }
        endDisplayData();
        presentActive = false;
        return false;
    }

    uint8_t slot = lineSlot(presentLine);

    // Expand ahead: this buffer's previous transfer (R3D_LINE_BUFFERS lines
    // ago) is long finished because only one transfer ever runs at a time.
    r3dExpandLine(lineBuf[slot], presentSrc + (int32_t)presentLine * R3D_VIEW_W);

    // Retire the previous line, then kick this one right away — the SPI FIFO
    // still holds the tail of the retired line, so the bus never idles.
    if (inFlightLine >= 0) {
        waitDisplayDmaSlot(lineSlot(inFlightLine));
        inFlightLine = -1;
    }
    startDisplayDmaTransferSlot(slot, lineBuf[slot], R3D_VIEW_W * 2);
    inFlightLine = presentLine;

    presentLine++;
    return true;
}

void r3dPresentAll(void) {
#if R3D_FRAME_BUFFERS > 1
    // Core 1 streams asynchronously; core 0 must not touch the pipeline.
#else
    uint64_t t0 = time_us_64();
    while (r3dPresentStep()) {
        // line-by-line streaming
    }
    presentUs = (uint32_t)(time_us_64() - t0);
#endif
}

uint32_t r3dPresentGetUs(void) {
    return presentUs;
}

// ---------------------------------------------------------------------------
// 8-bit drawing helpers
// ---------------------------------------------------------------------------
void r3dFill8(uint8_t* target, uint8_t color) {
    memset(target, color, R3D_FRAME_PIXELS);
}

void r3dDrawRect8(uint8_t* target, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color) {
    if (x < 0) { w = (int16_t)(w + x); x = 0; }
    if (y < 0) { h = (int16_t)(h + y); y = 0; }
    if (x + w > R3D_VIEW_W) w = (int16_t)(R3D_VIEW_W - x);
    if (y + h > R3D_VIEW_H) h = (int16_t)(R3D_VIEW_H - y);
    if (w <= 0 || h <= 0) return;

    for (int16_t row = 0; row < h; row++) {
        memset(target + (int32_t)(y + row) * R3D_VIEW_W + x, color, (size_t)w);
    }
}

void r3dDrawText8(uint8_t* target, int16_t x, int16_t y, const char* text,
                  uint8_t color, uint8_t scale) {
    if (!text) return;
    if (scale == 0) scale = 1;

    int16_t curX = x;
    while (*text) {
        char c = *text++;
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        if (c < ' ' || c > 'Z') c = '?';
        uint8_t idx = (uint8_t)(c - ' ');

        for (uint8_t row = 0; row < 7; row++) {
            for (uint8_t col = 0; col < 5; col++) {
                if (font5x7[idx][col] & (1 << row)) {
                    r3dDrawRect8(target, (int16_t)(curX + col * scale),
                                 (int16_t)(y + row * scale), scale, scale, color);
                }
            }
        }
        curX = (int16_t)(curX + 6 * scale);
    }
}
