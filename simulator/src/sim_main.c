#include <stdio.h>
#include <stdbool.h>
#include "pico/stdlib.h"
#include "hardware/display.h"
#include "hardware/buttons.h"
#include "engine/graphics.h"
#include "engine/input_manager.h"
#include "engine/main_menu.h"
#include "engine/flash_store.h"
#include "games/space_invaders/space_invaders.h"
#include "games/chimera3d/chimera3d.h"
#include "sim_platform.h"

extern void simDisplayPresent(void);

#define TARGET_FRAME_TIME_US 11111 // ~90 FPS target matching hardware
#define DELTA_TIME           ((float)TARGET_FRAME_TIME_US / 1000000.0f)
#define QUIT_COMBO_MS        600
#define SIM_SCALE            2     // 240x320 scaled 2x -> 480x640 window

enum {
    STATE_MENU = 0,
    STATE_GAME
};

// Game registry — MUST stay in the same order as the main menu options.
static const Game* gameRegistry[] = {
    &spaceInvadersGame,
    &chimera3DGame
};
#define GAME_COUNT ((int)(sizeof(gameRegistry) / sizeof(gameRegistry[0])))

static int systemState = STATE_MENU;
static const Game* activeGame = 0;

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    // Enable unbuffered stdout/stderr for immediate log output
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    printf("==================================================\n");
    printf("   PicoPortable Desktop PC Simulator (x86_64)   \n");
    printf("==================================================\n");
    printf(" Controls:\n");
    printf("   - D-Pad:        Arrow Keys or W, A, S, D\n");
    printf("   - A Button:     Z, J, or Space\n");
    printf("   - B Button:     X, K, or Escape\n");
    printf("   - Quit to Menu: Hold A + B (Z + X) for 0.6 s\n");
    printf(" Chimera 3D fly controls:\n");
    printf("   - Move: Up/Down  |  Strafe: A+Left/Right\n");
    printf("   - Rise: B+Up/Down |  Yaw: Left/Right\n");
    printf("   - Pitch: A+Up/Down | Roll: B+Left/Right\n");
    printf("==================================================\n\n");

    if (!simPlatformInit("PicoPortable Simulator (240x320 @ 2x)", DISPLAY_WIDTH, DISPLAY_HEIGHT, SIM_SCALE)) {
        fprintf(stderr, "Failed to initialize simulator platform window.\n");
        return 1;
    }

    stdio_init_all();
    initDisplay();
    initButtons();
    initInputManager();
    flashStoreInit();
    mainMenuInit();

    uint64_t lastFpsUpdateTime = time_us_64();
    uint32_t fpsFrameCounter = 0;
    uint64_t fpsTotalCpuUs = 0;

    while (!simPlatformShouldQuit()) {
        uint64_t frameStart = time_us_64();

        simPlatformPollEvents();
        updateInputManager();

        if (systemState == STATE_MENU) {
            int selection = mainMenuUpdate();
            if (selection >= 0 && selection < GAME_COUNT) {
                systemState = STATE_GAME;
                activeGame = gameRegistry[selection];
                activeGame->init();
            } else {
                mainMenuRender();
            }
        } else {
            activeGame->update(DELTA_TIME);
            activeGame->render();

            if (isQuitComboHeld(QUIT_COMBO_MS)) {
                activeGame->destroy();
                activeGame = 0;
                systemState = STATE_MENU;
                mainMenuInit();
            }
        }

        simDisplayPresent();

        uint64_t frameCpuElapsed = time_us_64() - frameStart;
        fpsFrameCounter++;
        fpsTotalCpuUs += frameCpuElapsed;

        // Update live stats in window title once per second
        uint64_t now = time_us_64();
        if (now - lastFpsUpdateTime >= 1000000) {
            float currentFps = (float)fpsFrameCounter * 1000000.0f / (float)(now - lastFpsUpdateTime);
            float avgCpuMs = (float)(fpsTotalCpuUs / fpsFrameCounter) / 1000.0f;
            char titleBuf[128];
            snprintf(titleBuf, sizeof(titleBuf), "PicoPortable Simulator | %.1f FPS | CPU: %.2f ms", currentFps, avgCpuMs);
            simPlatformSetWindowTitle(titleBuf);

            fpsFrameCounter = 0;
            fpsTotalCpuUs = 0;
            lastFpsUpdateTime = now;
        }

        // Dynamic frame limiter: Sleep only for remainder of 90 FPS budget
        uint64_t totalElapsed = time_us_64() - frameStart;
        if (totalElapsed < TARGET_FRAME_TIME_US) {
            sleep_us(TARGET_FRAME_TIME_US - totalElapsed);
        }
    }

    simPlatformShutdown();
    printf("[SIM] Simulator terminated cleanly.\n");
    return 0;
}

