#ifndef GAME_INTERFACE_H
#define GAME_INTERFACE_H

#include <stdint.h>

typedef struct {
    const char* gameTitle;
    void (*init)(void);
    void (*update)(float deltaTime);
    void (*render)(void);
    void (*destroy)(void);
} Game;

#endif // GAME_INTERFACE_H