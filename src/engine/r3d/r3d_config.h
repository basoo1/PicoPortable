#ifndef R3D_CONFIG_H
#define R3D_CONFIG_H

// Build options (override with -D<name>=<value>)
#ifndef R3D_SIMULATOR
#define R3D_SIMULATOR 0
#endif

// 1 = RP2040 SIO hardware divider; 0 = software C division fallback.
#ifndef R3D_SIO_DIVIDER
#define R3D_SIO_DIVIDER 1
#endif

// 1 = core 1 expands and streams frame N over SPI while core 0 rasterizes N+1.
#ifndef R3D_DUALCORE
#define R3D_DUALCORE 1
#endif

// 1 = perspective-correct UV planes (u/z, v/z, 1/z) with span subdivision.
// 0 = affine UV fallback.
#ifndef R3D_PERSPECTIVE
#define R3D_PERSPECTIVE 1
#endif

// Viewport
#define R3D_VIEW_W 240
#define R3D_VIEW_H 320
#define R3D_FRAME_PIXELS (R3D_VIEW_W * R3D_VIEW_H)

#if R3D_DUALCORE && !R3D_SIMULATOR
#define R3D_FRAME_BUFFERS 2
#else
#define R3D_FRAME_BUFFERS 1
#endif

// Projection & clipping
#define R3D_CX (R3D_VIEW_W / 2)
#define R3D_CY (R3D_VIEW_H / 2)
#define R3D_FOCAL 156          // ~75 deg horizontal FOV at 240 px width
#define R3D_NEAR_Q16 8192      // 0.125 world units in Q16.16
#define R3D_MAX_CLIP_VERTS 10  // quad + up to 5 frustum clip planes = 9 max

// Static scene pools (no heap allocation)
#define R3D_MAX_VERTS 2048
#define R3D_MAX_QUADS 768
#define R3D_MAX_MODELS 4
#define R3D_MAX_MODEL_VERTS 64
#define R3D_MAX_MODEL_QUADS 64
#define R3D_MAX_INSTANCES 8

// 1D scanline span occlusion pool (6 bytes/segment -> ~18 KB)
#define R3D_SPAN_POOL 3072

// 64x64 atlas = 16 textures of 16x16 texels (4-bit color index per byte)
#define R3D_ATLAS_W 64
#define R3D_ATLAS_H 64
#define R3D_ATLAS_SIZE (R3D_ATLAS_W * R3D_ATLAS_H)
#define R3D_TEX_SIZE 16
#define R3D_TEX_COUNT 16

// 256-entry palette: [0..223] 14 shade bands x 16 colors, [240..247] UI colors
#define R3D_SHADE_BANDS 14
#define R3D_UI_BASE 240
#define R3D_UI_WHITE (R3D_UI_BASE + 0)
#define R3D_UI_BLACK (R3D_UI_BASE + 1)
#define R3D_UI_RED (R3D_UI_BASE + 2)
#define R3D_UI_GREEN (R3D_UI_BASE + 3)
#define R3D_UI_YELLOW (R3D_UI_BASE + 4)
#define R3D_UI_CYAN (R3D_UI_BASE + 5)
#define R3D_UI_MAGENTA (R3D_UI_BASE + 6)
#define R3D_UI_GRAY (R3D_UI_BASE + 7)
#define R3D_VOID_COLOR (R3D_UI_BASE + 1)

// Directional light (Q1.14) and distance attenuation
#define R3D_LIGHT_X 4719
#define R3D_LIGHT_Y 12288
#define R3D_LIGHT_Z 6291
#define R3D_AMBIENT_SHADE 4
#define R3D_FOG_START 12
#define R3D_FOG_RANGE 40

// SPI1 clock for 3D streaming (clk_peri/4 at 225 MHz = 56.25 MHz).
// Drop to 30000000 if panel wiring cannot sustain 56.25 MHz.
#define R3D_SPI_HZ 56250000
#define R3D_LINE_BUFFERS 4

#endif // R3D_CONFIG_H
