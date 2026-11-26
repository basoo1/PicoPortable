# PicoPortable SDK: Developer Guide and API Reference

## 1. Platform Overview

PicoPortable separates hardware control from gameplay across three layers:

- **Hardware Abstraction Layer (`src/hardware/`):** Bare-metal drivers for SPI1/DMA display transport, GPIO button inputs, and RP2040 clock setup.
- **Engine Layer (`src/engine/`):** Shared services for 2D drawing primitives, input edge detection, 2D math, persistent flash storage, the main menu, and the `r3d` 3D rasterizer.
- **Game Layer (`src/games/`):** Self-contained game modules bound to the runtime via a standard callback struct.

The display subsystem drives an **ILI9341** TFT panel over **SPI1** in fixed portrait orientation (**240×320**, **16-bit RGB565**). SPI1 initializes at **30 MHz** for the menu and 2D games, and can be raised at runtime (up to **56.25 MHz** at the default 225 MHz system clock) for 3D streaming.

Pre-defined RGB565 color macros (`src/hardware/display.h`):

| Macro | Hex | Macro | Hex |
| --- | --- | --- | --- |
| `COLOR_BLACK` | `0x0000` | `COLOR_BLUE` | `0x001F` |
| `COLOR_WHITE` | `0xFFFF` | `COLOR_YELLOW` | `0xFFE0` |
| `COLOR_RED` | `0xF800` | `COLOR_CYAN` | `0x07FF` |
| `COLOR_GREEN` | `0x07E0` | `COLOR_PURPLE` | `0x780F` |

---

## 2. The Core Game Interface

Every game exposes a `Game` struct (`src/engine/game_interface.h`) so the launcher can start, step, render, and tear down titles uniformly:

```c
typedef struct {
    const char* gameTitle;
    void (*init)(void);
    void (*update)(float deltaTime);
    void (*render)(void);
    void (*destroy)(void);
} Game;
```

### Lifecycle Callbacks

- **`init()`:** Runs once when a game is selected. Clears the screen, resets game state, and loads saved high scores from flash.
- **`update(float deltaTime)`:** Runs every frame (90 FPS target, `deltaTime = 0.011111f`). Drives movement, physics, AI, and collision checks.
- **`render()`:** Draws sprites, primitives, and HUD elements (or runs the `r3d` pipeline for 3D titles).
- **`destroy()`:** Runs when exiting back to the main menu. Releases any active display state (e.g., draining core 1 and restoring the 30 MHz SPI clock for 3D titles) and clears the screen.

### Input Mapping & Exit Standard

Physical buttons map to the `ConsoleButton` enum in `src/hardware/buttons.h`:

| Enum Value | Function |
| --- | --- |
| `buttonUp`, `buttonDown`, `buttonLeft`, `buttonRight` | D-pad movement / navigation |
| `buttonA`, `buttonB` | Primary and secondary actions |

**Returning to the Main Menu:** The system supervisor (`src/PicoPortable.c` and `simulator/src/sim_main.c`) centrally monitors `isQuitComboHeld(600)` — holding **`buttonA` + `buttonB` for 0.6 seconds** automatically calls `destroy()` and returns to the launcher. Individual games do not need to implement their own exit check.

---

## 3. Adding a New Game

### 3.1 Directory Structure & Naming

Place each game in its own subfolder under `src/games/`:

```text
src/games/pong/
├── pong.h
├── pong.c
└── sprites_pong.h   (optional RGB565 sprite arrays)
```

- **Header file:** Declares the exported game instance (`extern const Game pongGame;`).
- **Source file:** Implements static `init`, `update`, `render`, and `destroy` callbacks and defines `const Game pongGame`.

### 3.2 Build System Integration

Register the new source files in **both** build systems so the game builds for both RP2040 hardware and the Win32 desktop simulator:

1. **`CMakeLists.txt`** — add the `.c` file under `add_executable(PicoPortable ...)` and its folder under `target_include_directories`:

```cmake
add_executable(PicoPortable
    src/PicoPortable.c
    src/hardware/display.c
    src/hardware/buttons.c
    src/hardware/clock.c
    src/engine/graphics.c
    src/engine/input_manager.c
    src/engine/main_menu.c
    src/engine/math2d.c
    src/engine/flash_store.c
    src/engine/r3d/r3d_math.c
    src/engine/r3d/r3d_span.c
    src/engine/r3d/r3d_framebuf.c
    src/engine/r3d/r3d_render.c
    src/games/space_invaders/space_invaders.c
    src/games/chimera3d/chimera3d.c
    src/games/chimera3d/chimera_scene.c
    src/games/pong/pong.c
)
```

2. **`simulator/build_sim.bat`** — append `src/games/pong/pong.c` to `COMMON` and `-I src/games/pong` to `INC`.

### 3.3 Launcher Registration

Add the game title to the menu and append the `Game` pointer to the registry in the **exact same order**:

1. **`src/engine/main_menu.c`:**

```c
#define MENU_OPTION_COUNT 3

static const char* menuOptions[MENU_OPTION_COUNT] = {
    "SPACE INVADERS",
    "CHIMERA 3D",
    "PONG"
};
```

