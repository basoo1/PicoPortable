// Front-to-back 6-DoF polygonal rasterizer with 1D span occlusion (zero overdraw).
// Walls/objects draw nearest-first before floors/ceilings ("flats") so flats
// passing underneath standing geometry cannot claim their pixels.
#include <stdio.h>
#include <string.h>
#include "r3d.h"
#include "r3d_hw.h"
#include "r3d_math.h"
#include "r3d_span.h"

#define POLY_DYNAMIC 0x8000

typedef struct {
    int32_t key;      // min camera-space z (Q16.16)
    uint16_t src;     // static quad index, or POLY_DYNAMIC | inst<<6 | quad
    uint8_t flat;     // 1 = floor/ceiling surface (deferred to the flat pass)
} PolyItem;

typedef struct {      // camera space (Q16.16), u/v in Q16 texel units
    int32_t x, y, z;
    int32_t u, v;
} ClipVert;

typedef struct {      // projected screen space: integer pixels + Q12 texels
    int32_t x, y;
    int32_t u, v;
    int32_t z;        // camera-space depth (Q16.16) — perspective correction
} ScreenVert;

typedef struct {      // world space (Q16.16) + authored texel coords
    int32_t x, y, z;
    uint8_t u, v;
} WorldVert;

typedef struct {      // one polygon edge for scanline span generation
    int32_t x;        // x (Q16.16) at the current row center
    int32_t xStep;    // Q16.16 per scanline
    int16_t rowStart; // inclusive first active scanline
    int16_t rowEnd;   // inclusive last active scanline
} XEdge;

typedef struct { int32_t a, b, c, d; } ClipPlane;  // inside: d + a*x + b*y + c*z >= 0

// ---------------------------------------------------------------------------
// Engine state
// ---------------------------------------------------------------------------
static const R3dScene* gScene;
static R3dCamera gCamera;
static R3dMat3 gView;
static R3dFrameStats gStats;
static uint8_t* gTarget;

#define R3D_MAX_POLY_ITEMS (R3D_MAX_QUADS + R3D_MAX_INSTANCES * R3D_MAX_MODEL_QUADS)
static PolyItem gItems[R3D_MAX_POLY_ITEMS];
static WorldVert gDynVerts[R3D_MAX_INSTANCES][R3D_MAX_MODEL_VERTS];

// Near plane plus the four side planes of the frustum. The side planes bound
// the *projected* x/y to [-1, W/H+1], so after clipping every surviving
// vertex is known to land on (or a hair outside) the screen.
static const ClipPlane kPlanes[5] = {
    { 0, 0, 1, -R3D_NEAR_Q16 },          // near
    { R3D_FOCAL, 0, R3D_CX + 1, 0 },     // left
    { -R3D_FOCAL, 0, R3D_CX + 1, 0 },    // right
    { 0, -R3D_FOCAL, R3D_CY + 1, 0 },    // top
    { 0, R3D_FOCAL, R3D_CY + 1, 0 },     // bottom
};

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
// Linear interpolation of a camera-space attribute with a Q16 parameter.
// Kept overflow-safe for 32-bit registers: (b-a)/512 (rounded) * t / 128.
static inline int32_t lerpQ16(int32_t a, int32_t b, int32_t t) {
    if (t < 0) t = 0;
    if (t > 65535) t = 65535;
    int32_t d = ((b - a) + 256) >> 9;
    return a + ((d * t) >> 7);
}

static inline int32_t planeDist(const ClipPlane* p, const ClipVert* v) {
    return p->a * v->x + p->b * v->y + p->c * v->z + p->d;
}

// Clips a convex polygon against one plane (Sutherland–Hodgman step).
// Returns the number of vertices written to dst (0 when fully clipped).
static int clipAgainst(const ClipPlane* p, const ClipVert* src, int n, ClipVert* dst) {
    int m = 0;
    for (int i = 0; i < n; i++) {
        const ClipVert* a = &src[i];
        const ClipVert* b = &src[(i + 1 == n) ? 0 : i + 1];
        int32_t da = planeDist(p, a);
        int32_t db = planeDist(p, b);

        if (da >= 0) dst[m++] = *a;

        if ((da >= 0) != (db >= 0)) {
            // Scale the distances down so (d << 16) cannot overflow.
            int32_t mag = r3dAbs32(da);
            int32_t mb = r3dAbs32(db);
            if (mb > mag) mag = mb;
            int shift = 0;
            while (mag > 32767) { mag >>= 1; shift++; }
            int32_t daS = da >> shift;
            int32_t dbS = db >> shift;
            r3d_div_t div;
            // SIO divider: start, then interleave the first lerp setup.
            r3dDivBegin(&div, daS << 16, daS - dbS);
            int32_t t = r3dDivResult(&div);
            dst[m].x = lerpQ16(a->x, b->x, t);
            dst[m].y = lerpQ16(a->y, b->y, t);
            dst[m].z = lerpQ16(a->z, b->z, t);
            dst[m].u = lerpQ16(a->u, b->u, t);
            dst[m].v = lerpQ16(a->v, b->v, t);
            m++;
        }
    }
    return m;
}

