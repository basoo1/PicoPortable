#ifndef R3D_MATH_H
#define R3D_MATH_H

#include <stdint.h>
#include <stdbool.h>
#include "r3d_types.h"

#define R3D_ANGLE_FULL 65536
#define R3D_DEG(d) ((uint16_t)(((int32_t)(d) * 65536) / 360))

// Builds the 1024-entry quarter-wave Q1.14 sine table (2 KB RAM).
void r3dMathInit(void);

int16_t r3dSin(uint16_t angle);
static inline int16_t r3dCos(uint16_t angle) {
    return r3dSin((uint16_t)(angle + (R3D_ANGLE_FULL / 4)));
}

// Row-major 3x3 rotation matrix in Q1.14.
typedef struct {
    int16_t m[9];
} R3dMat3;

// Builds the world->camera view matrix (rows = right, up, forward).
void r3dMat3View(R3dMat3* out, uint16_t yaw, uint16_t pitch, uint16_t roll);
void r3dMat3Mul(R3dMat3* out, const R3dMat3* a, const R3dMat3* b);

static inline int32_t r3dAbs32(int32_t v) { return v < 0 ? -v : v; }
static inline int32_t r3dClamp32(int32_t v, int32_t lo, int32_t hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}
static inline int16_t r3dClamp16(int16_t v, int16_t lo, int16_t hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

#endif // R3D_MATH_H