2. **`src/PicoPortable.c` and `simulator/src/sim_main.c`:**

```c
#include "games/pong/pong.h"

static const Game* gameRegistry[] = {
    &spaceInvadersGame,
    &chimera3DGame,
    &pongGame
};
```

---

## 4. Engine API Reference

### 4.1 2D Graphics (`src/engine/graphics.h`)

The 2D renderer uses dual 240-pixel ping-pong line buffers (960 bytes SRAM) streamed asynchronously over SPI1 via DMA. `COLOR_TRANSPARENT` (`0xF81F`, magenta) is replaced with `COLOR_BLACK` during sprite blitting.

| Function | Parameters | Description |
| --- | --- | --- |
| `drawRect` | `x, y, width, height, color` | Fills a solid rectangle, clipped to screen bounds. |
| `drawSprite` | `x, y, width, height, pixelData` | Blits a 16-bit RGB565 sprite at 1× scale. |
| `drawSpriteScaled` | `x, y, width, height, scale, pixelData` | Blits a sprite at an integer scale (`1`, `2`, etc.) with a bit-shift fast path for `2×`. |
| `drawChar` | `x, y, c, color, scale` | Draws a single ASCII character using the built-in 5×7 bitmap font (horizontal spans are batched). |
| `drawText` | `x, y, text, color, scale` | Draws a null-terminated ASCII string starting at `(x, y)`. |

### 4.2 2D Math & Collision (`src/engine/math2d.h`)

```c
typedef struct { float x; float y; } Vec2;
typedef struct { int16_t x; int16_t y; int16_t w; int16_t h; } Rect2D;
```

- `Vec2 vec2Create(float x, float y)` — constructs a 2D vector.
- `Vec2 vec2Add(Vec2 a, Vec2 b)` / `Vec2 vec2Sub(Vec2 a, Vec2 b)` — component-wise addition/subtraction.
- `Vec2 vec2Scale(Vec2 v, float factor)` — scalar multiplication.
- `bool checkAABBCollision(Rect2D a, Rect2D b)` — axis-aligned bounding box overlap test.
- `bool pointInRect(int16_t px, int16_t py, Rect2D rect)` — point-in-rectangle test.
- `int16_t clampInt16(int16_t val, int16_t min, int16_t max)` / `float clampFloat(float val, float min, float max)` — bounds clamping.

### 4.3 Input Manager (`src/engine/input_manager.h`)

Updated once per frame by the main loop before `update()` is called:

- `bool isButtonDown(ConsoleButton button)` — returns `true` every frame while the button is held.
- `bool isButtonJustPressed(ConsoleButton button)` — returns `true` for a single frame on press transition.
- `bool isQuitComboHeld(uint32_t targetDurationMs)` — returns `true` once `buttonA` and `buttonB` have been held together for `targetDurationMs`.

### 4.4 Persistent Flash Storage (`src/engine/flash_store.h`)

Stores checksummed high scores and system settings in the final 4 KB sector of RP2040 flash (`PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE`), or in `pico_save.bin` on the desktop simulator.

- `uint32_t flashStoreGetHighScore(uint32_t gameId)` — returns the stored high score for `gameId`, or `0` if none exists.
- `void flashStoreSaveHighScore(uint32_t gameId, uint32_t newScore)` — updates and commits to flash if `newScore` beats the stored record.
- `SystemSaveData* flashStoreGetSystemData(void)` — returns a pointer to the active save structure (`volume`, `brightness`, `games[]`).

> **Note:** On RP2040, `flashStoreSave()` temporarily disables interrupts to erase/program XIP flash. If your game uses the dual-core 3D presenter, call `r3dPresentDrain()` first so core 1 is parked in SRAM before touching flash.

### 4.5 3D Rasterizer (`src/engine/r3d/r3d.h`)

Games that want full-screen 3D rendering use the `r3d` paletted pipeline instead of the immediate-mode 2D draw calls:

- **`r3dInitEngine(const R3dScene* scene)`** — builds the Q1.14 sine table, generates the 256-entry shaded RGB565 LUT, starts core 1 (when `R3D_DUALCORE=1`), and binds scene geometry.
- **`displaySetSpiClock(R3D_SPI_HZ)`** — raises SPI1 to 56.25 MHz on entry; restore to `30000000` in `destroy()` after `r3dPresentDrain()`.
- **Per-frame loop:**
  1. `r3dSetCamera(&cam)` — sets Q16.16 camera position and 16-bit binary angles (`yaw`, `pitch`, `roll`).
  2. `uint8_t* fb = r3dTargetAcquire()` — acquires an 8-bit 240×320 render target (waits if core 1 is still streaming it).
  3. `r3dRenderFrame(fb)` — transforms, sorts, clips, and span-rasterizes the scene with zero overdraw.
  4. `r3dDrawRect8(...)` / `r3dDrawText8(...)` — draws optional 8-bit HUD overlays directly into `fb`.
  5. `r3dTargetCommit()` + `r3dPresentAll()` — hands the target to core 1 (or streams synchronously in single-core/simulator builds).