// Perspective projection of one camera-space vertex.
//   q = (v << 8) / z  ->  screen = center + q * focal / 256
static inline void projectVert(const ClipVert* v, ScreenVert* out) {
    r3d_div_t div;
    r3dDivBegin(&div, v->x << 8, v->z);
    int32_t u12 = v->u >> 4;
    int32_t qx = r3dDivResult(&div);

    r3dDivBegin(&div, v->y << 8, v->z);
    int32_t v12 = v->v >> 4;
    int32_t qy = r3dDivResult(&div);

    out->x = R3D_CX + ((qx * R3D_FOCAL + 128) >> 8);
    out->y = R3D_CY - ((qy * R3D_FOCAL + 128) >> 8);
    out->u = u12;
    out->v = v12;
    out->z = v->z;
}

// Fits the affine texture planes u(x,y) and v(x,y) over screen pixels.
// Because the engine uses affine texture mapping, u and v are exact linear
// functions of (x, y) after projection — one fit per polygon replaces any
// per-edge attribute stepping.
static inline bool fitUV(const ScreenVert* s, int n, uint8_t tex,
                  int32_t* Au, int32_t* Bu, int32_t* Cu,
                  int32_t* Av, int32_t* Bv, int32_t* Cv) {
    (void)tex;
    int i1 = 1, i2 = 2;
    int32_t det = 0;
    for (; i2 < n; i1++, i2++) {
        int32_t x1 = s[i1].x - s[0].x, y1 = s[i1].y - s[0].y;
        int32_t x2 = s[i2].x - s[0].x, y2 = s[i2].y - s[0].y;
        det = x1 * y2 - x2 * y1;
        if (det != 0) break;
    }
    if (det == 0) return false;

    int32_t x1 = s[i1].x - s[0].x, y1 = s[i1].y - s[0].y;
    int32_t x2 = s[i2].x - s[0].x, y2 = s[i2].y - s[0].y;
    int32_t du1 = s[i1].u - s[0].u, du2 = s[i2].u - s[0].u;
    int32_t dv1 = s[i1].v - s[0].v, dv2 = s[i2].v - s[0].v;

    int32_t numAu = du1 * y2 - du2 * y1;   // |du| <= 2^20, |y| <= 2^10 -> 2^30
    int32_t numBu = du2 * x1 - du1 * x2;
    int32_t numAv = dv1 * y2 - dv2 * y1;
    int32_t numBv = dv2 * x1 - dv1 * x2;

    // SIO divider: one division at a time with the 32-bit clamps interleaved.
    *Au = r3dDivS32(numAu, det);
    *Au = r3dClamp32(*Au, -(1 << 20), 1 << 20);
    *Bu = r3dDivS32(numBu, det);
    *Bu = r3dClamp32(*Bu, -(1 << 20), 1 << 20);
    *Av = r3dDivS32(numAv, det);
    *Av = r3dClamp32(*Av, -(1 << 20), 1 << 20);
    *Bv = r3dDivS32(numBv, det);
    *Bv = r3dClamp32(*Bv, -(1 << 20), 1 << 20);

    *Cu = s[0].u - *Au * s[0].x - *Bu * s[0].y;
    *Cv = s[0].v - *Av * s[0].x - *Bv * s[0].y;
    return true;
}

