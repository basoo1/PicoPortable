#include <stdio.h>
#include "main_menu.h"
#include "graphics.h"
#include "input_manager.h"

// Keep this list in the same order as the supervisor's game registry
// (see src/PicoPortable.c and simulator/src/sim_main.c).
#define MENU_OPTION_COUNT 2

static const char* menuOptions[MENU_OPTION_COUNT] = {
    "SPACE INVADERS",
    "CHIMERA 3D"
};

static int selectedIndex = 0;
static int prevSelectedIndex = -1;
static bool needsFullRedraw = true;

void mainMenuInit(void) {
    fillDisplayScreen(COLOR_BLACK);
    selectedIndex = 0;
    prevSelectedIndex = -1;
    needsFullRedraw = true;
}

int mainMenuUpdate(void) {
    // Navigate Up
    if (isButtonJustPressed(buttonUp)) {
        selectedIndex--;
        if (selectedIndex < 0) selectedIndex = MENU_OPTION_COUNT - 1;
    }

    // Navigate Down
    if (isButtonJustPressed(buttonDown)) {
        selectedIndex++;
        if (selectedIndex >= MENU_OPTION_COUNT) selectedIndex = 0;
    }

    // Select Option
    if (isButtonJustPressed(buttonA)) {
        return selectedIndex; // Trigger selected game or menu option
    }

    return -1; // Still navigating
}

void mainMenuRender(void) {
    if (needsFullRedraw) {
        needsFullRedraw = false;
        // Banner Header
        drawRect(0, 0, DISPLAY_WIDTH, 40, COLOR_PURPLE);
        drawText(28, 12, "PICO PORTABLE", COLOR_WHITE, 2);
        drawRect(0, 40, DISPLAY_WIDTH, 2, COLOR_WHITE);
    }

    // Only redraw menu items when selection moves
    if (selectedIndex != prevSelectedIndex) {
        prevSelectedIndex = selectedIndex;
        for (int i = 0; i < MENU_OPTION_COUNT; i++) {
            int yPos = 110 + (i * 35);
            
            if (i == selectedIndex) {
                // Active Item Highlight Box
                drawRect(15, yPos - 5, DISPLAY_WIDTH - 30, 24, COLOR_YELLOW);
                drawText(25, yPos, menuOptions[i], COLOR_BLACK, 2);
            } else {
                // Inactive Item
                drawRect(15, yPos - 5, DISPLAY_WIDTH - 30, 24, COLOR_BLACK);
                drawText(25, yPos, menuOptions[i], COLOR_WHITE, 2);
            }
        }
    }
}