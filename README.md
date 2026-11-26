# PicoPortable

A bare-metal C handheld console runtime and custom 3D/2D graphics engine for the **Raspberry Pi Pico (RP2040)** driving an **ILI9341 240×320 SPI TFT** with zero dynamic memory allocation.

> **Work in Progress:** The hardware is currently at the breadboard prototype stage (no PCB, battery, or enclosure yet). This repository is published early to share the RP2040 3D rasterizer (`r3d`) and runtime architecture as development continues.

![PicoPortable running Chimera 3D on an RP2040 and ILI9341 display](assets/chimera-hardware.jpg)

---

## Chimera 3D (`src/engine/r3d/`)

A 6-DoF polygonal software rasterizer written from scratch in fixed-point C11 for the Cortex-M0+ (no FPU, no hardware 64-bit multiply, 264 KB SRAM):

- **1D Span Occlusion (Zero Overdraw, No Z-Buffer):** A 16-bit 240×320 Z-buffer would consume 153.6 KB of SRAM on its own. Instead, polygons are sorted front-to-back (walls and objects before floors and ceilings) and clipped against per-scanline coalesced 1D span lists (~18 KB static pool). Only uncovered gaps are shaded — guaranteeing **1.00× overdraw** — and traversal early-outs once every scanline is full.
- **8-Bit Paletted Pipeline & Shading-as-LUT:** The rasterizer writes 8-bit palette indices into a 76.8 KB framebuffer (half the footprint of RGB565). Per-polygon directional lighting + distance fog picks a 4-bit brightness band (`0..13`) in the high nibble, so per-pixel shading is a single bitwise `OR` with the 4-bit atlas texel. Scanlines expand to big-endian RGB565 through a 256-entry LUT in SRAM on their way to DMA.
- **Perspective-Correct Texturing via SIO Divider:** Uses Q16.16/Q1.14 fixed-point math, a 1024-entry quarter-wave sine table, and screen-space `u/z`, `v/z`, and `1/z` plane fits with adaptive span subdivision (`R3D_PERSPECTIVE=1`) to eliminate affine texture swim. Divisions are offloaded to the RP2040 SIO 8-cycle hardware divider with software parity on the desktop simulator.
- **Asymmetric Dual-Core SPI Streaming:** With `R3D_DUALCORE=1`, **Core 0** rasterizes frame *N+1* while **Core 1** LUT-expands and streams frame *N* over 56.25 MHz SPI1 using a 4-slot DMA ring (`225 MHz / 1.20 V` PLL, with `clk_peri` tied to `PLL_SYS`). Core 1 parks in SRAM between frames so XIP flash writes remain safe.

### Measured on Hardware

Captured on an RP2040 breadboard build (`Release`, `-O3`, `R3D_DUALCORE=1`, `R3D_PERSPECTIVE=1`, 225 MHz core / 56.25 MHz SPI1):

| Metric | Measured Value |
| --- | --- |
| Throughput | **34 FPS** at 240×320 (perspective-correct, dual-core) |
| Frame Timing | **~26 ms** raster (Core 0) overlapped with **~26 ms** SPI stream (Core 1) |
| Overdraw | **1.00×** (per-scanline 1D span occlusion) |
| Framebuffer | **76.8 KB** per 8-bit paletted target (2× in dual-core mode) |
| Memory Footprint | **81,828 B** flash (`text`), **237,668 B** static SRAM (`bss`), **0 B** heap |

---

## 2D Engine & Included Games

All titles plug into the launcher through a unified 4-callback `Game` interface (`init`, `update`, `render`, `destroy`) and a single `gameRegistry[]` table.

- **2D Graphics Runtime (`src/engine/graphics.c`):** Targets a deterministic **90 FPS** (`11,111 µs`) loop over 30 MHz SPI1 without a full-frame RAM buffer. Uses dual 240-pixel ping-pong DMA line buffers (960 bytes SRAM), differential trailing-edge clearing to avoid full-screen wipes, bit-shifted 2× sprite scaling, and span-batched 5×7 bitmap text.
- **Space Invaders (`src/games/space_invaders/`):** 5×5 invader formation with progressive march pacing, pixel-destructible bunkers, UFO bonus targets, and checksummed RP2040 XIP flash high-score persistence (`src/engine/flash_store.c`).
- **Chimera 3D (`src/games/chimera3d/`):** 6-DoF free-fly tech demo featuring a procedurally built multi-room hall, a 64×64 4-bit texture atlas (16 tiles), animated dynamic models, and a live telemetry HUD.

---

## Hardware & Pinout