#if R3D_PERSPECTIVE
// Perspective-correct attribute fits. For a planar polygon the quantities
//   s = u/z (scaled: (u12 << 14) / z),
//   t = v/z (same),
//   w = 1/z (scaled: 2^26 / z)
// are all affine functions of screen (x, y), so three plane fits replace the
// affine u,v fit. The sample scales are chosen so the coefficient divisions
// (numerator <= ~2^27, determinant >= 1) cannot truncate to zero for any
// on-screen polygon — a smaller scale collapses large quads to flat colors.
// Reconstruction: u12 = (s << 12) / w.
static bool fitPersp(const ScreenVert* sv, int n,
                     int32_t* As, int32_t* Bs, int32_t* Cs,
                     int32_t* At, int32_t* Bt, int32_t* Ct,
                     int32_t* Aw, int32_t* Bw, int32_t* Cw) {
    int i1 = 1, i2 = 2;
    int32_t det = 0;
    for (; i2 < n; i1++, i2++) {
        int32_t x1 = sv[i1].x - sv[0].x, y1 = sv[i1].y - sv[0].y;
        int32_t x2 = sv[i2].x - sv[0].x, y2 = sv[i2].y - sv[0].y;
        det = x1 * y2 - x2 * y1;
        if (det != 0) break;
    }
    if (det == 0) return false;

    int32_t x1 = sv[i1].x - sv[0].x, y1 = sv[i1].y - sv[0].y;
    int32_t x2 = sv[i2].x - sv[0].x, y2 = sv[i2].y - sv[0].y;

    // Sample s/t/w at three vertices (nine SIO divisions, batched).
    int32_t s0 = r3dDivS32(sv[0].u << 14, sv[0].z);
    int32_t t0 = r3dDivS32(sv[0].v << 14, sv[0].z);
    int32_t w0 = r3dDivS32(1 << 26, sv[0].z);
    int32_t s1 = r3dDivS32(sv[i1].u << 14, sv[i1].z);
    int32_t t1 = r3dDivS32(sv[i1].v << 14, sv[i1].z);
    int32_t w1 = r3dDivS32(1 << 26, sv[i1].z);
    int32_t s2 = r3dDivS32(sv[i2].u << 14, sv[i2].z);
    int32_t t2 = r3dDivS32(sv[i2].v << 14, sv[i2].z);
    int32_t w2 = r3dDivS32(1 << 26, sv[i2].z);

    int32_t ds1 = s1 - s0, ds2 = s2 - s0;
    int32_t dt1 = t1 - t0, dt2 = t2 - t0;
    int32_t dw1 = w1 - w0, dw2 = w2 - w0;

    *As = r3dDivS32(ds1 * y2 - ds2 * y1, det);
    *As = r3dClamp32(*As, -(1 << 20), 1 << 20);
    *Bs = r3dDivS32(ds2 * x1 - ds1 * x2, det);
    *Bs = r3dClamp32(*Bs, -(1 << 20), 1 << 20);
    *At = r3dDivS32(dt1 * y2 - dt2 * y1, det);
    *At = r3dClamp32(*At, -(1 << 20), 1 << 20);
    *Bt = r3dDivS32(dt2 * x1 - dt1 * x2, det);
    *Bt = r3dClamp32(*Bt, -(1 << 20), 1 << 20);
    *Aw = r3dDivS32(dw1 * y2 - dw2 * y1, det);
    *Aw = r3dClamp32(*Aw, -(1 << 20), 1 << 20);
    *Bw = r3dDivS32(dw2 * x1 - dw1 * x2, det);
    *Bw = r3dClamp32(*Bw, -(1 << 20), 1 << 20);

    *Cs = s0 - *As * sv[0].x - *Bs * sv[0].y;
    *Ct = t0 - *At * sv[0].x - *Bt * sv[0].y;
    *Cw = w0 - *Aw * sv[0].x - *Bw * sv[0].y;
    return true;
}
#endif // R3D_PERSPECTIVE

// Core pixel filler: walks one uncovered screen span, stepping the texture
// coordinates and writing palette indices (shade band | texel color).
static void __not_in_flash_func(fillSpan)(int16_t y, int16_t xa, int16_t xb,
                                          int32_t u, int32_t v, int32_t du, int32_t dv,
                                          uint8_t shade4, uint16_t atlasBase) {
    const uint8_t* atlas = gScene->atlas;
    uint8_t* dst = gTarget + (int32_t)y * R3D_VIEW_W + xa;
    int32_t n = (int32_t)xb - xa + 1;
    while (n--) {
        *dst++ = (uint8_t)(shade4 | atlas[atlasBase + ((v >> 6) & 0x3C0) + ((u >> 12) & 0x0F)]);
        u += du;
        v += dv;
    }
}

