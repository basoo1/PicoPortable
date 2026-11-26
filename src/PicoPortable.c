#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/clock.h"
#include "hardware/display.h"
#include "engine/graphics.h"
#include "engine/input_manager.h"
#include "engine/main_menu.h"
#include "engine/flash_store.h"
#include "games/space_invaders/space_invaders.h"
#include "games/chimera3d/chimera3d.h"

#define TARGET_FRAME_TIME_US 11111
#define DELTA_TIME           ((float)TARGET_FRAME_TIME_US / 1000000.0f)
#define QUIT_COMBO_MS        600

enum {
    STATE_MENU = 0,
    STATE_GAME
};

// Keep in the same order as menuOptions[] in main_menu.c.
static const Game* gameRegistry[] = {
    &spaceInvadersGame,
    &chimera3DGame
};
#define GAME_COUNT ((int)(sizeof(gameRegistry) / sizeof(gameRegistry[0])))

static int systemState = STATE_MENU;
static const Game* activeGame = 0;

int main(void) {
    initSystemClock();
    stdio_init_all();
    initDisplay();
    initInputManager();
    flashStoreInit();
    mainMenuInit();

    while (true) {
        uint64_t frameStart = time_us_64();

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

        uint64_t frameElapsed = time_us_64() - frameStart;
        if (frameElapsed < TARGET_FRAME_TIME_US) {
            sleep_us(TARGET_FRAME_TIME_US - frameElapsed);
        }
    }

    return 0;
}