- **`r3dPresentDrain()`** — waits until all in-flight frames finish streaming; required in `destroy()` before returning the display bus to the 2D menu.

See `src/games/chimera3d/chimera3d.c` and `src/games/chimera3d/chimera_scene.c` for a complete working example.

---

## 5. Best Practices & RP2040 Guidelines

### 5.1 Frame Timing
- **Scale by `deltaTime`:** Always multiply velocities and timers by the `deltaTime` passed into `update(float dt)` so motion stays consistent across frame-rate changes.
- **No blocking delays:** Never call `sleep_ms()` inside `update()` or `render()`. The main loop paces frames dynamically to the 90 FPS (`11,111 µs`) budget.

### 5.2 SPI Display Optimization (2D Games)
A full 240×320 RGB565 frame is 153.6 KB. Full-screen wipes every frame cannot sustain 90 FPS at 30 MHz SPI:

- **Differential edge clearing:** Track `prevX` and `prevY` for moving entities and clear only the trailing strips (or previous bounding box) with `drawRect(..., COLOR_BLACK)` before redrawing.
- **Dirty-flagged HUD updates:** Cache values like `prevScore` and `prevLives` and redraw text only when they change.
- **2× sprite scaling:** `drawSpriteScaled` uses a bit-shift fast path for `scale == 2`, avoiding software division on the Cortex-M0+.

### 5.3 Memory Constraints (264 KB SRAM / 2 MB Flash)
- **Zero dynamic allocation:** Avoid `malloc()` and `free()`. Pre-allocate entity pools as `static` arrays.
- **Keep assets in flash:** Mark sprite tables and constant lookup data `static const` so they stay in XIP flash rather than consuming SRAM.
- **Small stack frames:** Avoid large local arrays inside functions.

---

## 6. Minimal 2D Starter Template

### Header (`src/games/template_game/template_game.h`)

```c
#ifndef TEMPLATE_GAME_H
#define TEMPLATE_GAME_H

#include "engine/game_interface.h"

extern const Game templateGame;

#endif // TEMPLATE_GAME_H
```

### Implementation (`src/games/template_game/template_game.c`)

```c
#include <stdio.h>
#include "template_game.h"
#include "engine/graphics.h"
#include "engine/input_manager.h"
#include "engine/math2d.h"
#include "engine/flash_store.h"

#define GAME_ID 2

static Vec2 playerPos;
static Vec2 prevPlayerPos;
static Rect2D playerBounds;
static uint32_t score;
static uint32_t prevScore;
static uint32_t highScore;

static void templateInit(void) {
    fillDisplayScreen(COLOR_BLACK);

    playerPos = vec2Create(110.0f, 150.0f);
    prevPlayerPos = playerPos;
    playerBounds = (Rect2D){ (int16_t)playerPos.x, (int16_t)playerPos.y, 20, 20 };

    score = 0;
    prevScore = 0xFFFFFFFFu;
    highScore = flashStoreGetHighScore(GAME_ID);
    drawText(10, 10, "SCORE:", COLOR_WHITE, 1);
}

static void templateUpdate(float dt) {
    prevPlayerPos = playerPos;

    float speed = 120.0f * dt;
    if (isButtonDown(buttonLeft))  playerPos.x -= speed;
    if (isButtonDown(buttonRight)) playerPos.x += speed;
    if (isButtonDown(buttonUp))    playerPos.y -= speed;
    if (isButtonDown(buttonDown))  playerPos.y += speed;

    playerPos.x = clampFloat(playerPos.x, 2.0f, (float)(DISPLAY_WIDTH - playerBounds.w - 2));
    playerPos.y = clampFloat(playerPos.y, 24.0f, (float)(DISPLAY_HEIGHT - playerBounds.h - 2));

    playerBounds.x = (int16_t)playerPos.x;
    playerBounds.y = (int16_t)playerPos.y;

    if (isButtonJustPressed(buttonA)) {
        score += 100;
        if (score > highScore) {
            highScore = score;
            flashStoreSaveHighScore(GAME_ID, highScore);
        }
    }
}

static void templateRender(void) {
    if ((int16_t)playerPos.x != (int16_t)prevPlayerPos.x ||
        (int16_t)playerPos.y != (int16_t)prevPlayerPos.y) {
        drawRect((int16_t)prevPlayerPos.x, (int16_t)prevPlayerPos.y,
                 playerBounds.w, playerBounds.h, COLOR_BLACK);
    }

    drawRect(playerBounds.x, playerBounds.y, playerBounds.w, playerBounds.h, COLOR_CYAN);

    if (score != prevScore) {
        prevScore = score;
        char scoreBuf[16];
        snprintf(scoreBuf, sizeof(scoreBuf), "%04lu", (unsigned long)score);
        drawRect(52, 10, 48, 8, COLOR_BLACK);
        drawText(52, 10, scoreBuf, COLOR_GREEN, 1);
    }
}

static void templateDestroy(void) {
    fillDisplayScreen(COLOR_BLACK);
}

const Game templateGame = {
    .gameTitle = "STARTER TEMPLATE",
    .init = templateInit,
    .update = templateUpdate,
    .render = templateRender,
    .destroy = templateDestroy
};
```