#if R3D_PERSPECTIVE
// Perspective-correct span filler: evaluates s/t/w at the span ends, then
// subdivides the span into pieces whose 1/z ratio is ≤ ~1.25 so that linear
// u,v stepping inside a piece has sub-texel error. UVs are clamped to the
// texel grid (the interior of a piece is linear, so the endpoints bound it —
// this also converts the old edge-wrap artifact into a clean clamp).
static void __not_in_flash_func(fillSpanPersp)(
        int16_t y, int16_t xa, int16_t xb,
        int32_t As, int32_t Bs, int32_t Cs,
        int32_t At, int32_t Bt, int32_t Ct,
        int32_t Aw, int32_t Bw, int32_t Cw,
        uint8_t shade4, uint16_t atlasBase) {
    int32_t wy = Bw * y + Cw;
    int32_t Wa = Aw * xa + wy;
    int32_t Wb = Aw * (int32_t)(xb + 1) + wy;
    if (Wa < 1) Wa = 1;
    if (Wb < 1) Wb = 1;

    // Piece count from the 1/z ratio (w is affine, extremes at the ends).
    int32_t wMax = Wa > Wb ? Wa : Wb;
    int32_t wMin = Wa < Wb ? Wa : Wb;
    int32_t pieces = (wMax * 4) / (wMin * 5) + 1;
    int32_t len = (int32_t)xb - (int32_t)xa + 1;
    if (pieces > len) pieces = len;
    if (pieces < 1) pieces = 1;

    int32_t sy = Bs * y + Cs;
    int32_t ty = Bt * y + Ct;
    for (int32_t k = 0; k < pieces; k++) {
        int32_t x0c = (int32_t)xa + (k * len) / pieces;
        int32_t x1n = (int32_t)xa + ((k + 1) * len) / pieces;   // exclusive end
        if (x1n <= x0c) continue;

        int32_t Sa = r3dClamp32(As * x0c + sy, -(1 << 18), 1 << 18);
        int32_t Sb = r3dClamp32(As * x1n + sy, -(1 << 18), 1 << 18);
        int32_t Ta = r3dClamp32(At * x0c + ty, -(1 << 18), 1 << 18);
        int32_t Tb = r3dClamp32(At * x1n + ty, -(1 << 18), 1 << 18);
        int32_t W0 = Aw * x0c + wy;
        int32_t W1 = Aw * x1n + wy;
        if (W0 < 1) W0 = 1;
        if (W1 < 1) W1 = 1;

        int32_t u0 = r3dDivS32(Sa << 12, W0);
        int32_t u1 = r3dDivS32(Sb << 12, W1);
        int32_t v0 = r3dDivS32(Ta << 12, W0);
        int32_t v1 = r3dDivS32(Tb << 12, W1);
        if (u0 < 0) u0 = 0; else if (u0 > 0xFFFF) u0 = 0xFFFF;
        if (u1 < 0) u1 = 0; else if (u1 > 0xFFFF) u1 = 0xFFFF;
        if (v0 < 0) v0 = 0; else if (v0 > 0xFFFF) v0 = 0xFFFF;
        if (v1 < 0) v1 = 0; else if (v1 > 0xFFFF) v1 = 0xFFFF;

        int32_t plen = x1n - x0c;
        int32_t du = r3dDivS32(u1 - u0, plen);
        int32_t dv = r3dDivS32(v1 - v0, plen);
        fillSpan(y, (int16_t)x0c, (int16_t)(x1n - 1),
                 u0, v0, du, dv, shade4, atlasBase);
        gStats.perspPieces++;
    }
}
#endif // R3D_PERSPECTIVE

