#include "r3d_span.h"

typedef struct {
    int16_t x0, x1;
    int16_t next;
} SpanSeg;

#define SPAN_NONE ((int16_t)-1)

static SpanSeg pool[R3D_SPAN_POOL];
static int16_t heads[R3D_VIEW_H];
static int16_t lineCount[R3D_VIEW_H];
static int16_t freeHead;
static int16_t usedSegments;
static int16_t doneLines;
static bool allCovered;
static uint32_t coveredTotal;

static int16_t allocSeg(void) {
    if (freeHead == SPAN_NONE) return SPAN_NONE;
    int16_t s = freeHead;
    freeHead = pool[s].next;
    usedSegments++;
    return s;
}

static void freeSeg(int16_t s) {
    pool[s].next = freeHead;
    freeHead = s;
    usedSegments--;
}

void r3dSpanReset(void) {
    for (int16_t i = 0; i < R3D_SPAN_POOL; i++) {
        pool[i].next = (int16_t)(i + 1);
    }
    pool[R3D_SPAN_POOL - 1].next = SPAN_NONE;
    freeHead = 0;
    usedSegments = 0;
    doneLines = 0;
    allCovered = false;
    coveredTotal = 0;

    for (int16_t y = 0; y < R3D_VIEW_H; y++) {
        heads[y] = SPAN_NONE;
        lineCount[y] = 0;
    }
}

int16_t r3dSpanGaps(int16_t y, int16_t a, int16_t b, R3dGap* out,
                    int16_t maxOut, int16_t* cursor) {
    int16_t n = 0;
    int16_t x = a;
    int16_t s = heads[y];

    while (s != SPAN_NONE && pool[s].x1 < x) {
        s = pool[s].next;
    }

    while (s != SPAN_NONE && n < maxOut && x <= b) {
        const SpanSeg* seg = &pool[s];
        if (seg->x0 > b) break;

        if (seg->x0 > x) {
            out[n].x0 = x;
            out[n].x1 = (int16_t)(seg->x0 - 1);
            n++;
        }
        if (seg->x1 >= x) x = (int16_t)(seg->x1 + 1);
        s = seg->next;
    }

    if (n < maxOut && x <= b) {
        out[n].x0 = x;
        out[n].x1 = b;
        n++;
        x = (int16_t)(b + 1);
    }

    *cursor = x;
    return n;
}

void r3dSpanInsert(int16_t y, int16_t a, int16_t b) {
    if (b < a) return;
    if (y < 0 || y >= R3D_VIEW_H) return;
    if (a < 0) a = 0;
    if (b >= R3D_VIEW_W) b = (int16_t)(R3D_VIEW_W - 1);

    int16_t prev = SPAN_NONE;
    int16_t s = heads[y];

    while (s != SPAN_NONE && pool[s].x1 < (int16_t)(a - 1)) {
        prev = s;
        s = pool[s].next;
    }

    // Coalesce overlapping and adjacent segments into a single union span.
    int32_t alreadyCovered = 0;
    while (s != SPAN_NONE && pool[s].x0 <= (int16_t)(b + 1)) {
        if (pool[s].x0 < a) a = pool[s].x0;
        if (pool[s].x1 > b) b = pool[s].x1;
        alreadyCovered += (int32_t)pool[s].x1 - pool[s].x0 + 1;
        int16_t dead = s;
        s = pool[s].next;
        freeSeg(dead);
    }

    int16_t seg = allocSeg();
    if (seg == SPAN_NONE) {
        // Pool exhausted: skip coverage registration rather than corrupting lists.
        return;
    }
    pool[seg].x0 = a;
    pool[seg].x1 = b;
    pool[seg].next = s;
    if (prev == SPAN_NONE) {
        heads[y] = seg;
    } else {
        pool[prev].next = seg;
    }

    int32_t newly = ((int32_t)b - a + 1) - alreadyCovered;
    if (newly > 0) {
        lineCount[y] = (int16_t)(lineCount[y] + newly);
        coveredTotal += (uint32_t)newly;
        if (lineCount[y] >= R3D_VIEW_W && !allCovered) {
            doneLines++;
            if (doneLines >= R3D_VIEW_H) {
                allCovered = true;
            }
        }
    }
}

bool r3dSpanAllCovered(void) {
    return allCovered;
}

bool r3dSpanRowsAllCovered(int16_t y0, int16_t y1) {
    if (y0 < 0) y0 = 0;
    if (y1 >= R3D_VIEW_H) y1 = (int16_t)(R3D_VIEW_H - 1);
    for (int16_t y = y0; y <= y1; y++) {
        if (lineCount[y] < R3D_VIEW_W) return false;
    }
    return true;
}

int16_t r3dSpanLineCount(int16_t y) {
    if (y < 0 || y >= R3D_VIEW_H) return 0;
    return lineCount[y];
}

int16_t r3dSpanLineSegments(int16_t y) {
    if (y < 0 || y >= R3D_VIEW_H) return 0;
    int16_t n = 0;
    for (int16_t s = heads[y]; s != SPAN_NONE; s = pool[s].next) n++;
    return n;
}

uint32_t r3dSpanCoveredPixels(void) {
    return coveredTotal;
}

uint16_t r3dSpanSegmentsUsed(void) {
    return (uint16_t)usedSegments;
}

uint16_t r3dSpanSegmentsTotal(void) {
    return R3D_SPAN_POOL;
}
