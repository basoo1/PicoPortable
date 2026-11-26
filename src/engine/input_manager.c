#include "input_manager.h"

static bool currentStates[buttonCount];
static bool previousStates[buttonCount];
static uint32_t comboStartTimestamp = 0;

void initInputManager(void) {
    initButtons();
    for (int i = 0; i < buttonCount; i++) {
        currentStates[i] = false;
        previousStates[i] = false;
    }
}

void updateInputManager(void) {
    for (int i = 0; i < buttonCount; i++) {
        previousStates[i] = currentStates[i];
        currentStates[i] = isButtonPressed((ConsoleButton)i);
    }
}

bool isButtonDown(ConsoleButton button) {
    if (button >= buttonCount) return false;
    return currentStates[button];
}

bool isButtonJustPressed(ConsoleButton button) {
    if (button >= buttonCount) return false;
    return currentStates[button] && !previousStates[button];
}

bool isQuitComboHeld(uint32_t targetDurationMs) {
    if (isButtonDown(buttonA) && isButtonDown(buttonB)) {
        if (comboStartTimestamp == 0) {
            comboStartTimestamp = to_ms_since_boot(get_absolute_time());
        } else {
            uint32_t elapsedTime = to_ms_since_boot(get_absolute_time()) - comboStartTimestamp;
            if (elapsedTime >= targetDurationMs) {
                comboStartTimestamp = 0;
                return true;
            }
        }
    } else {
        comboStartTimestamp = 0;
    }
    return false;
}