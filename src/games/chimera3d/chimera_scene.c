#include <string.h>
#include "chimera_scene.h"

enum {
    TEX_FLOOR = 0,
    TEX_BRICK,
    TEX_STONE,
    TEX_WOOD,
    TEX_METAL,
    TEX_DOOR,
    TEX_GOLD,
    TEX_MARBLE,
    TEX_CEIL,
    TEX_RUNE,
    TEX_CRYSTAL,
    TEX_DARK,
    TEX_CRATE,
    TEX_BLUE,
    TEX_CARPET,
    TEX_VOIDTEX
};

static R3dVertex s_verts[R3D_MAX_VERTS];
static R3dQuad s_quads[R3D_MAX_QUADS];
static uint16_t s_vertCount;
static uint16_t s_quadCount;
static uint8_t s_atlas[R3D_ATLAS_SIZE];

static R3dModel s_obeliskModel;
static R3dModel s_crystalModel;
static R3dInstance s_instances[R3D_MAX_INSTANCES];
static R3dScene s_scene;

static uint16_t s_bobAngle0;
static uint16_t s_bobAngle1;

// ---------------------------------------------------------------------------
// Geometry builders
// ---------------------------------------------------------------------------
static uint16_t texBase(uint8_t tex) {
    // 4x4 texture grid: each atlas row is 16 texels tall and 64 wide.
    return (uint16_t)(((tex >> 2) * (R3D_ATLAS_W * R3D_TEX_SIZE)) +
                      ((tex & 3) * R3D_TEX_SIZE));
}

static uint16_t addVert(int x, int y, int z, int u, int v) {
    if (s_vertCount >= R3D_MAX_VERTS) {
        return 0;
    }
    R3dVertex* vert = &s_verts[s_vertCount];
    vert->x = (int16_t)x;
    vert->y = (int16_t)y;
    vert->z = (int16_t)z;
    vert->u = (uint8_t)u;
    vert->v = (uint8_t)v;
    return s_vertCount++;
}

static void addQuadPts(int x0, int y0, int z0,
                       int x1, int y1, int z1,
                       int x2, int y2, int z2,
                       int x3, int y3, int z3,
                       int uMax, int vMax, uint8_t tex) {
    uint16_t a = addVert(x0, y0, z0, 0, vMax);
    uint16_t b = addVert(x1, y1, z1, uMax, vMax);
    uint16_t c = addVert(x2, y2, z2, uMax, 0);
    uint16_t d = addVert(x3, y3, z3, 0, 0);
    if (s_quadCount >= R3D_MAX_QUADS) {
        return;
    }
    R3dQuad* q = &s_quads[s_quadCount++];
    q->v[0] = a;
    q->v[1] = b;
    q->v[2] = c;
    q->v[3] = d;
    q->tex = tex;
    q->atlasBase = texBase(tex);
}

// Vertical wall between two base points. The visible side is the one the
// right-hand rule (baseDir x up) points at.
static void addWall(int x0, int z0, int x1, int z1, int y0, int y1, uint8_t tex) {
    int len = (x1 > x0 ? x1 - x0 : x0 - x1) + (z1 > z0 ? z1 - z0 : z0 - z1);
    addQuadPts(x0, y0, z0, x1, y0, z1, x1, y1, z1, x0, y1, z0, len * 2, (y1 - y0) * 2, tex);
}

// Up-facing floor quad (normal +y), 2 texels per unit.
static void addFloor(int x, int y, int z, int sx, int sz, uint8_t tex) {
    addQuadPts(x, y, z, x, y, z + sz, x + sx, y, z + sz, x + sx, y, z, sx * 2, sz * 2, tex);
}

// Down-facing ceiling quad (normal -y).
static void addCeil(int x, int y, int z, int sx, int sz, uint8_t tex) {
    addQuadPts(x, y, z, x + sx, y, z, x + sx, y, z + sz, x, y, z + sz, sx * 2, sz * 2, tex);
}

