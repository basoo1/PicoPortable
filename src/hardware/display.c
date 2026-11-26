#include "display.h"
#include "hardware/dma.h"

// SPI1 Hardware Configuration Pins
#define SPI_PORT spi1
#define PIN_SCK  10
#define PIN_MOSI 11
#define PIN_CS   18
#define PIN_RST  17
#define PIN_DC   16

// A ring of DMA channels lets callers keep multiple scanlines in flight.
// The 3D presenter uses the explicit slot API; everyone else round-robins.
static int displayDmaChannels[DISPLAY_DMA_SLOTS];
static uint8_t nextDmaSlot;
static uint8_t lineBuffer[DISPLAY_WIDTH * 2];

static void sendDisplayCommand(uint8_t command) {
    gpio_put(PIN_DC, 0); // Low = Command
    gpio_put(PIN_CS, 0); // Select display
    spi_write_blocking(SPI_PORT, &command, 1);
    gpio_put(PIN_CS, 1); // Deselect display
}

static void sendDisplayData(uint8_t data) {
    gpio_put(PIN_DC, 1); // High = Data
    gpio_put(PIN_CS, 0); // Select display
    spi_write_blocking(SPI_PORT, &data, 1);
    gpio_put(PIN_CS, 1); // Deselect display
}

void setDisplayWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    // Column Address Set (0x2A)
    sendDisplayCommand(0x2A);
    sendDisplayData((uint8_t)(x0 >> 8));
    sendDisplayData((uint8_t)(x0 & 0xFF));
    sendDisplayData((uint8_t)(x1 >> 8));
    sendDisplayData((uint8_t)(x1 & 0xFF));

    // Page Address Set (0x2B)
    sendDisplayCommand(0x2B);
    sendDisplayData((uint8_t)(y0 >> 8));
    sendDisplayData((uint8_t)(y0 & 0xFF));
    sendDisplayData((uint8_t)(y1 >> 8));
    sendDisplayData((uint8_t)(y1 & 0xFF));

    // Memory Write (0x2C)
    sendDisplayCommand(0x2C);
}

void startDisplayData(void) {
    gpio_put(PIN_DC, 1); // High = Data mode
    gpio_put(PIN_CS, 0); // Low = Select display
}

void startDisplayDmaTransferSlot(uint8_t slot, const void* data, uint32_t numBytes) {
    // Wrap instead of silently dropping: a dropped transfer would freeze the
    // panel with the previous frame and no visible error.
    slot = (uint8_t)(slot % DISPLAY_DMA_SLOTS);
    dma_channel_transfer_from_buffer_now(
        displayDmaChannels[slot],
        data,
        numBytes
    );
}

void startDisplayDmaTransfer(const void* data, uint32_t numBytes) {
    uint8_t slot = nextDmaSlot;
    if (dma_channel_is_busy(displayDmaChannels[slot])) {
        // Never overwrite a scanline that is still being read by DMA.
        dma_channel_wait_for_finish_blocking(displayDmaChannels[slot]);
    }
    startDisplayDmaTransferSlot(slot, data, numBytes);
    nextDmaSlot = (uint8_t)((slot + 1) % DISPLAY_DMA_SLOTS);
}

bool displayDmaSlotBusy(uint8_t slot) {
    if (slot >= DISPLAY_DMA_SLOTS) return false;
    return dma_channel_is_busy(displayDmaChannels[slot]);
}

void waitDisplayDmaSlot(uint8_t slot) {
    if (slot >= DISPLAY_DMA_SLOTS) return;
    dma_channel_wait_for_finish_blocking(displayDmaChannels[slot]);
}

void waitForDisplayDma(void) {
    for (int i = 0; i < DISPLAY_DMA_SLOTS; i++) {
        if (dma_channel_is_busy(displayDmaChannels[i])) {
            dma_channel_wait_for_finish_blocking(displayDmaChannels[i]);
        }
    }
}

void endDisplayData(void) {
    waitForDisplayDma();
    while (spi_is_busy(SPI_PORT)) {
        tight_loop_contents();
    }
    gpio_put(PIN_CS, 1); // Deselect display
}

uint32_t displaySetSpiClock(uint32_t hz) {
    return spi_set_baudrate(SPI_PORT, hz);
}

void fillDisplayScreen(uint16_t color) {
    setDisplayWindow(0, 0, DISPLAY_WIDTH - 1, DISPLAY_HEIGHT - 1);

    // Prepare line buffer with big-endian RGB565 byte order
    uint8_t highByte = (uint8_t)(color >> 8);
    uint8_t lowByte  = (uint8_t)(color & 0xFF);
    for (int i = 0; i < DISPLAY_WIDTH; i++) {
        lineBuffer[i * 2]     = highByte;
        lineBuffer[i * 2 + 1] = lowByte;
    }

    startDisplayData();

    for (int y = 0; y < DISPLAY_HEIGHT; y++) {
        startDisplayDmaTransfer(lineBuffer, DISPLAY_WIDTH * 2);
        waitForDisplayDma();
    }

    endDisplayData();
}

void initDisplay(void) {
    // 1. Initialize Control Pins
    gpio_init(PIN_CS);
    gpio_set_dir(PIN_CS, GPIO_OUT);
    gpio_put(PIN_CS, 1);

    gpio_init(PIN_DC);
    gpio_set_dir(PIN_DC, GPIO_OUT);
    gpio_put(PIN_DC, 0);

    gpio_init(PIN_RST);
    gpio_set_dir(PIN_RST, GPIO_OUT);
    gpio_put(PIN_RST, 1);

    // 2. Initialize SPI1 at 30 MHz (rock-solid bring-up; the 3D engine raises
    //    this at runtime through displaySetSpiClock()).
    spi_init(SPI_PORT, 30 * 1000 * 1000);
    gpio_set_function(PIN_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_MOSI, GPIO_FUNC_SPI);

    // 3. Configure the DMA channel ring
    for (int i = 0; i < DISPLAY_DMA_SLOTS; i++) {
        displayDmaChannels[i] = (int)dma_claim_unused_channel(true);
        dma_channel_config cfg = dma_channel_get_default_config(displayDmaChannels[i]);
        channel_config_set_transfer_data_size(&cfg, DMA_SIZE_8);
        channel_config_set_read_increment(&cfg, true);
        channel_config_set_write_increment(&cfg, false);
        channel_config_set_dreq(&cfg, spi_get_dreq(SPI_PORT, true));
        channel_config_set_chain_to(&cfg, displayDmaChannels[i]); // Chain to self = chaining disabled
        dma_channel_set_config(displayDmaChannels[i], &cfg, false);
        dma_channel_set_write_addr(displayDmaChannels[i], &spi_get_hw(SPI_PORT)->dr, false);
    }
    nextDmaSlot = 0;

    // 4. Reset Pulse
    gpio_put(PIN_RST, 0);
    sleep_ms(20);
    gpio_put(PIN_RST, 1);
    sleep_ms(150);

    // 5. Clean Factory Initialization Sequence
    sendDisplayCommand(0x01); // Software Reset
    sleep_ms(100);

    sendDisplayCommand(0x3A); // Pixel Format Set
    sendDisplayData(0x55);    // 16-bit color (RGB565)

    sendDisplayCommand(0x36); // Memory Access Control
    sendDisplayData(0x88);    // Portrait mode

    sendDisplayCommand(0x11); // Exit Sleep
    sleep_ms(120);

    sendDisplayCommand(0x29); // Display ON
    sleep_ms(20);
}