// Rasterizes a projected convex polygon with 1D span occlusion.
static void rasterPoly(const ScreenVert* sv, int n, uint8_t shade, uint16_t atlasBase) {
    // -- bounding box / reject -------------------------------------------------
    int32_t minx = sv[0].x, maxx = sv[0].x, miny = sv[0].y, maxy = sv[0].y;
    for (int i = 1; i < n; i++) {
        if (sv[i].x < minx) minx = sv[i].x;
        if (sv[i].x > maxx) maxx = sv[i].x;
        if (sv[i].y < miny) miny = sv[i].y;
        if (sv[i].y > maxy) maxy = sv[i].y;
    }
    if (minx > R3D_VIEW_W - 1 || maxx < 0 || miny > R3D_VIEW_H - 1 || maxy < 0) {
        gStats.polysRejected++;
        gStats.polysRejectedBBox++;
        return;
    }
    int16_t y0 = (int16_t)r3dClamp32(miny, 0, R3D_VIEW_H - 1);
    int16_t y1 = (int16_t)r3dClamp32(maxy, 0, R3D_VIEW_H - 1);
    if (y0 > y1) {
        gStats.polysRejected++;
        gStats.polysRejectedBBox++;
        return;
    }

    // Coverage early-out: if every row of the polygon is already fully
    // covered no row can contribute a pixel, so skip the UV fit (4 divides),
    // the edge build and the whole row loop. Pixel-neutral by construction.
    if (r3dSpanRowsAllCovered(y0, y1)) {
        gStats.polysSkippedCovered++;
        return;
    }

#if R3D_PERSPECTIVE
    int32_t As, Bs, Cs, At, Bt, Ct, Aw, Bw, Cw;
    if (!fitPersp(sv, n, &As, &Bs, &Cs, &At, &Bt, &Ct, &Aw, &Bw, &Cw)) {
        gStats.polysRejected++;
        gStats.polysRejectedFit++;
        return;
    }
#else
    int32_t Au, Bu, Cu, Av, Bv, Cv;
    if (!fitUV(sv, n, 0, &Au, &Bu, &Cu, &Av, &Bv, &Cv)) {
        gStats.polysRejected++;
        gStats.polysRejectedFit++;
        return;
    }
#endif

    // -- edge list (X only; texture planes come from the fit) ------------------
    XEdge edges[R3D_MAX_CLIP_VERTS];
    int ne = 0;
    for (int i = 0; i < n; i++) {
        int j = (i + 1 == n) ? 0 : i + 1;
        int32_t syA = sv[i].y, syB = sv[j].y;
        int32_t sxA = sv[i].x, sxB = sv[j].x;
        if (syA == syB) continue;                    // horizontal edge: no span
        if (syA > syB) {
            int32_t t = syA; syA = syB; syB = t;
            t = sxA; sxA = sxB; sxB = t;
        }
        if (syA > y1 || syB - 1 < y0) continue;      // outside the bbox rows
        int16_t rStart = (int16_t)(syA > y0 ? syA : y0);
        int16_t rEnd = (int16_t)((syB - 1) < y1 ? (syB - 1) : y1);
        if (rStart > rEnd) continue;

        int32_t xStep = r3dDivS32((sxB - sxA) << 16, syB - syA);   // Q16.16/row
        XEdge* e = &edges[ne++];
        // Vertices land in [-1, W/H+1] after clipping, so rStart - syA <= 1 and
        // this single small multiply is safe (no 64-bit math needed).
        e->x = (sxA << 16) + (xStep >> 1) + (rStart - syA) * xStep;
        e->xStep = xStep;
        e->rowStart = rStart;
        e->rowEnd = rEnd;
    }
    if (ne == 0) {
        gStats.polysRejected++;
        gStats.polysRejectedDegenerate++;
        return;
    }

    uint8_t shade4 = (uint8_t)(shade << 4);

    // -- scanline spans --------------------------------------------------------
    for (int16_t y = y0; y <= y1; y++) {
        int32_t xl = INT32_MAX, xr = INT32_MIN;
        for (int e = 0; e < ne; e++) {
            XEdge* ed = &edges[e];
            if (y < ed->rowStart || y > ed->rowEnd) continue;
            int32_t xq = ed->x;
            ed->x += ed->xStep;
            if (xq < xl) xl = xq;
            if (xq > xr) xr = xq;
        }

        // Per-row coverage early-out: a fully covered row yields no gaps and
        // would only re-merge its segments — skip the row math. The edge
        // stepping above must still run (it is stateful across rows).
        if (r3dSpanLineCount(y) >= R3D_VIEW_W) {
            gStats.rowsSkippedCovered++;
            continue;
        }

        if (xl > xr) continue;                       // degenerate row

        // Pixel columns whose centers lie inside [xl, xr].
        int32_t ca = (xl + 32767) >> 16;
        int32_t cb = (xr - 32768) >> 16;
        if (ca > cb) continue;
        if (ca < 0) ca = 0;
        if (cb > R3D_VIEW_W - 1) cb = R3D_VIEW_W - 1;
        if (ca > cb) continue;

        // Texture coordinates at the left end of the row (affine planes).
        int16_t pos = (int16_t)ca;
        int16_t cb16 = (int16_t)cb;
#if R3D_PERSPECTIVE
        // Perspective-correct UVs are evaluated per span piece from the
        // s/t/w planes; no per-row affine base is needed.
        do {
            R3dGap gaps[6];
            int16_t ng = r3dSpanGaps(y, pos, cb16, gaps, 6, &pos);
            for (int16_t g = 0; g < ng; g++) {
                fillSpanPersp(y, gaps[g].x0, gaps[g].x1,
                              As, Bs, Cs, At, Bt, Ct, Aw, Bw, Cw,
                              shade4, atlasBase);
                gStats.pixelsShaded += (uint32_t)(gaps[g].x1 - gaps[g].x0 + 1);
            }
        } while (pos <= cb16);
#else
        int32_t uu = Au * ca + Bu * y + Cu;
        int32_t vv = Av * ca + Bv * y + Cv;
        do {
            R3dGap gaps[6];
            int16_t ng = r3dSpanGaps(y, pos, cb16, gaps, 6, &pos);
            for (int16_t g = 0; g < ng; g++) {
                int32_t dxg = (int32_t)gaps[g].x0 - ca;
                fillSpan(y, gaps[g].x0, gaps[g].x1,
                         uu + Au * dxg, vv + Av * dxg, Au, Av, shade4, atlasBase);
                gStats.pixelsShaded += (uint32_t)(gaps[g].x1 - gaps[g].x0 + 1);
            }
        } while (pos <= cb16);
#endif

        r3dSpanInsert(y, (int16_t)ca, cb16);
    }
    gStats.polysDrawn++;
}

// ---------------------------------------------------------------------------
// Camera / world transforms
// ---------------------------------------------------------------------------
static inline int32_t worldToCameraZ(int32_t wx, int32_t wy, int32_t wz) {
    int32_t dx8 = (wx - gCamera.x) >> 8;
    int32_t dy8 = (wy - gCamera.y) >> 8;
    int32_t dz8 = (wz - gCamera.z) >> 8;
    return (gView.m[6] * dx8 + gView.m[7] * dy8 + gView.m[8] * dz8) >> 6;
}

static inline void worldToCamera(const WorldVert* w, ClipVert* c) {
    int32_t dx8 = (w->x - gCamera.x) >> 8;
    int32_t dy8 = (w->y - gCamera.y) >> 8;
    int32_t dz8 = (w->z - gCamera.z) >> 8;
    c->x = (gView.m[0] * dx8 + gView.m[1] * dy8 + gView.m[2] * dz8) >> 6;
    c->y = (gView.m[3] * dx8 + gView.m[4] * dy8 + gView.m[5] * dz8) >> 6;
    c->z = (gView.m[6] * dx8 + gView.m[7] * dy8 + gView.m[8] * dz8) >> 6;
    c->u = (int32_t)w->u << 16;
    c->v = (int32_t)w->v << 16;
}

