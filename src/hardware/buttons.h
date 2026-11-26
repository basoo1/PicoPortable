#ifndef BUTTONS_H
#define BUTTONS_H

#include <stdbool.h>
#include <stdint.h>
#include "pico/stdlib.h"

typedef enum {
    buttonLeft = 0,
    buttonUp,
    buttonRight,
    buttonDown,
    buttonA,
    buttonB,
    buttonCount
} ConsoleButton;

void initButtons(void);
bool isButtonPressed(ConsoleButton button);
uint32_t getButtonPin(ConsoleButton button);

#endif // BUTTONS_H