### Components
- Raspberry Pi Pico (**RP2040**)
- **ILI9341** 240×320 16-bit RGB565 SPI TFT display
- **4× D-pad** tactile buttons (active-low, internal pull-ups)
- **2× Action** tactile buttons (`A`, `B`, active-low, internal pull-ups)

### GPIO Mapping

| Function | Signal | RP2040 GPIO |
| --- | --- | --- |
| Display (SPI1) | `SCK` | `GP10` |
| Display (SPI1) | `MOSI` | `GP11` |
| Display Control | `DC` | `GP16` |
| Display Control | `RST` | `GP17` |
| Display Control | `CS` | `GP18` |
| D-Pad | `Left` | `GP3` |
| D-Pad | `Down` | `GP4` |
| D-Pad | `Up` | `GP6` |
| D-Pad | `Right` | `GP9` |
| Action Buttons | `A` | `GP14` |
| Action Buttons | `B` | `GP15` |

---

## Controls

| Context | Hardware | Win32 Simulator | Action |
| --- | --- | --- | --- |
| **System** | Hold `A + B` (0.6 s) | Hold `Z + X` (0.6 s) | Return to Main Menu |
| **Menu / 2D** | D-Pad | Arrow Keys / `WASD` | Navigate / Move |
| **Menu / 2D** | `A` / `B` | `Z`, `J`, `Space` / `X`, `K`, `Esc` | Select / Fire |
| **Chimera 3D** | `Up` / `Down` | `Up` / `Down` | Move forward / backward |
| **Chimera 3D** | `Left` / `Right` | `Left` / `Right` | Yaw turn |
| **Chimera 3D** | `A` + `Up` / `Down` | `Z` + `Up` / `Down` | Pitch up / down |
| **Chimera 3D** | `A` + `Left` / `Right` | `Z` + `Left` / `Right` | Strafe left / right |
| **Chimera 3D** | `B` + `Up` / `Down` | `X` + `Up` / `Down` | Rise / sink |
| **Chimera 3D** | `B` + `Left` / `Right` | `X` + `Left` / `Right` | Roll |

---

## Building

### RP2040 Firmware

Requires the [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk), `arm-none-eabi-gcc`, and CMake. Builds default to `Release` (`-O3`):

```bash
cmake -S . -B build -G Ninja
cmake --build build
```

Flash `build/PicoPortable.uf2` to the Pico over USB (BOOTSEL mode).

Useful compile-time overrides (in `src/engine/r3d/r3d_config.h` and `src/hardware/clock.h`):
- `-DR3D_SPI_HZ=30000000` — lower 3D SPI clock if breadboard wiring is unstable at 56.25 MHz
- `-DR3D_DUALCORE=0` — run single-core raster + stream (cuts static SRAM usage to ~161 KB)
- `-DR3D_PERSPECTIVE=0` — switch from perspective-correct to affine texture mapping

### Win32 Desktop Simulator (No Hardware Required)

The same C engine and games compile natively on Windows against a Win32/GDI virtual ILI9341 layer (with bit-exact integer 3D math parity):

```bat
build_sim.bat --run
```

Requires `gcc` (w64devkit / MinGW-w64 / MSYS2) on `PATH` or installed via the Pico SDK toolchain.

---

## Project Structure

```text
src/
├── PicoPortable.c           # System init, game registry, 90 FPS supervisor loop
├── hardware/
│   ├── clock.c / .h         # 225 MHz / 1.20 V PLL bring-up
│   ├── display.c / .h       # ILI9341 SPI1 driver + 4-slot DMA channel ring
│   └── buttons.c / .h       # Active-low GPIO button driver
├── engine/
│   ├── game_interface.h     # Unified game lifecycle contract
│   ├── graphics.c / .h      # 2D ping-pong DMA primitives, sprites, 5x7 font
│   ├── input_manager.c / .h # Edge detection and debounced quit combo
│   ├── main_menu.c / .h     # Dirty-rect launcher UI
│   ├── math2d.c / .h        # Vec2, Rect2D, AABB collision
│   ├── flash_store.c / .h   # Checksummed XIP flash persistence
│   └── r3d/                 # Chimera 3D fixed-point paletted rasterizer
└── games/
    ├── space_invaders/      # 2D Space Invaders
    └── chimera3d/           # 6-DoF 3D demo + procedural scene & atlas
simulator/                   # Win32/GDI virtual hardware layer
SDK_GUIDE.md                 # Developer guide and API reference
```

---

## Documentation & License

- **[SDK_GUIDE.md](SDK_GUIDE.md)** — Game Developer Guide, Engine API Reference (2D + `r3d`), and starter game template.
- **[LICENSE](LICENSE)** — MIT License.