// World-space back-face cull: outward normal (CCW winding) must point toward
// the camera. View vector kept in Q8.8 so the dot product fits 32 bits.
static bool cullBackface(const WorldVert* w) {
    int32_t e1x = (w[1].x - w[0].x) >> 16, e1y = (w[1].y - w[0].y) >> 16, e1z = (w[1].z - w[0].z) >> 16;
    int32_t e2x = (w[2].x - w[0].x) >> 16, e2y = (w[2].y - w[0].y) >> 16, e2z = (w[2].z - w[0].z) >> 16;
    int32_t nx = e1y * e2z - e1z * e2y;
    int32_t ny = e1z * e2x - e1x * e2z;
    int32_t nz = e1x * e2y - e1y * e2x;
    int32_t vx8 = (gCamera.x - w[0].x) >> 8;
    int32_t vy8 = (gCamera.y - w[0].y) >> 8;
    int32_t vz8 = (gCamera.z - w[0].z) >> 8;
    int32_t facing = nx * vx8 + ny * vy8 + nz * vz8;
    return facing <= 0;
}

// Per-polygon shade band 0..13 from the world normal, light direction and a
// distance attenuation. Lighting is two-sided (|n·L|): the demo level is an
// enclosed room, so lights up- and down-facing surfaces equally and keeps the
// ceiling from collapsing to black. |n| is approximated by its largest
// component, which is accurate to a constant factor and keeps the divide cheap.
static uint8_t shadeFor(const WorldVert* w, int32_t keyZ) {
    int32_t ax = (w[1].x - w[0].x) >> 16, ay = (w[1].y - w[0].y) >> 16, az = (w[1].z - w[0].z) >> 16;
    int32_t bx = (w[2].x - w[0].x) >> 16, by = (w[2].y - w[0].y) >> 16, bz = (w[2].z - w[0].z) >> 16;
    int32_t nx = ay * bz - az * by;
    int32_t ny = az * bx - ax * bz;
    int32_t nz = ax * by - ay * bx;

    int32_t dot = nx * R3D_LIGHT_X + ny * R3D_LIGHT_Y + nz * R3D_LIGHT_Z;
    int32_t norm = r3dAbs32(nx);
    int32_t t = r3dAbs32(ny); if (t > norm) norm = t;
    t = r3dAbs32(nz); if (t > norm) norm = t;
    if (norm < 1) norm = 1;

    int32_t q = r3dDivS32(r3dAbs32(dot), norm);       // 0..16384 (Q1.14)
    q = r3dClamp32(q, 0, 16384);
    int32_t shade = 5 + ((q * 8) >> 14);              // 5..13

    int32_t distUnits = keyZ >> 16;
    if (distUnits > R3D_FOG_START) {
        shade -= ((distUnits - R3D_FOG_START) * 8) / R3D_FOG_RANGE;
    }
    return (uint8_t)r3dClamp32(shade, 0, 13);
}

// ---------------------------------------------------------------------------
// Per-polygon pipeline (pass 2)
// ---------------------------------------------------------------------------
static void renderPoly(const PolyItem* item) {
    WorldVert w[4];
    const R3dQuad* q;

    if (item->src & POLY_DYNAMIC) {
        uint16_t src = item->src;
        uint8_t inst = (uint8_t)((src >> 6) & 0x0F);
        uint8_t qi = (uint8_t)(src & 0x3F);
        q = &gScene->instances[inst].model->quads[qi];
        for (int k = 0; k < 4; k++) {
            w[k] = gDynVerts[inst][q->v[k]];
        }
    } else {
        q = &gScene->quads[item->src];
        for (int k = 0; k < 4; k++) {
            const R3dVertex* v = &gScene->verts[q->v[k]];
            w[k].x = (int32_t)v->x << 16;
            w[k].y = (int32_t)v->y << 16;
            w[k].z = (int32_t)v->z << 16;
            w[k].u = v->u;
            w[k].v = v->v;
        }
    }

    if (cullBackface(w)) {
        gStats.polysBackfaceCulled++;
        return;
    }

    uint8_t shade = shadeFor(w, item->key);

    ClipVert bufA[R3D_MAX_CLIP_VERTS], bufB[R3D_MAX_CLIP_VERTS];
    ClipVert* in = bufA;
    ClipVert* out = bufB;
    int n = 4;
    for (int k = 0; k < 4; k++) {
        worldToCamera(&w[k], &in[k]);
    }

    // Near + side clipping. Planes that pass trivially are skipped so
    // interior polygons pay only the distance tests, not the copy.
    bool clipped = false;
    for (int p = 0; p < 5; p++) {
        const ClipPlane* pl = &kPlanes[p];
        bool allIn = true;
        for (int i = 0; i < n; i++) {
            if (planeDist(pl, &in[i]) < 0) { allIn = false; break; }
        }
        if (allIn) continue;
        clipped = true;
        n = clipAgainst(pl, in, n, out);
        if (n < 3) {
            gStats.polysRejected++;
            gStats.polysRejectedDegenerate++;
            return;
        }
        ClipVert* sw = in; in = out; out = sw;
    }
    if (clipped) gStats.polysClipped++;

    ScreenVert sv[R3D_MAX_CLIP_VERTS];
    for (int i = 0; i < n; i++) {
        projectVert(&in[i], &sv[i]);
    }

    rasterPoly(sv, n, shade, q->atlasBase);
}

