#ifndef R3D_TYPES_H
#define R3D_TYPES_H

#include <stdint.h>
#include <stdbool.h>
#include "r3d_config.h"

// Runtime math uses Q16.16 (65536 = 1.0); trig/matrices use Q1.14 so
// Q8.8 world deltas * Q1.14 stay within 32-bit registers on Cortex-M0+.
typedef int32_t r3d_fx_t;

#define R3D_FX_ONE 65536
#define R3D_FX(i) ((int32_t)(i) << 16)

typedef struct {
    int16_t x, y, z;
    uint8_t u, v;
} R3dVertex;

// Convex quad (or triangle with v[3] == v[2]), CCW winding from visible side.
typedef struct {
    uint16_t v[4];
    uint8_t tex;
    uint16_t atlasBase;
} R3dQuad;

typedef struct {
    R3dVertex verts[R3D_MAX_MODEL_VERTS];
    uint16_t vertCount;
    R3dQuad quads[R3D_MAX_MODEL_QUADS];
    uint16_t quadCount;
} R3dModel;

typedef struct {
    const R3dModel* model;
    int32_t x, y, z;   // Q16.16 world position
    uint16_t yaw;      // binary angle (65536 = full turn)
} R3dInstance;

typedef struct {
    const R3dVertex* verts;
    uint16_t vertCount;
    const R3dQuad* quads;
    uint16_t quadCount;
    const uint8_t* atlas;
    R3dInstance* instances;
    uint8_t instanceCount;
    uint8_t voidColor;
} R3dScene;

typedef struct {
    int32_t x, y, z;
    uint16_t yaw, pitch, roll;
} R3dCamera;

typedef struct {
    uint16_t polysTotal;
    uint16_t polysBackfaceCulled;
    uint16_t polysClipped;
    uint16_t polysRejected;
    uint16_t polysRejectedBBox;
    uint16_t polysRejectedFit;
    uint16_t polysRejectedDegenerate;
    uint16_t polysDrawn;
    uint16_t polysSkippedCovered;
    uint32_t rowsSkippedCovered;
    uint32_t perspPieces;
    uint32_t pixelsShaded;
    uint32_t pixelsCovered;
    uint16_t spanSegmentsUsed;
    uint16_t linesEarlyOut;
    uint32_t transformUs;
    uint32_t rasterUs;
    uint32_t frameUs;
} R3dFrameStats;

#endif // R3D_TYPES_H
