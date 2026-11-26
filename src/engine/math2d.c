#include "math2d.h"

Vec2 vec2Create(float x, float y) {
    Vec2 v = {x, y};
    return v;
}

Vec2 vec2Add(Vec2 a, Vec2 b) {
    Vec2 result = {a.x + b.x, a.y + b.y};
    return result;
}

Vec2 vec2Sub(Vec2 a, Vec2 b) {
    Vec2 result = {a.x - b.x, a.y - b.y};
    return result;
}

Vec2 vec2Scale(Vec2 v, float factor) {
    Vec2 result = {v.x * factor, v.y * factor};
    return result;
}

bool checkAABBCollision(Rect2D a, Rect2D b) {
    return (a.x < b.x + b.w &&
            a.x + a.w > b.x &&
            a.y < b.y + b.h &&
            a.y + a.h > b.y);
}

bool pointInRect(int16_t px, int16_t py, Rect2D rect) {
    return (px >= rect.x && px < rect.x + rect.w &&
            py >= rect.y && py < rect.y + rect.h);
}

int16_t clampInt16(int16_t val, int16_t min, int16_t max) {
    if (val < min) return min;
    if (val > max) return max;
    return val;
}

float clampFloat(float val, float min, float max) {
    if (val < min) return min;
    if (val > max) return max;
    return val;
}