#ifndef INPUT_MANAGER_H
#define INPUT_MANAGER_H

#include <stdbool.h>
#include <stdint.h>
#include "hardware/buttons.h"

void initInputManager(void);
void updateInputManager(void);
bool isButtonDown(ConsoleButton button);
bool isButtonJustPressed(ConsoleButton button);
bool isQuitComboHeld(uint32_t targetDurationMs);

#endif // INPUT_MANAGER_H