// Tessellated floor/ceiling over [x0,x1) x [z0,z1) in 4-unit tiles.
static void addTileGrid(int x0, int z0, int x1, int z1, int y, uint8_t tex, bool up) {
    for (int z = z0; z < z1; z += 4) {
        int sz = (z1 - z < 4) ? (z1 - z) : 4;
        for (int x = x0; x < x1; x += 4) {
            int sx = (x1 - x < 4) ? (x1 - x) : 4;
            if (up) addFloor(x, y, z, sx, sz, tex);
            else addCeil(x, y, z, sx, sz, tex);
        }
    }
}

// Axis-aligned box: four outward-facing sides plus optional top/bottom.
static void addBox(int x0, int y0, int z0, int x1, int y1, int z1,
                   uint8_t texSide, uint8_t texTop, bool top, bool bottom) {
    int w = (x1 - x0) * 2;
    int d = (z1 - z0) * 2;
    int h = (y1 - y0) * 2;
    // +x, -x, +z, -z
    addQuadPts(x1, y0, z1, x1, y0, z0, x1, y1, z0, x1, y1, z1, d, h, texSide);
    addQuadPts(x0, y0, z0, x0, y0, z1, x0, y1, z1, x0, y1, z0, d, h, texSide);
    addQuadPts(x0, y0, z1, x1, y0, z1, x1, y1, z1, x0, y1, z1, w, h, texSide);
    addQuadPts(x1, y0, z0, x0, y0, z0, x0, y1, z0, x1, y1, z0, w, h, texSide);
    if (top) {
        addQuadPts(x0, y1, z0, x0, y1, z1, x1, y1, z1, x1, y1, z0, w, d, texTop);
    }
    if (bottom) {
        addQuadPts(x0, y0, z1, x0, y0, z0, x1, y0, z0, x1, y0, z1, w, d, texTop);
    }
}

// ---------------------------------------------------------------------------
// Procedural texture atlas (4-bit texel colors 0..15, see the palette bands)
// ---------------------------------------------------------------------------
static uint8_t texelFor(uint8_t tex, int x, int y) {
    switch (tex) {
        case TEX_FLOOR:
            if ((x & 7) == 0 || (y & 7) == 0) return 4;         // grout
            return (((x >> 3) ^ (y >> 3)) & 1) ? 7 : 6;         // checker flags
        case TEX_BRICK:
            if ((y & 3) == 0 || ((x + ((y >> 2) & 1) * 4) & 7) == 0) return 4;
            return (((x * 5 + y * 3) & 3) == 0) ? 9 : 8;        // brick variation
        case TEX_STONE:
            if ((y & 7) == 0 || ((x + ((y >> 3) & 1) * 8) & 15) == 0) return 4;
            return (((x >> 3) ^ (y >> 3)) & 1) ? 6 : 5;
        case TEX_WOOD:
            if ((x & 3) == 0) return 1;                         // plank seams
            return (((x * 7 + y * 13) & 7) == 0) ? 3 : 2;
        case TEX_METAL:
            if ((x & 7) == 3 && (y & 7) == 3) return 6;         // rivets
            if ((x & 7) == 0) return 5;
            return 4;
        case TEX_DOOR:
            if (y >= 7 && y <= 8) return 5;                     // iron band
            if ((y % 5) == 0) return 1;
            return (((x * 3 + y) & 3) == 0) ? 3 : 2;
        case TEX_GOLD:
            if (((x + y) & 3) == 0) return 9;                   // ridges
            if (((x - y) & 7) == 0) return 15;
            return 10;
        case TEX_MARBLE:
            if (((x * 2 + y * 3) % 11) == 0) return 6;          // veins
            return 7;
        case TEX_CEIL:
            if ((x & 7) == 0 || (y & 7) == 0) return 1;
            return (((x & 4) ^ (y & 4)) != 0) ? 5 : 6;
        case TEX_RUNE:
            if (((x ^ y) & 3) == 0) return 13;
            if ((x & 7) == 0 || (y & 7) == 0) return 6;
            return 5;
        case TEX_CRYSTAL:
            if (((x + y) % 5) == 0) return 7;
            if (((x * 3 + y) % 7) == 0) return 14;
            return 15;
        case TEX_DARK:
            return (((x * 13 + y * 7) & 7) == 0) ? 1 : 4;
        case TEX_CRATE:
            if (x == 0 || y == 0 || x == 15 || y == 15) return 1;
            if ((y & 3) == 0) return 2;
            if (((x + y) % 7) == 0) return 2;                   // braces
            return 3;
        case TEX_BLUE:
            if ((x & 7) == 0 || (y & 7) == 0) return 4;
            return (((x >> 3) ^ (y >> 3)) & 1) ? 14 : 13;
        case TEX_CARPET:
            if (x < 2 || y < 2 || x > 13 || y > 13) return 1;
            if ((x & 3) == 2 && (y & 3) == 2) return 10;
            return 8;
        case TEX_VOIDTEX:
        default:
            return 1;
    }
}

