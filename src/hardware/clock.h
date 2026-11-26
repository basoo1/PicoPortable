#ifndef CLOCK_H
#define CLOCK_H

#include <stdint.h>

// Override at build time if a board needs a different operating point.
// CMakeLists.txt sets PICO_CLOCK_ADJUST_PERI_CLOCK_WITH_SYS_CLOCK=1 so
// clk_peri follows PLL_SYS instead of dropping back to the 48 MHz USB PLL.
#ifndef R3D_SYS_CLK_KHZ
#define R3D_SYS_CLK_KHZ 225000
#endif

#ifndef R3D_SYS_VOLTAGE
#define R3D_SYS_VOLTAGE VREG_VOLTAGE_1_20
#endif

void initSystemClock(void);
uint32_t getSystemClockKHz(void);
uint32_t getPeriClockKHz(void);

#endif // CLOCK_H
