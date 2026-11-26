#ifndef R3D_HW_H
#define R3D_HW_H

#include <stdint.h>
#include <stdbool.h>
#include "r3d_config.h"
#include "pico/stdlib.h"

#if !R3D_SIMULATOR
#include "hardware/divider.h"
#else
#ifndef __not_in_flash_func
#define __not_in_flash_func(f) f
#endif
#endif

// Batched signed 32/32 division backed by the RP2040 SIO 8-cycle divider.
// Only one division may be in flight per core; reading DIV_QUOTIENT without
// waiting for DIV_CSR.READY returns stale data, so always go through
// r3dDivResult(). The simulator path uses C truncating division (bit-exact).
typedef struct {
    int32_t num;
    int32_t den;
} r3d_div_t;

static inline void r3dDivBegin(r3d_div_t* d, int32_t num, int32_t den) {
    d->num = num;
    d->den = den;
#if R3D_SIO_DIVIDER && !R3D_SIMULATOR
    hw_divider_divmod_s32_start(num, den);
#endif
}

static inline int32_t r3dDivResult(const r3d_div_t* d) {
#if R3D_SIO_DIVIDER && !R3D_SIMULATOR
    (void)d;
    return hw_divider_s32_quotient_wait();
#else
    if (d->den == 0) {
        return (d->num < 0) ? INT32_MIN : INT32_MAX;
    }
    return d->num / d->den;
#endif
}

static inline int32_t r3dDivS32(int32_t num, int32_t den) {
    r3d_div_t d;
    r3dDivBegin(&d, num, den);
    return r3dDivResult(&d);
}

// Sanity check for the SIO divider handshake, shown on the 3D HUD.
static inline bool r3dDivSelfTest(void) {
    return r3dDivS32(1000000, 77) == 12987 &&
           r3dDivS32(-123456, 789) == -156 &&
           r3dDivS32(2000000000, 46341) == 43158;
}

#endif // R3D_HW_H
