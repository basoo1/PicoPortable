#ifndef MATH2D_H
#define MATH2D_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    float x;
    float y;
} Vec2;

typedef struct {
    int16_t x;
    int16_t y;
    int16_t w;
    int16_t h;
} Rect2D;

Vec2 vec2Create(float x, float y);
Vec2 vec2Add(Vec2 a, Vec2 b);
Vec2 vec2Sub(Vec2 a, Vec2 b);
Vec2 vec2Scale(Vec2 v, float factor);

bool checkAABBCollision(Rect2D a, Rect2D b);
bool pointInRect(int16_t px, int16_t py, Rect2D rect);

int16_t clampInt16(int16_t val, int16_t min, int16_t max);
float clampFloat(float val, float min, float max);

#endif // MATH2D_H