static void buildAtlas(void) {
    for (int tex = 0; tex < R3D_TEX_COUNT; tex++) {
        int col = tex & 3;
        int row = tex >> 2;
        for (int ty = 0; ty < R3D_TEX_SIZE; ty++) {
            for (int tx = 0; tx < R3D_TEX_SIZE; tx++) {
                s_atlas[(row * R3D_TEX_SIZE + ty) * R3D_ATLAS_W + col * R3D_TEX_SIZE + tx] =
                    texelFor((uint8_t)tex, tx, ty);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Static level ("Chimera Hall" + "Vault"), authored in 0.5 m units
// ---------------------------------------------------------------------------
//   Hall  : x[-20,20]  y[0,12]  z[-24,24]
//   Door  : x[-4,4]    y[0,6]   z 24..25 (0.5 m wall thickness)
//   Vault : x[-12,12]  y[0,9]   z 25..44
// ---------------------------------------------------------------------------
static void buildLevel(void) {
    // ---- floors / ceilings -------------------------------------------------
    // 4-unit tiles keep the polygon count low; the renderer's flat deferral
    // (floors/ceilings drawn after walls and objects) removes the ordering
    // hazards that finer tessellation used to mitigate.
    addTileGrid(-20, -24, 20, 24, 0, TEX_FLOOR, true);
    addTileGrid(-20, -24, 20, 24, 12, TEX_CEIL, false);
    addTileGrid(-12, 25, 12, 44, 0, TEX_BLUE, true);
    addTileGrid(-12, 25, 12, 44, 9, TEX_CEIL, false);

    // ---- hall walls (brick base, stone upper) ------------------------------
    // South (z = -24, faces +z)
    addWall(-20, -24, 20, -24, 0, 7, TEX_BRICK);
    addWall(-20, -24, 20, -24, 7, 12, TEX_STONE);
    // West (x = -20, faces +x)
    addWall(-20, 24, -20, -24, 0, 7, TEX_BRICK);
    addWall(-20, 24, -20, -24, 7, 12, TEX_STONE);
    // East (x = 20, faces -x)
    addWall(20, -24, 20, 24, 0, 7, TEX_BRICK);
    addWall(20, -24, 20, 24, 7, 12, TEX_STONE);
    // North (z = 24, faces -z) with the doorway cut out
    addWall(20, 24, 4, 24, 0, 6, TEX_BRICK);
    addWall(-4, 24, -20, 24, 0, 6, TEX_BRICK);
    addWall(20, 24, 4, 24, 6, 12, TEX_STONE);
    addWall(-4, 24, -20, 24, 6, 12, TEX_STONE);
    addWall(4, 24, -4, 24, 6, 12, TEX_STONE);     // lintel

    // ---- doorway tunnel (z 24..25) -----------------------------------------
    addCeil(-4, 6, 24, 8, 1, TEX_METAL);
    addFloor(-4, 0, 24, 8, 1, TEX_FLOOR);
    addWall(-4, 25, -4, 24, 0, 6, TEX_METAL);     // left jamb (+x facing)
    addWall(4, 24, 4, 25, 0, 6, TEX_METAL);       // right jamb (-x facing)

    // ---- vault walls (stone) ----------------------------------------------
    addWall(-12, 25, -4, 25, 0, 6, TEX_STONE);    // south, left of door
    addWall(4, 25, 12, 25, 0, 6, TEX_STONE);      // south, right of door
    addWall(-4, 25, 4, 25, 6, 9, TEX_STONE);      // lintel above the door
    addWall(12, 25, 12, 44, 0, 9, TEX_STONE);     // east
    addWall(-12, 44, -12, 25, 0, 9, TEX_STONE);   // west
    addWall(12, 44, -12, 44, 0, 9, TEX_STONE);    // north

    // ---- four pillars -------------------------------------------------------
    addBox(-13, 0, -9, -11, 12, -7, TEX_STONE, TEX_STONE, false, false);
    addBox(11, 0, -9, 13, 12, -7, TEX_STONE, TEX_STONE, false, false);
    addBox(-13, 0, 7, -11, 12, 9, TEX_STONE, TEX_STONE, false, false);
    addBox(11, 0, 7, 13, 12, 9, TEX_STONE, TEX_STONE, false, false);

    // ---- raised platform + step along the west wall ------------------------
    addBox(-20, 0, -8, -11, 2, 8, TEX_RUNE, TEX_CARPET, true, false);
    addBox(-11, 0, -8, -8, 1, 8, TEX_STONE, TEX_MARBLE, true, false);

    // ---- pedestal at the hall centre ---------------------------------------
    addBox(-1, 0, -1, 1, 2, 1, TEX_MARBLE, TEX_METAL, true, false);

    // ---- crates in the vault -----------------------------------------------
    addBox(-9, 0, 28, -5, 4, 32, TEX_CRATE, TEX_CRATE, true, false);
    addBox(5, 0, 36, 9, 4, 40, TEX_CRATE, TEX_CRATE, true, false);
}

// ---------------------------------------------------------------------------
// Dynamic models
// ---------------------------------------------------------------------------
static void modelQuad(R3dModel* m, uint16_t a, uint16_t b, uint16_t c, uint16_t d, uint8_t tex) {
    if (m->quadCount >= R3D_MAX_MODEL_QUADS) return;
    R3dQuad* q = &m->quads[m->quadCount++];
    q->v[0] = a;
    q->v[1] = b;
    q->v[2] = c;
    q->v[3] = d;
    q->tex = tex;
    q->atlasBase = texBase(tex);
}

static uint16_t modelVert(R3dModel* m, int x, int y, int z, int u, int v) {
    if (m->vertCount >= R3D_MAX_MODEL_VERTS) return 0;
    R3dVertex* vert = &m->verts[m->vertCount];
    vert->x = (int16_t)x;
    vert->y = (int16_t)y;
    vert->z = (int16_t)z;
    vert->u = (uint8_t)u;
    vert->v = (uint8_t)v;
    return m->vertCount++;
}

// Centred box model (all six faces wound outward, per-face texel UVs).
static void modelFace(R3dModel* m, const int c[4][3], int uMax, int vMax, uint8_t tex) {
    uint16_t a = modelVert(m, c[0][0], c[0][1], c[0][2], 0, vMax);
    uint16_t b = modelVert(m, c[1][0], c[1][1], c[1][2], uMax, vMax);
    uint16_t cc = modelVert(m, c[2][0], c[2][1], c[2][2], uMax, 0);
    uint16_t d = modelVert(m, c[3][0], c[3][1], c[3][2], 0, 0);
    modelQuad(m, a, b, cc, d, tex);
}

static void buildBoxModel(R3dModel* m, int hx, int hy, int hz, uint8_t tex) {
    int x0 = -hx, x1 = hx, y0 = -hy, y1 = hy, z0 = -hz, z1 = hz;
    int w = hx * 4;   // 2 texels per unit across 2*hx
    int h = hy * 4;
    int d = hz * 4;

    // Faces: (+x, -x, +y, -y, +z, -z) — same corner ordering as the world
    // box builder, so the winding rules are shared.
    const int px[4][3] = { {x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1} };
    const int nx[4][3] = { {x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0} };
    const int py[4][3] = { {x0, y1, z0}, {x0, y1, z1}, {x1, y1, z1}, {x1, y1, z0} };
    const int ny[4][3] = { {x0, y0, z1}, {x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1} };
    const int pz[4][3] = { {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1} };
    const int nz[4][3] = { {x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0} };

    modelFace(m, px, d, h, tex);
    modelFace(m, nx, d, h, tex);
    modelFace(m, py, w, d, tex);
    modelFace(m, ny, w, d, tex);
    modelFace(m, pz, w, h, tex);
    modelFace(m, nz, w, h, tex);
}

// Octahedral crystal: 8 triangles (stored as quads with a duplicated corner).
static void buildCrystalModel(R3dModel* m, int hx, int hy, int hz, uint8_t tex) {
    uint16_t top = modelVert(m, 0, hy, 0, 8, 0);
    uint16_t bot = modelVert(m, 0, -hy, 0, 8, 16);
    uint16_t e0 = modelVert(m, hx, 0, 0, 16, 8);    // east
    uint16_t e1 = modelVert(m, 0, 0, hz, 8, 16);    // north
    uint16_t e2 = modelVert(m, -hx, 0, 0, 0, 8);    // west
    uint16_t e3 = modelVert(m, 0, 0, -hz, 8, 0);    // south

    // Upper pyramid: (top, e[i+1], e[i]) keeps the outward winding.
    modelQuad(m, top, e1, e0, e0, tex);
    modelQuad(m, top, e2, e1, e1, tex);
    modelQuad(m, top, e3, e2, e2, tex);
    modelQuad(m, top, e0, e3, e3, tex);
    // Lower pyramid: mirrored winding.
    modelQuad(m, bot, e0, e1, e1, tex);
    modelQuad(m, bot, e1, e2, e2, tex);
    modelQuad(m, bot, e2, e3, e3, tex);
    modelQuad(m, bot, e3, e0, e0, tex);
}

static void buildModels(void) {
    memset(&s_obeliskModel, 0, sizeof(s_obeliskModel));
    buildBoxModel(&s_obeliskModel, 1, 3, 1, TEX_GOLD);

    memset(&s_crystalModel, 0, sizeof(s_crystalModel));
    buildCrystalModel(&s_crystalModel, 2, 2, 2, TEX_CRYSTAL);
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
const R3dScene* chimeraSceneBuild(void) {
    s_vertCount = 0;
    s_quadCount = 0;

    buildAtlas();
    buildLevel();
    buildModels();

    // Spinning obelisk on the pedestal (pedestal top = y 2, half height = 3).
    s_instances[0].model = &s_obeliskModel;
    s_instances[0].x = 0;
    s_instances[0].y = 5 << 16;
    s_instances[0].z = 0;
    s_instances[0].yaw = 0;

    // Floating crystal at the vault centre.
    s_instances[1].model = &s_crystalModel;
    s_instances[1].x = 0;
    s_instances[1].y = (9 << 15);              // 4.5 units
    s_instances[1].z = 34 << 16;
    s_instances[1].yaw = 0;

    // Second crystal floating near the platform.
    s_instances[2].model = &s_crystalModel;
    s_instances[2].x = -(16 << 16);
    s_instances[2].y = 5 << 16;
    s_instances[2].z = 6 << 16;
    s_instances[2].yaw = 20000;

    s_bobAngle0 = 0;
    s_bobAngle1 = 12000;

    s_scene.verts = s_verts;
    s_scene.vertCount = s_vertCount;
    s_scene.quads = s_quads;
    s_scene.quadCount = s_quadCount;
    s_scene.atlas = s_atlas;
    s_scene.instances = s_instances;
    s_scene.instanceCount = 3;
    s_scene.voidColor = R3D_VOID_COLOR;
    return &s_scene;
}

void chimeraSceneAnimate(float dt) {
    // Spin rates in binary-angle units per second (65536 = one turn).
    s_instances[0].yaw = (uint16_t)(s_instances[0].yaw + (int32_t)(6000.0f * dt));
    s_instances[1].yaw = (uint16_t)(s_instances[1].yaw + (int32_t)(8000.0f * dt));
    s_instances[2].yaw = (uint16_t)(s_instances[2].yaw + (int32_t)(-7000.0f * dt));

    // Bobbing: +/- 1 unit (0.5 m) sine motion. sin is Q1.14; scale to Q16 units.
    s_bobAngle0 = (uint16_t)(s_bobAngle0 + (int32_t)(9000.0f * dt));
    s_bobAngle1 = (uint16_t)(s_bobAngle1 + (int32_t)(7500.0f * dt));
    int32_t off0 = ((int32_t)r3dSin(s_bobAngle0) * (1 << 16)) >> 14;
    int32_t off1 = ((int32_t)r3dSin(s_bobAngle1) * (1 << 16)) >> 14;
    s_instances[1].y = (9 << 15) + off0;
    s_instances[2].y = (5 << 16) + off1;
}
