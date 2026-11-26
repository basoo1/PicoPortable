#include <math.h>
#include "r3d_math.h"

// Quarter-wave Q1.14 sine table (1024 steps + guard entry for interpolation).
static int16_t sineTable[1026];

void r3dMathInit(void) {
    for (int i = 0; i <= 1024; i++) {
        double a = (double)i * (1.5707963267948966 / 1024.0);
        double s = sin(a) * 16384.0;
        int32_t v = (int32_t)(s + 0.5);
        if (v > 16384) v = 16384;
        sineTable[i] = (int16_t)v;
    }
    sineTable[1025] = 16384;
}

int16_t r3dSin(uint16_t angle) {
    uint16_t quadrant = (uint16_t)(angle >> 14);
    uint16_t t = (uint16_t)(angle & 16383);

    if (quadrant & 1) {
        t = (uint16_t)(16384 - t);
    }

    uint16_t idx = (uint16_t)(t >> 4);
    uint16_t frac = (uint16_t)(t & 15);

    int32_t a = sineTable[idx];
    int32_t b = sineTable[idx + 1];
    int32_t v = a + (((b - a) * (int32_t)frac) >> 4);

    if (quadrant & 2) v = -v;
    return (int16_t)v;
}

void r3dMat3Mul(R3dMat3* out, const R3dMat3* a, const R3dMat3* b) {
    R3dMat3 tmp;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            int32_t acc = (int32_t)a->m[r * 3 + 0] * b->m[0 * 3 + c]
                        + (int32_t)a->m[r * 3 + 1] * b->m[1 * 3 + c]
                        + (int32_t)a->m[r * 3 + 2] * b->m[2 * 3 + c];
            tmp.m[r * 3 + c] = (int16_t)((acc + 8192) >> 14);
        }
    }
    *out = tmp;
}

void r3dMat3View(R3dMat3* out, uint16_t yaw, uint16_t pitch, uint16_t roll) {
    int16_t cy = r3dCos(yaw),   sy = r3dSin(yaw);
    int16_t cp = r3dCos(pitch), sp = r3dSin(pitch);
    int16_t cr = r3dCos(roll),  sr = r3dSin(roll);

    // Intrinsic yaw -> pitch -> roll basis (positive pitch looks up).
    const R3dMat3 ry = {{ cy,    0,  sy,
                          0,     16384, 0,
                         -sy,    0,  cy }};
    const R3dMat3 rx = {{ 16384, 0,    0,
                          0,     cp,   sp,
                          0,    -sp,   cp }};
    const R3dMat3 rz = {{ cr,  -sr,   0,
                          sr,   cr,   0,
                          0,    0,    16384 }};

    R3dMat3 tmp, basis;
    r3dMat3Mul(&tmp, &rx, &rz);
    r3dMat3Mul(&basis, &ry, &tmp);

    // Transpose orthonormal basis into world->camera rows (right, up, forward).
    out->m[0] = basis.m[0]; out->m[1] = basis.m[3]; out->m[2] = basis.m[6];
    out->m[3] = basis.m[1]; out->m[4] = basis.m[4]; out->m[5] = basis.m[7];
    out->m[6] = basis.m[2]; out->m[7] = basis.m[5]; out->m[8] = basis.m[8];
}
