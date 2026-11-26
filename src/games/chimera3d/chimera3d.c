// Chimera 3D: 6-DoF tech demo for the r3d rasterizer.
// Controls: Up/Down move, Left/Right yaw, A+Up/Down pitch, A+Left/Right strafe,
// B+Up/Down rise/sink, B+Left/Right roll, hold A+B 0.6s to quit.
#include <stdio.h>
#include <math.h>
#include "pico/stdlib.h"
#include "chimera3d.h"
#include "chimera_scene.h"
#include "engine/r3d/r3d.h"
#include "engine/input_manager.h"
#include "hardware/display.h"

// Movement tuning (1 world unit = 0.5 m).
#define MOVE_SPEED      14.0f    // units / s
#define STRAFE_SPEED    12.0f
#define RISE_SPEED       9.0f
#define YAW_RATE      (110.0f * 65536.0f / 360.0f)   // binary angle / s
#define PITCH_RATE     (85.0f * 65536.0f / 360.0f)
#define ROLL_RATE     (100.0f * 65536.0f / 360.0f)
#define PITCH_LIMIT   12000      // +-~66 degrees

static R3dCamera s_cam;
static uint32_t s_fpsFrames;
static uint64_t s_fpsWindowStart;
static uint32_t s_fpsValue;

// ---------------------------------------------------------------------------
// Input -> camera
// ---------------------------------------------------------------------------
static void moveAlong(float dx, float dy, float dz, float dist) {
    float vx = dx * dist * 65536.0f;
    float vy = dy * dist * 65536.0f;
    float vz = dz * dist * 65536.0f;
    s_cam.x += (int32_t)(vx + (vx < 0 ? -0.5f : 0.5f));
    s_cam.y += (int32_t)(vy + (vy < 0 ? -0.5f : 0.5f));
    s_cam.z += (int32_t)(vz + (vz < 0 ? -0.5f : 0.5f));
}

static void applyInput(float dt) {
    bool a = isButtonDown(buttonA);
    bool b = isButtonDown(buttonB);
    bool up = isButtonDown(buttonUp);
    bool down = isButtonDown(buttonDown);
    bool left = isButtonDown(buttonLeft);
    bool right = isButtonDown(buttonRight);

    float fwd = 0.0f, strafe = 0.0f, rise = 0.0f;
    float pitchDir = 0.0f, yawDir = 0.0f, rollDir = 0.0f;

    if (up || down) {
        float sign = up ? 1.0f : -1.0f;
        if (a) pitchDir = sign;          // A + Up/Down  -> pitch
        else if (b) rise = sign;         // B + Up/Down  -> rise / sink
        else fwd = sign;                 // Up / Down    -> move
    }
    if (left || right) {
        float sign = right ? 1.0f : -1.0f;
        if (a) strafe = sign;            // A + Left/Right -> strafe
        else if (b) rollDir = sign;      // B + Left/Right -> roll
        else yawDir = sign;              // Left / Right   -> yaw
    }

    // Orientation first (movement follows the new view direction).
    s_cam.yaw = (uint16_t)(s_cam.yaw + (int32_t)(yawDir * YAW_RATE * dt));
    s_cam.pitch = (uint16_t)(s_cam.pitch + (int32_t)(pitchDir * PITCH_RATE * dt));
    s_cam.roll = (uint16_t)(s_cam.roll + (int32_t)(rollDir * ROLL_RATE * dt));

    int16_t sp = (int16_t)s_cam.pitch;
    if (sp > PITCH_LIMIT) sp = PITCH_LIMIT;
    if (sp < -PITCH_LIMIT) sp = -PITCH_LIMIT;
    s_cam.pitch = (uint16_t)sp;

    // Direction vectors (float trig is fine here — the hot path uses the LUT).
    float yawRad = (float)s_cam.yaw * (6.28318530718f / 65536.0f);
    float pitchRad = (float)s_cam.pitch * (6.28318530718f / 65536.0f);
    float cy = cosf(yawRad), sy = sinf(yawRad);
    float cp = cosf(pitchRad), spf = sinf(pitchRad);

    // Forward = view axis; right = horizontal right vector.
    if (fwd != 0.0f) {
        moveAlong(sy * cp, spf, cy * cp, fwd * MOVE_SPEED * dt);
    }
    if (strafe != 0.0f) {
        moveAlong(cy, 0.0f, -sy, strafe * STRAFE_SPEED * dt);
    }
    if (rise != 0.0f) {
        moveAlong(0.0f, 1.0f, 0.0f, rise * RISE_SPEED * dt);
    }
}

