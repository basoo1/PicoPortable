#ifndef SPRITES_SPACE_INVADERS_H
#define SPRITES_SPACE_INVADERS_H

#include <stdint.h>
#include "engine/graphics.h"

#define CANNON_WIDTH   13
#define CANNON_HEIGHT  8
#define INVADER_WIDTH  11
#define INVADER_HEIGHT 8
#define UFO_WIDTH      16
#define UFO_HEIGHT     7

#define T COLOR_TRANSPARENT
#define W COLOR_WHITE
#define G COLOR_GREEN
#define R COLOR_RED

// Green Player Cannon
static const uint16_t cannonSprite[CANNON_WIDTH * CANNON_HEIGHT] = {
    T,T,T,T,T,T,G,T,T,T,T,T,T,
    T,T,T,T,T,G,G,G,T,T,T,T,T,
    T,T,T,T,T,G,G,G,T,T,T,T,T,
    T,G,G,G,G,G,G,G,G,G,G,G,T,
    G,G,G,G,G,G,G,G,G,G,G,G,G,
    G,G,G,G,G,G,G,G,G,G,G,G,G,
    G,G,G,G,G,G,G,G,G,G,G,G,G,
    G,G,G,G,G,G,G,G,G,G,G,G,G
};

// Mystery UFO (Red)
static const uint16_t ufoSprite[UFO_WIDTH * UFO_HEIGHT] = {
    T,T,T,T,T,R,R,R,R,R,R,T,T,T,T,T,
    T,T,T,R,R,R,R,R,R,R,R,R,R,T,T,T,
    T,T,R,R,R,R,R,R,R,R,R,R,R,R,T,T,
    T,R,R,T,R,R,T,R,R,T,R,R,T,R,R,T,
    R,R,R,R,R,R,R,R,R,R,R,R,R,R,R,R,
    T,T,T,R,R,R,T,T,T,T,R,R,R,T,T,T,
    T,T,R,T,T,T,T,T,T,T,T,T,T,R,T,T
};

// Top Row: Squid
static const uint16_t squidF1[INVADER_WIDTH * INVADER_HEIGHT] = {
    T,T,T,T,R,R,R,T,T,T,T,
    T,T,T,R,R,R,R,R,T,T,T,
    T,T,R,R,R,R,R,R,R,T,T,
    T,R,R,T,R,R,R,T,R,R,T,
    R,R,R,R,R,R,R,R,R,R,R,
    T,T,T,R,R,T,R,R,T,T,T,
    T,T,R,R,T,T,T,R,R,T,T,
    R,R,T,T,T,T,T,T,T,R,R
};
static const uint16_t squidF2[INVADER_WIDTH * INVADER_HEIGHT] = {
    T,T,T,T,R,R,R,T,T,T,T,
    T,T,T,R,R,R,R,R,T,T,T,
    T,T,R,R,R,R,R,R,R,T,T,
    T,R,R,T,R,R,R,T,R,R,T,
    R,R,R,R,R,R,R,R,R,R,R,
    T,T,R,T,T,T,T,T,R,T,T,
    T,R,T,T,R,R,R,T,T,R,T,
    T,T,R,R,T,T,T,R,R,T,T
};

// Middle Rows: Crab
static const uint16_t crabF1[INVADER_WIDTH * INVADER_HEIGHT] = {
    T,T,W,T,T,T,T,T,W,T,T,
    T,T,T,W,T,T,T,W,T,T,T,
    T,T,W,W,W,W,W,W,W,T,T,
    T,W,W,T,W,W,W,T,W,W,T,
    W,W,W,W,W,W,W,W,W,W,W,
    W,T,W,W,W,W,W,W,W,T,W,
    W,T,W,T,T,T,T,T,W,T,W,
    T,T,T,W,W,T,W,W,T,T,T
};
static const uint16_t crabF2[INVADER_WIDTH * INVADER_HEIGHT] = {
    T,T,W,T,T,T,T,T,W,T,T,
    W,T,T,W,T,T,T,W,T,T,W,
    W,T,W,W,W,W,W,W,W,T,W,
    W,W,W,T,W,W,W,T,W,W,W,
    W,W,W,W,W,W,W,W,W,W,W,
    T,W,W,W,W,W,W,W,W,W,T,
    T,T,W,T,T,T,T,T,W,T,T,
    T,W,T,T,T,T,T,T,T,W,T
};

// Bottom Rows: Octopus
static const uint16_t octopusF1[INVADER_WIDTH * INVADER_HEIGHT] = {
    T,T,T,T,G,G,G,T,T,T,T,
    T,T,G,G,G,G,G,G,G,T,T,
    T,G,G,G,G,G,G,G,G,G,T,
    G,G,G,T,G,G,G,T,G,G,G,
    G,G,G,G,G,G,G,G,G,G,G,
    T,T,T,G,G,T,G,G,T,T,T,
    T,T,G,G,T,T,T,G,G,T,T,
    G,G,T,T,T,T,T,T,T,G,G
};
static const uint16_t octopusF2[INVADER_WIDTH * INVADER_HEIGHT] = {
    T,T,T,T,G,G,G,T,T,T,T,
    T,T,G,G,G,G,G,G,G,T,T,
    T,T,G,G,G,G,G,G,G,T,T,
    G,G,G,T,G,G,G,T,G,G,G,
    G,G,G,G,G,G,G,G,G,G,G,
    T,T,G,G,G,G,G,G,G,T,T,
    T,G,G,T,T,T,T,T,G,G,T,
    T,T,G,G,T,T,T,G,G,T,T
};

// Classic Arcade Curved Bunker Shape (16x10 Bitmap Mask)
static const uint16_t bunkerArcadeShape[10] = {
    0x3FFC, // ..111111111111..
    0x7FFE, // .11111111111111.
    0xFFFF, // 1111111111111111
    0xFFFF, // 1111111111111111
    0xFFFF, // 1111111111111111
    0xFC3F, // 111111....111111
    0xF81F, // 11111......11111
    0xF00F, // 1111........1111
    0xF00F, // 1111........1111
    0xF00F  // 1111........1111
};

#undef T
#undef W
#undef G
#undef R

#endif // SPRITES_SPACE_INVADERS_H