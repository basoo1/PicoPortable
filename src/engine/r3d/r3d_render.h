#ifndef R3D_RENDER_H
#define R3D_RENDER_H

#include <stdint.h>
#include <stdbool.h>
#include "r3d_types.h"

void r3dInit(const R3dScene* scene);
const R3dScene* r3dGetScene(void);

void r3dSetCamera(const R3dCamera* cam);
R3dCamera* r3dCamera(void);

void r3dRenderFrame(uint8_t* target);
const R3dFrameStats* r3dGetStats(void);

#endif // R3D_RENDER_H