// ---------------------------------------------------------------------------
// Room containment (keeps the free-fly camera inside the level and lets it
// pass through the doorway corridor only).
// ---------------------------------------------------------------------------
static int32_t clampQ16(int32_t v, int32_t lo, int32_t hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static void clampCamera(void) {
    int32_t x = s_cam.x, y = s_cam.y, z = s_cam.z;
    bool door = (x > -(3 << 16) && x < (3 << 16) && y < (5 << 16));

    if (z < (24 << 16)) {
        // Hall side (and doorway corridor).
        x = clampQ16(x, -(18 << 16), (18 << 16));
        y = clampQ16(y, (1 << 16), (11 << 16));
        int32_t zmax = door ? (27 << 16) : (22 << 16);
        z = clampQ16(z, -(22 << 16), zmax);
    } else {
        // Vault side (and doorway corridor).
        x = clampQ16(x, -(11 << 16), (11 << 16));
        y = clampQ16(y, (1 << 16), (8 << 16));
        int32_t zmin = door ? (22 << 16) : (27 << 16);
        z = clampQ16(z, zmin, (42 << 16));
    }

    s_cam.x = x;
    s_cam.y = y;
    s_cam.z = z;
}

static uint32_t s_spiMHz;
static bool s_divOk;

static void drawHud(uint8_t* fb, const R3dFrameStats* st) {
    char buf[48];

    r3dDrawRect8(fb, 0, 0, R3D_VIEW_W, 58, R3D_UI_BLACK);
    r3dDrawRect8(fb, 0, 58, R3D_VIEW_W, 1, R3D_UI_CYAN);

    r3dDrawText8(fb, 4, 3, "CHIMERA 3D", R3D_UI_CYAN, 2);

    snprintf(buf, sizeof(buf), "FPS %u  RAST %uMS  PRES %uMS", (unsigned)s_fpsValue,
             (unsigned)(st->rasterUs / 1000), (unsigned)(r3dPresentGetUs() / 1000));
    r3dDrawText8(fb, 4, 22, buf, R3D_UI_WHITE, 1);

    snprintf(buf, sizeof(buf), "POLY %u/%u  CULL %u  REJ %u", (unsigned)st->polysDrawn,
             (unsigned)st->polysTotal, (unsigned)st->polysBackfaceCulled,
             (unsigned)st->polysRejected);
    r3dDrawText8(fb, 4, 33, buf, R3D_UI_GRAY, 1);

    snprintf(buf, sizeof(buf), "SPI %uM  DIV %s  %s", (unsigned)s_spiMHz,
             s_divOk ? "OK" : "FAIL", R3D_FRAME_BUFFERS > 1 ? "DUAL" : "SOLO");
    r3dDrawText8(fb, 4, 44, buf, R3D_UI_GRAY, 1);
}

// ---------------------------------------------------------------------------
// Game interface
// ---------------------------------------------------------------------------
static void chimeraInit(void) {
    r3dInitEngine(chimeraSceneBuild());
    uint32_t spiHz = displaySetSpiClock(R3D_SPI_HZ);
    s_spiMHz = spiHz / 1000000u;
    s_divOk = r3dDivSelfTest();
    printf("[R3D] SPI clock: requested %u Hz, actual %u Hz; divider self-test: %s\n",
           (unsigned)R3D_SPI_HZ, (unsigned)spiHz, s_divOk ? "OK" : "FAIL");

    s_cam.x = 0;
    s_cam.y = 3 << 16;
    s_cam.z = -(18 << 16);
    s_cam.yaw = 0;
    s_cam.pitch = 0;
    s_cam.roll = 0;

    s_fpsFrames = 0;
    s_fpsValue = 0;
    s_fpsWindowStart = time_us_64();
}

static void chimeraUpdate(float deltaTime) {
    applyInput(deltaTime);
    clampCamera();
    chimeraSceneAnimate(deltaTime);
    r3dSetCamera(&s_cam);
}

static void chimeraRender(void) {
    uint8_t* fb = r3dTargetAcquire();
    r3dRenderFrame(fb);

    // FPS window (updated from the render count so the GAME keeps ticking).
    s_fpsFrames++;
    uint64_t now = time_us_64();
    if (now - s_fpsWindowStart >= 500000ULL) {
        s_fpsValue = (uint32_t)(((uint64_t)s_fpsFrames * 1000000ULL) / (now - s_fpsWindowStart));
        s_fpsFrames = 0;
        s_fpsWindowStart = now;
    }

    drawHud(fb, r3dGetStats());

    r3dTargetCommit();
    r3dPresentAll();   // dual-core: no-op here; core 1 streams asynchronously
}

static void chimeraDestroy(void) {
    // Let core 1 finish the last committed frames before the 2D engine takes
    // the SPI bus back (no-op in single-core builds).
    r3dPresentDrain();
    // Drop the bus speed back to the conservative 2D-engine clock.
    (void)displaySetSpiClock(30000000);
}

const Game chimera3DGame = {
    "CHIMERA 3D",
    chimeraInit,
    chimeraUpdate,
    chimeraRender,
    chimeraDestroy
};