// ---------------------------------------------------------------------------
// Sorting (shell sort — small, branch-free-ish and good on nearly sorted data)
// ---------------------------------------------------------------------------
static void sortItems(int lo, int hi) {
    int n = hi - lo;
    for (int gap = n / 2; gap > 0; gap /= 2) {
        for (int i = lo + gap; i < hi; i++) {
            PolyItem tmp = gItems[i];
            int j = i;
            while (j >= lo + gap && gItems[j - gap].key > tmp.key) {
                gItems[j] = gItems[j - gap];
                j -= gap;
            }
            gItems[j] = tmp;
        }
    }
}

// A polygon counts as a "flat" (floor/ceiling) when its world normal is
// dominated by the Y axis. Classification only needs the authored winding.
static inline uint8_t classifyFlat(int32_t ax, int32_t ay, int32_t az,
                                   int32_t bx, int32_t by, int32_t bz) {
    int32_t nx = ay * bz - az * by;
    int32_t ny = az * bx - ax * bz;
    int32_t nz = ax * by - ay * bx;
    int32_t any = r3dAbs32(ny);
    return (any > r3dAbs32(nx) && any > r3dAbs32(nz)) ? 1 : 0;
}

// ---------------------------------------------------------------------------
// Frame entry point
// ---------------------------------------------------------------------------
void r3dRenderFrame(uint8_t* target) {
    uint32_t t0 = (uint32_t)time_us_64();
    gTarget = target;
    memset(&gStats, 0, sizeof(gStats));
    r3dSpanReset();
    r3dMat3View(&gView, gCamera.yaw, gCamera.pitch, gCamera.roll);

    // ---- dynamic instances -> world space -------------------------------
    for (int i = 0; i < gScene->instanceCount && i < R3D_MAX_INSTANCES; i++) {
        R3dInstance* inst = &gScene->instances[i];
        const R3dModel* m = inst->model;
        int32_t c = r3dCos(inst->yaw);
        int32_t s = r3dSin(inst->yaw);
        int vc = m->vertCount < R3D_MAX_MODEL_VERTS ? m->vertCount : R3D_MAX_MODEL_VERTS;
        for (int k = 0; k < vc; k++) {
            const R3dVertex* lv = &m->verts[k];
            int32_t rx = ((int32_t)lv->x * c + (int32_t)lv->z * s + 8192) >> 14;
            int32_t rz = ((int32_t)lv->z * c - (int32_t)lv->x * s + 8192) >> 14;
            gDynVerts[i][k].x = inst->x + (rx << 16);
            gDynVerts[i][k].y = inst->y + ((int32_t)lv->y << 16);
            gDynVerts[i][k].z = inst->z + (rz << 16);
            gDynVerts[i][k].u = lv->u;
            gDynVerts[i][k].v = lv->v;
        }
    }

    // ---- pass 1: camera-space depth keys + flat classification ----------
    int count = 0;
    for (int i = 0; i < gScene->quadCount && count < R3D_MAX_POLY_ITEMS; i++) {
        const R3dQuad* q = &gScene->quads[i];
        int32_t minz = INT32_MAX, maxz = INT32_MIN;
        for (int k = 0; k < 4; k++) {
            const R3dVertex* v = &gScene->verts[q->v[k]];
            int32_t z = worldToCameraZ((int32_t)v->x << 16, (int32_t)v->y << 16, (int32_t)v->z << 16);
            if (z < minz) minz = z;
            if (z > maxz) maxz = z;
        }
        if (maxz < R3D_NEAR_Q16) continue;           // fully behind the camera
        const R3dVertex* v0 = &gScene->verts[q->v[0]];
        const R3dVertex* v1 = &gScene->verts[q->v[1]];
        const R3dVertex* v2 = &gScene->verts[q->v[2]];
        gItems[count].key = minz;
        gItems[count].src = (uint16_t)i;
        gItems[count].flat = classifyFlat(
            (int32_t)v1->x - v0->x, (int32_t)v1->y - v0->y, (int32_t)v1->z - v0->z,
            (int32_t)v2->x - v0->x, (int32_t)v2->y - v0->y, (int32_t)v2->z - v0->z);
        count++;
    }
    for (int i = 0; i < gScene->instanceCount && i < R3D_MAX_INSTANCES; i++) {
        const R3dModel* m = gScene->instances[i].model;
        int qc = m->quadCount < R3D_MAX_MODEL_QUADS ? m->quadCount : R3D_MAX_MODEL_QUADS;
        for (int qi = 0; qi < qc && count < R3D_MAX_POLY_ITEMS; qi++) {
            const R3dQuad* q = &m->quads[qi];
            int32_t minz = INT32_MAX, maxz = INT32_MIN;
            for (int k = 0; k < 4; k++) {
                const WorldVert* wv = &gDynVerts[i][q->v[k]];
                int32_t z = worldToCameraZ(wv->x, wv->y, wv->z);
                if (z < minz) minz = z;
                if (z > maxz) maxz = z;
            }
            if (maxz < R3D_NEAR_Q16) continue;
            const WorldVert* w0 = &gDynVerts[i][q->v[0]];
            const WorldVert* w1 = &gDynVerts[i][q->v[1]];
            const WorldVert* w2 = &gDynVerts[i][q->v[2]];
            gItems[count].key = minz;
            gItems[count].src = (uint16_t)(POLY_DYNAMIC | (i << 6) | qi);
            gItems[count].flat = classifyFlat(
                (w1->x - w0->x) >> 16, (w1->y - w0->y) >> 16, (w1->z - w0->z) >> 16,
                (w2->x - w0->x) >> 16, (w2->y - w0->y) >> 16, (w2->z - w0->z) >> 16);
            count++;
        }
    }
    gStats.polysTotal = (uint16_t)count;
    uint32_t t1 = (uint32_t)time_us_64();

    // Partition flats to the back of the list, then sort both groups
    // front-to-back (nearest first) and draw walls/objects before flats.
    int mainCount = count;
    for (int r = 0; r < mainCount; ) {
        if (gItems[r].flat) {
            mainCount--;
            PolyItem tmp = gItems[r];
            gItems[r] = gItems[mainCount];
            gItems[mainCount] = tmp;
        } else {
            r++;
        }
    }
    sortItems(0, mainCount);
    sortItems(mainCount, count);
    uint32_t t2 = (uint32_t)time_us_64();

    // ---- pass 2: front-to-back rasterization ----------------------------
    for (int i = 0; i < mainCount; i++) {
        if (r3dSpanAllCovered()) break;
        renderPoly(&gItems[i]);
    }
    for (int i = mainCount; i < count; i++) {
        if (r3dSpanAllCovered()) break;
        renderPoly(&gItems[i]);
    }
    uint32_t t3 = (uint32_t)time_us_64();

    // Fill any pixels not claimed by geometry with the scene void color.
    if (!r3dSpanAllCovered()) {
        for (int16_t y = 0; y < R3D_VIEW_H; y++) {
            if (r3dSpanLineCount(y) >= R3D_VIEW_W) continue;
            int16_t pos = 0;
            do {
                R3dGap gaps[8];
                int16_t ng = r3dSpanGaps(y, pos, R3D_VIEW_W - 1, gaps, 8, &pos);
                for (int16_t g = 0; g < ng; g++) {
                    memset(gTarget + (int32_t)y * R3D_VIEW_W + gaps[g].x0,
                           gScene->voidColor,
                           (size_t)(gaps[g].x1 - gaps[g].x0 + 1));
                }
            } while (pos < R3D_VIEW_W);
        }
    }

    // ---- statistics ------------------------------------------------------
    gStats.pixelsCovered = R3D_FRAME_PIXELS;
    gStats.spanSegmentsUsed = r3dSpanSegmentsUsed();
    for (int16_t y = 0; y < R3D_VIEW_H; y++) {
        if (r3dSpanLineCount(y) >= R3D_VIEW_W) gStats.linesEarlyOut++;
    }
    uint32_t t4 = (uint32_t)time_us_64();
    gStats.transformUs = t1 - t0;
    gStats.rasterUs = t3 - t2;
    gStats.frameUs = t4 - t0;
}

// ---------------------------------------------------------------------------
// Setup / accessors
// ---------------------------------------------------------------------------
void r3dInit(const R3dScene* scene) {
    gScene = scene;
    memset(&gCamera, 0, sizeof(gCamera));
    memset(&gStats, 0, sizeof(gStats));
}

const R3dScene* r3dGetScene(void) {
    return gScene;
}

void r3dSetCamera(const R3dCamera* cam) {
    gCamera = *cam;
}

R3dCamera* r3dCamera(void) {
    return &gCamera;
}

const R3dFrameStats* r3dGetStats(void) {
    return &gStats;
}

void r3dInitEngine(const R3dScene* scene) {
    r3dMathInit();
    r3dPresentInit();
    r3dInit(scene);
}
