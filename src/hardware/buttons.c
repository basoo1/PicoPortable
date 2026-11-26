#include "buttons.h"

static const uint32_t buttonPins[buttonCount] = {
    3,  // buttonLeft  (GP3)
    6,  // buttonUp    (GP6)
    9,  // buttonRight (GP9)
    4,  // buttonDown  (GP4)
    14, // buttonA     (GP14)
    15  // buttonB     (GP15)
};

void initButtons(void) {
    for (int i = 0; i < buttonCount; i++) {
        uint32_t currentPin = buttonPins[i];
        gpio_init(currentPin);
        gpio_set_dir(currentPin, GPIO_IN);
        gpio_pull_up(currentPin);
    }
}

bool isButtonPressed(ConsoleButton button) {
    if (button >= buttonCount) {
        return false;
    }
    return !gpio_get(buttonPins[button]);
}

uint32_t getButtonPin(ConsoleButton button) {
    if (button >= buttonCount) {
        return 0;
    }
    return buttonPins[button];
}