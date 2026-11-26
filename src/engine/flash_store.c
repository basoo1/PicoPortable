#include <string.h>
#include "pico/stdlib.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "flash_store.h"

#define FLASH_TARGET_OFFSET (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE)
#define FLASH_READ_PTR      ((const uint8_t *)(XIP_BASE + FLASH_TARGET_OFFSET))

static SystemSaveData globalSaveData;

static uint16_t calculateChecksum(const SystemSaveData* data) {
    uint16_t sum = 0;
    const uint8_t* bytes = (const uint8_t*)data;
    size_t offset = sizeof(data->magic) + sizeof(data->version) + sizeof(data->checksum);
    for (size_t i = offset; i < sizeof(SystemSaveData); i++) {
        sum += bytes[i];
    }
    return sum;
}

static void flashStoreResetDefaults(void) {
    memset(&globalSaveData, 0, sizeof(SystemSaveData));
    globalSaveData.magic = SAVE_MAGIC;
    globalSaveData.version = SAVE_VERSION;
    globalSaveData.volume = 80;
    globalSaveData.brightness = 100;
    globalSaveData.games[0].gameId = 1;
    globalSaveData.games[0].highScore = 0;
    globalSaveData.checksum = calculateChecksum(&globalSaveData);
}

bool flashStoreLoad(void) {
    memcpy(&globalSaveData, FLASH_READ_PTR, sizeof(SystemSaveData));
    if (globalSaveData.magic != SAVE_MAGIC || globalSaveData.version != SAVE_VERSION) {
        return false;
    }
    if (globalSaveData.checksum != calculateChecksum(&globalSaveData)) {
        return false;
    }
    return true;
}

bool flashStoreSave(void) {
    globalSaveData.magic = SAVE_MAGIC;
    globalSaveData.version = SAVE_VERSION;
    globalSaveData.checksum = calculateChecksum(&globalSaveData);

    uint8_t buffer[FLASH_SECTOR_SIZE];
    memset(buffer, 0xFF, FLASH_SECTOR_SIZE);
    memcpy(buffer, &globalSaveData, sizeof(SystemSaveData));

    uint32_t ints = save_and_disable_interrupts();
    flash_range_erase(FLASH_TARGET_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(FLASH_TARGET_OFFSET, buffer, FLASH_SECTOR_SIZE);
    restore_interrupts(ints);

    return true;
}

void flashStoreInit(void) {
    if (!flashStoreLoad()) {
        flashStoreResetDefaults();
        flashStoreSave();
    }
}

uint32_t flashStoreGetHighScore(uint32_t gameId) {
    for (int i = 0; i < MAX_SAVED_GAMES; i++) {
        if (globalSaveData.games[i].gameId == gameId) {
            return globalSaveData.games[i].highScore;
        }
    }
    return 0;
}

void flashStoreSaveHighScore(uint32_t gameId, uint32_t newScore) {
    int freeSlot = -1;
    for (int i = 0; i < MAX_SAVED_GAMES; i++) {
        if (globalSaveData.games[i].gameId == gameId) {
            if (newScore > globalSaveData.games[i].highScore) {
                globalSaveData.games[i].highScore = newScore;
                flashStoreSave();
            }
            return;
        }
        if (globalSaveData.games[i].gameId == 0 && freeSlot == -1) {
            freeSlot = i;
        }
    }
    if (freeSlot != -1) {
        globalSaveData.games[freeSlot].gameId = gameId;
        globalSaveData.games[freeSlot].highScore = newScore;
        flashStoreSave();
    }
}

SystemSaveData* flashStoreGetSystemData(void) {
    return &globalSaveData;
}