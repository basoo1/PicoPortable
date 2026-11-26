#ifndef FLASH_STORE_H
#define FLASH_STORE_H

#include <stdint.h>
#include <stdbool.h>

#define SAVE_MAGIC          0x5049434F  // "PICO"
#define SAVE_VERSION        1
#define MAX_SAVED_GAMES     8

typedef struct {
    uint32_t gameId;
    uint32_t highScore;
    uint32_t customData;
} GameSaveSlot;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t checksum;
    uint8_t volume;
    uint8_t brightness;
    uint8_t reserved[2];
    GameSaveSlot games[MAX_SAVED_GAMES];
} SystemSaveData;

void flashStoreInit(void);
bool flashStoreLoad(void);
bool flashStoreSave(void);
uint32_t flashStoreGetHighScore(uint32_t gameId);
void flashStoreSaveHighScore(uint32_t gameId, uint32_t newScore);
SystemSaveData* flashStoreGetSystemData(void);

#endif // FLASH_STORE_H