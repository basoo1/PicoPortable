#ifndef SIM_PLATFORM_H
#define SIM_PLATFORM_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool simPlatformInit(const char* title, int displayWidth, int displayHeight, int scale);
void simPlatformShutdown(void);
void simPlatformPollEvents(void);
bool simPlatformShouldQuit(void);
void simPlatformPresentRGB565(const uint16_t* pixels, int width, int height);
void simPlatformSetWindowTitle(const char* title);
uint64_t simPlatformGetTimeUs(void);
void simPlatformSleepUs(uint64_t us);
void simPlatformSleepMs(uint32_t ms);

#ifdef __cplusplus
}
#endif

#endif // SIM_PLATFORM_H

