#ifndef R3D_SPAN_H
#define R3D_SPAN_H

#include <stdint.h>
#include <stdbool.h>
#include "r3d_config.h"

// Per-scanline sorted, coalesced 1D occlusion lists replace a 16-bit Z-buffer.
// Front-to-back polygons subtract already-covered spans and only fill gaps,
// guaranteeing 1.00x overdraw and enabling early-out once all rows fill.
typedef struct {
    int16_t x0, x1; // inclusive screen columns
} R3dGap;

void r3dSpanReset(void);

// Writes up to maxOut uncovered gaps in [a, b] on scanline y and updates
// *cursor with the resume column for chunked iteration.
int16_t r3dSpanGaps(int16_t y, int16_t a, int16_t b, R3dGap* out,
                    int16_t maxOut, int16_t* cursor);

void r3dSpanInsert(int16_t y, int16_t a, int16_t b);
bool r3dSpanAllCovered(void);
bool r3dSpanRowsAllCovered(int16_t y0, int16_t y1);
int16_t r3dSpanLineCount(int16_t y);
int16_t r3dSpanLineSegments(int16_t y);
uint32_t r3dSpanCoveredPixels(void);
uint16_t r3dSpanSegmentsUsed(void);
uint16_t r3dSpanSegmentsTotal(void);

#endif // R3D_SPAN_H
