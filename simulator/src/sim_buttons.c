#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdbool.h>
#include <stdint.h>
#include "hardware/buttons.h"

void initButtons(void) {
    // No hardware GPIO to initialize on desktop PC
}

bool isButtonPressed(ConsoleButton button) {
    switch (button) {
        case buttonLeft:
            return ((GetAsyncKeyState(VK_LEFT) & 0x8000) != 0) || ((GetAsyncKeyState('A') & 0x8000) != 0);
        case buttonRight:
            return ((GetAsyncKeyState(VK_RIGHT) & 0x8000) != 0) || ((GetAsyncKeyState('D') & 0x8000) != 0);
        case buttonUp:
            return ((GetAsyncKeyState(VK_UP) & 0x8000) != 0) || ((GetAsyncKeyState('W') & 0x8000) != 0);
        case buttonDown:
            return ((GetAsyncKeyState(VK_DOWN) & 0x8000) != 0) || ((GetAsyncKeyState('S') & 0x8000) != 0);
        case buttonA:
            return ((GetAsyncKeyState('Z') & 0x8000) != 0) || ((GetAsyncKeyState('J') & 0x8000) != 0) || ((GetAsyncKeyState(VK_SPACE) & 0x8000) != 0);
        case buttonB:
            return ((GetAsyncKeyState('X') & 0x8000) != 0) || ((GetAsyncKeyState('K') & 0x8000) != 0) || ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0);
        default:
            return false;
    }
}

uint32_t getButtonPin(ConsoleButton button) {
    return (uint32_t)button;
}

