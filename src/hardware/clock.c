#include "clock.h"
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"

void initSystemClock(void) {
    // Voltage must settle before raising PLL_SYS.
    vreg_set_voltage(R3D_SYS_VOLTAGE);
    sleep_ms(10);

    set_sys_clock_khz(R3D_SYS_CLK_KHZ, true);

#if PICO_STDIO_USB
    stdio_init_all();
#endif
}

uint32_t getSystemClockKHz(void) {
    return (uint32_t)(clock_get_hz(clk_sys) / 1000);
}

uint32_t getPeriClockKHz(void) {
    return (uint32_t)(clock_get_hz(clk_peri) / 1000);
}
