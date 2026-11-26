#include <stdio.h>
#include <stdlib.h>
#include "pico/stdlib.h"
#include "space_invaders.h"
#include "sprites_space_invaders.h"
#include "engine/graphics.h"
#include "engine/input_manager.h"
#include "engine/math2d.h"
#include "engine/flash_store.h"

#define SCALE 2
#define SCALED_CANNON_W   (CANNON_WIDTH * SCALE)
#define SCALED_CANNON_H   (CANNON_HEIGHT * SCALE)
#define SCALED_INVADER_W  (INVADER_WIDTH * SCALE)
#define SCALED_INVADER_H  (INVADER_HEIGHT * SCALE)
#define SCALED_UFO_W      (UFO_WIDTH * SCALE)
#define SCALED_UFO_H      (UFO_HEIGHT * SCALE)

#define INVADER_ROWS 5
#define INVADER_COLS 5
#define NUM_BUNKERS 4
#define BUNKER_PIXEL_W 16
#define BUNKER_PIXEL_H 10
#define MAX_ALIEN_LASERS 2

// Pacing & Speed Standards (Pixels per Second)
#define PLAYER_SPEED_PPS        140.0f
#define PLAYER_LASER_SPEED_PPS  300.0f
#define ALIEN_LASER_SPEED_PPS   150.0f
#define UFO_SPEED_PPS           80.0f

typedef struct {
    float x, y;
    int16_t prevX, prevY;
    bool active;
    bool prevActive;
} Laser;

typedef struct {
    int16_t x, y, prevX, prevY;
    bool alive;
    uint8_t row;
} Invader;

typedef struct {
    int16_t x, y;
    bool pixels[BUNKER_PIXEL_H][BUNKER_PIXEL_W];
} Bunker;

typedef struct {
    float x, y;
    int16_t prevX;
    float speed;
    bool active;
} UFO;

static float playerX;
static int16_t playerY, prevPlayerX;
static Laser playerLaser;
static Laser alienLasers[MAX_ALIEN_LASERS];
static Invader invaders[INVADER_ROWS][INVADER_COLS];
static Bunker bunkers[NUM_BUNKERS];
static UFO ufo;

static int16_t gridXOffset, gridYOffset;
static int8_t invaderDir;
static uint8_t animFrame;

// Real-time delta accumulators
static float marchTimerAccumulator;
static float marchStepInterval;
static float alienShootTimer;
static float alienShootInterval;
static float ufoSpawnTimer;

static uint32_t score;
static uint16_t level;
static int8_t lives;
static int aliveCount;
static uint8_t gameState; // 0: Playing, 1: Game Over

static uint32_t prevScore = 9999;
static uint16_t prevLevel = 9999;
static int8_t prevLives = -1;
static uint32_t highScore = 0;

static void drawTextCentered(int16_t y, const char* text, uint16_t color, uint8_t scale) {
    int len = 0;
    while (text[len]) len++;
    if (len == 0) return;
    int textWidth = (len * 5 + (len - 1)) * scale;
    int x = (DISPLAY_WIDTH - textWidth) / 2;
    drawText(x, y, text, color, scale);
}

static void triggerGameOver(void) {
    gameState = 1;
    if (score >= highScore) {
        highScore = score;
        flashStoreSaveHighScore(1, highScore);
    }
}

static void drawBunkersInitial(void) {
    for (int b = 0; b < NUM_BUNKERS; b++) {
        for (int r = 0; r < BUNKER_PIXEL_H; r++) {
            for (int c = 0; c < BUNKER_PIXEL_W; c++) {
                if (bunkers[b].pixels[r][c]) {
                    drawRect(bunkers[b].x + c * 2, bunkers[b].y + r * 2, 2, 2, 0x8410);
                }
            }
        }
    }
}

static void resetBunkersData(void) {
    for (int b = 0; b < NUM_BUNKERS; b++) {
        bunkers[b].x = 32 + b * (BUNKER_PIXEL_W * 2 + 16);
        bunkers[b].y = 225;
        for (int r = 0; r < BUNKER_PIXEL_H; r++) {
            uint16_t rowMask = bunkerArcadeShape[r];
            for (int c = 0; c < BUNKER_PIXEL_W; c++) {
                bunkers[b].pixels[r][c] = (rowMask & (1 << (15 - c))) != 0;
            }
        }
    }
}

static void calculateMarchInterval(void) {
    // Dynamic arcade march delay scaling (0.035s to 0.85s per step)
    float calculated = (aliveCount * 0.034f) - ((level - 1) * 0.005f);
    marchStepInterval = calculated > 0.035f ? calculated : 0.035f;
}

static void resetInvadersData(void) {
    aliveCount = INVADER_ROWS * INVADER_COLS;
    invaderDir = 1;
    gridXOffset = 0;
    gridYOffset = 35;
    animFrame = 0;
    marchTimerAccumulator = 0.0f;
    calculateMarchInterval();

    for (int r = 0; r < INVADER_ROWS; r++) {
        for (int c = 0; c < INVADER_COLS; c++) {
            invaders[r][c].row = r;
            invaders[r][c].x = 46 + c * (SCALED_INVADER_W + 10);
            invaders[r][c].y = gridYOffset + r * (SCALED_INVADER_H + 8);
            invaders[r][c].prevX = invaders[r][c].x;
            invaders[r][c].prevY = invaders[r][c].y;
            invaders[r][c].alive = true;
        }
    }
}

static void nextLevel(void) {
    level++;
    drawRect(0, 22, DISPLAY_WIDTH, 275, COLOR_BLACK);

    playerLaser.active = false;
    playerLaser.prevActive = false;
    for (int i = 0; i < MAX_ALIEN_LASERS; i++) {
        alienLasers[i].active = false;
        alienLasers[i].prevActive = false;
    }
    ufo.active = false;
    ufo.prevX = -SCALED_UFO_W;

    resetInvadersData();
    resetBunkersData();
    drawBunkersInitial();
}

static void spaceInvadersInit(void) {
    fillDisplayScreen(COLOR_BLACK);
    gameState = 0;
    score = 0;
    level = 1;
    lives = 3;

    highScore = flashStoreGetHighScore(1);

    prevScore = 9999;
    prevLevel = 9999;
    prevLives = -1;

    playerX = (float)((DISPLAY_WIDTH - SCALED_CANNON_W) / 2);
    playerY = 275;
    prevPlayerX = (int16_t)playerX;

    playerLaser.active = false;
    playerLaser.prevActive = false;

    for (int i = 0; i < MAX_ALIEN_LASERS; i++) {
        alienLasers[i].active = false;
        alienLasers[i].prevActive = false;
    }

    ufo.active = false;
    ufo.x = -SCALED_UFO_W;
    ufo.prevX = -SCALED_UFO_W;
    ufoSpawnTimer = 0.0f;
    alienShootTimer = 0.0f;
    alienShootInterval = 0.8f;

    resetInvadersData();
    resetBunkersData();

    drawBunkersInitial();
    drawRect(0, 298, DISPLAY_WIDTH, 2, COLOR_GREEN);
}

static void spaceInvadersUpdate(float deltaTime) {
    if (gameState != 0) {
        if (isButtonJustPressed(buttonA)) spaceInvadersInit();
        return;
    }

    // Cache state for trailing-edge screen clears
    prevPlayerX = (int16_t)playerX;
    playerLaser.prevX = (int16_t)playerLaser.x;
    playerLaser.prevY = (int16_t)playerLaser.y;
    playerLaser.prevActive = playerLaser.active;

    for (int i = 0; i < MAX_ALIEN_LASERS; i++) {
        alienLasers[i].prevX = (int16_t)alienLasers[i].x;
        alienLasers[i].prevY = (int16_t)alienLasers[i].y;
        alienLasers[i].prevActive = alienLasers[i].active;
    }

    // 1. Framerate-Independent Player Movement
    float moveStep = PLAYER_SPEED_PPS * deltaTime;
    if (isButtonDown(buttonLeft)) {
        playerX = clampFloat(playerX - moveStep, 2.0f, (float)(DISPLAY_WIDTH - SCALED_CANNON_W - 2));
    }
    if (isButtonDown(buttonRight)) {
        playerX = clampFloat(playerX + moveStep, 2.0f, (float)(DISPLAY_WIDTH - SCALED_CANNON_W - 2));
    }

    // 2. Player Firing
    if (isButtonJustPressed(buttonA) && !playerLaser.active) {
        playerLaser.active = true;
        playerLaser.x = (float)((int16_t)playerX + (SCALED_CANNON_W / 2) - 1);
        playerLaser.y = (float)(playerY - 6);
        playerLaser.prevX = (int16_t)playerLaser.x;
        playerLaser.prevY = (int16_t)playerLaser.y;
    }

    // 3. UFO Time-Gated Spawn & Movement
    ufoSpawnTimer += deltaTime;
    if (!ufo.active && ufoSpawnTimer >= 15.0f) {
        ufoSpawnTimer = 0.0f;
        if ((rand() % 100) < 60) {
            ufo.active = true;
            ufo.x = -SCALED_UFO_W;
            ufo.y = 22.0f;
            ufo.speed = UFO_SPEED_PPS;
            ufo.prevX = -SCALED_UFO_W;
        }
    }

    if (ufo.active) {
        ufo.prevX = (int16_t)ufo.x;
        ufo.x += ufo.speed * deltaTime;

        if (ufo.x >= DISPLAY_WIDTH) {
            ufo.active = false;
        }

        if (playerLaser.active) {
            Rect2D pLaserRect = { (int16_t)playerLaser.x, (int16_t)playerLaser.y, 3, 8 };
            Rect2D ufoRect = { (int16_t)ufo.x, (int16_t)ufo.y, SCALED_UFO_W, SCALED_UFO_H };
            if (checkAABBCollision(pLaserRect, ufoRect)) {
                ufo.active = false;
                playerLaser.active = false;
                score += 300;
                if (score > highScore) highScore = score;
            }
        }
    }

    // 4. Alien Firing (Time-Gated)
    alienShootTimer += deltaTime;
    float currentShootInterval = 0.75f - ((level - 1) * 0.05f);
    if (currentShootInterval < 0.20f) currentShootInterval = 0.20f;

    if (alienShootTimer >= currentShootInterval) {
        alienShootTimer = 0.0f;
        int col = rand() % INVADER_COLS;
        for (int r = INVADER_ROWS - 1; r >= 0; r--) {
            if (invaders[r][col].alive) {
                for (int i = 0; i < MAX_ALIEN_LASERS; i++) {
                    if (!alienLasers[i].active) {
                        alienLasers[i].active = true;
                        alienLasers[i].x = (float)(invaders[r][col].x + (SCALED_INVADER_W / 2) - 1);
                        alienLasers[i].y = (float)(invaders[r][col].y + SCALED_INVADER_H);
                        alienLasers[i].prevX = (int16_t)alienLasers[i].x;
                        alienLasers[i].prevY = (int16_t)alienLasers[i].y;
                        break;
                    }
                }
                break;
            }
        }
    }

    // 5. Player Laser Update & Collision
    if (playerLaser.active) {
        playerLaser.y -= PLAYER_LASER_SPEED_PPS * deltaTime;
        if (playerLaser.y <= 10.0f) {
            playerLaser.active = false;
        } else {
            Rect2D pLaserRect = { (int16_t)playerLaser.x, (int16_t)playerLaser.y, 3, 8 };
            for (int r = 0; r < INVADER_ROWS; r++) {
                for (int c = 0; c < INVADER_COLS; c++) {
                    if (invaders[r][c].alive && playerLaser.active) {
                        Rect2D invaderRect = { invaders[r][c].x, invaders[r][c].y, SCALED_INVADER_W, SCALED_INVADER_H };
                        if (checkAABBCollision(pLaserRect, invaderRect)) {
                            invaders[r][c].alive = false;
                            playerLaser.active = false;
                            drawRect(invaders[r][c].x, invaders[r][c].y, SCALED_INVADER_W, SCALED_INVADER_H, COLOR_BLACK);
                            score += (r == 0) ? 30 : (r < 3) ? 20 : 10;
                            if (score > highScore) highScore = score;
                            aliveCount--;
                            calculateMarchInterval();

                            if (aliveCount == 0) {
                                nextLevel();
                                return;
                            }
                        }
                    }
                }
            }
        }
    }

    // 6. Alien Lasers Update
    for (int i = 0; i < MAX_ALIEN_LASERS; i++) {
        if (alienLasers[i].active) {
            alienLasers[i].y += ALIEN_LASER_SPEED_PPS * deltaTime;
            if (alienLasers[i].y >= 290.0f) {
                alienLasers[i].active = false;
            }
        }
    }

    // 7. Bunker Pixel Erosion
    for (int b = 0; b < NUM_BUNKERS; b++) {
        int16_t bx = bunkers[b].x;
        int16_t by = bunkers[b].y;
        Rect2D bunkerBounds = { bx, by, BUNKER_PIXEL_W * 2, BUNKER_PIXEL_H * 2 };

        if (playerLaser.active) {
            Rect2D pLaserRect = { (int16_t)playerLaser.x, (int16_t)playerLaser.y, 3, 8 };
            if (checkAABBCollision(pLaserRect, bunkerBounds)) {
                int col = ((int16_t)playerLaser.x - bx) / 2;
                int row = ((int16_t)playerLaser.y - by) / 2;
                col = clampInt16(col, 0, BUNKER_PIXEL_W - 1);
                row = clampInt16(row, 0, BUNKER_PIXEL_H - 1);

                if (bunkers[b].pixels[row][col]) {
                    for (int dr = -1; dr <= 1; dr++) {
                        for (int dc = -1; dc <= 1; dc++) {
                            int nr = row + dr;
                            int nc = col + dc;
                            if (nr >= 0 && nr < BUNKER_PIXEL_H && nc >= 0 && nc < BUNKER_PIXEL_W) {
                                if (bunkers[b].pixels[nr][nc]) {
                                    bunkers[b].pixels[nr][nc] = false;
                                    drawRect(bx + nc * 2, by + nr * 2, 2, 2, COLOR_BLACK);
                                }
                            }
                        }
                    }
                    playerLaser.active = false;
                }
            }
        }

        for (int l = 0; l < MAX_ALIEN_LASERS; l++) {
            if (alienLasers[l].active) {
                Rect2D aLaserRect = { (int16_t)alienLasers[l].x, (int16_t)alienLasers[l].y, 3, 8 };
                if (checkAABBCollision(aLaserRect, bunkerBounds)) {
                    int col = ((int16_t)alienLasers[l].x - bx) / 2;
                    int row = ((int16_t)alienLasers[l].y - by) / 2;
                    col = clampInt16(col, 0, BUNKER_PIXEL_W - 1);
                    row = clampInt16(row, 0, BUNKER_PIXEL_H - 1);

                    if (bunkers[b].pixels[row][col]) {
                        for (int dr = -1; dr <= 1; dr++) {
                            for (int dc = -1; dc <= 1; dc++) {
                                int nr = row + dr;
                                int nc = col + dc;
                                if (nr >= 0 && nr < BUNKER_PIXEL_H && nc >= 0 && nc < BUNKER_PIXEL_W) {
                                    if (bunkers[b].pixels[nr][nc]) {
                                        bunkers[b].pixels[nr][nc] = false;
                                        drawRect(bx + nc * 2, by + nr * 2, 2, 2, COLOR_BLACK);
                                    }
                                }
                            }
                        }
                        alienLasers[l].active = false;
                    }
                }
            }
        }
    }

    // 8. Player Collision
    Rect2D playerRect = { (int16_t)playerX, playerY, SCALED_CANNON_W, SCALED_CANNON_H };
    for (int i = 0; i < MAX_ALIEN_LASERS; i++) {
        if (alienLasers[i].active) {
            Rect2D aLaserRect = { (int16_t)alienLasers[i].x, (int16_t)alienLasers[i].y, 3, 8 };
            if (checkAABBCollision(aLaserRect, playerRect)) {
                alienLasers[i].active = false;
                lives--;
                if (lives <= 0) {
                    triggerGameOver();
                    return;
                }
            }
        }
    }

    // 9. Framerate-Independent Marching Grid Step Logic
    marchTimerAccumulator += deltaTime;
    if (marchTimerAccumulator >= marchStepInterval) {
        marchTimerAccumulator -= marchStepInterval;
        animFrame ^= 1;

        bool hitWall = false;
        for (int r = 0; r < INVADER_ROWS; r++) {
            for (int c = 0; c < INVADER_COLS; c++) {
                if (invaders[r][c].alive) {
                    if ((invaders[r][c].x <= 5 && invaderDir < 0) ||
                        (invaders[r][c].x >= (DISPLAY_WIDTH - SCALED_INVADER_W - 5) && invaderDir > 0)) {
                        hitWall = true;
                        break;
                    }
                }
            }
            if (hitWall) break;
        }

        if (hitWall) {
            invaderDir *= -1;
            gridYOffset += 6;
        } else {
            gridXOffset += invaderDir * 4;
        }

        for (int r = 0; r < INVADER_ROWS; r++) {
            for (int c = 0; c < INVADER_COLS; c++) {
                if (invaders[r][c].alive) {
                    invaders[r][c].prevX = invaders[r][c].x;
                    invaders[r][c].prevY = invaders[r][c].y;
                    invaders[r][c].x = 46 + c * (SCALED_INVADER_W + 10) + gridXOffset;
                    invaders[r][c].y = gridYOffset + r * (SCALED_INVADER_H + 8);

                    if (invaders[r][c].y + SCALED_INVADER_H >= playerY) {
                        triggerGameOver();
                        return;
                    }
                }
            }
        }
    }
}

static void spaceInvadersRender(void) {
    if (gameState != 0) {
        char msg[32];
        drawTextCentered(100, "GAME OVER", COLOR_RED, 2);
        sprintf(msg, "SCORE: %04lu", (unsigned long)score);
        drawTextCentered(130, msg, COLOR_GREEN, 2);
        sprintf(msg, "HI-SCORE: %04lu", (unsigned long)highScore);
        drawTextCentered(155, msg, COLOR_YELLOW, 2);
        sprintf(msg, "LEVEL: %u", level);
        drawTextCentered(180, msg, COLOR_WHITE, 1);
        drawTextCentered(210, "PRESS A TO RESTART", COLOR_YELLOW, 1);
        return;
    }

    // Render UFO
    int16_t curUfoX = (int16_t)ufo.x;
    if (ufo.active) {
        if (curUfoX > ufo.prevX && ufo.prevX >= 0) {
            drawRect(ufo.prevX, (int16_t)ufo.y, curUfoX - ufo.prevX, SCALED_UFO_H, COLOR_BLACK);
        }
        drawSpriteScaled(curUfoX, (int16_t)ufo.y, UFO_WIDTH, UFO_HEIGHT, SCALE, ufoSprite);
        ufo.prevX = curUfoX;
    } else if (ufo.prevX != -SCALED_UFO_W) {
        drawRect(ufo.prevX, (int16_t)ufo.y, SCALED_UFO_W, SCALED_UFO_H, COLOR_BLACK);
        ufo.prevX = -SCALED_UFO_W;
    }

    // Render Player Cannon
    int16_t curPlayerX = (int16_t)playerX;
    if (curPlayerX > prevPlayerX) {
        drawRect(prevPlayerX, playerY, curPlayerX - prevPlayerX, SCALED_CANNON_H, COLOR_BLACK);
    } else if (curPlayerX < prevPlayerX) {
        drawRect(curPlayerX + SCALED_CANNON_W, playerY, prevPlayerX - curPlayerX, SCALED_CANNON_H, COLOR_BLACK);
    }
    drawSpriteScaled(curPlayerX, playerY, CANNON_WIDTH, CANNON_HEIGHT, SCALE, cannonSprite);

    // Render Player Laser
    if (playerLaser.prevActive) {
        drawRect(playerLaser.prevX, playerLaser.prevY, 3, 8, COLOR_BLACK);
    }
    if (playerLaser.active) {
        drawRect((int16_t)playerLaser.x, (int16_t)playerLaser.y, 3, 8, COLOR_WHITE);
    }

    // Render Alien Lasers
    for (int i = 0; i < MAX_ALIEN_LASERS; i++) {
        if (alienLasers[i].prevActive) {
            drawRect(alienLasers[i].prevX, alienLasers[i].prevY, 3, 8, COLOR_BLACK);
        }
        if (alienLasers[i].active) {
            drawRect((int16_t)alienLasers[i].x, (int16_t)alienLasers[i].y, 3, 8, COLOR_YELLOW);
        }
    }

    // Render Invaders
    for (int r = 0; r < INVADER_ROWS; r++) {
        for (int c = 0; c < INVADER_COLS; c++) {
            if (invaders[r][c].alive) {
                int16_t ix = invaders[r][c].x;
                int16_t iy = invaders[r][c].y;
                int16_t pix = invaders[r][c].prevX;
                int16_t piy = invaders[r][c].prevY;

                if (iy > piy) {
                    drawRect(pix, piy, SCALED_INVADER_W, iy - piy, COLOR_BLACK);
                } else if (ix > pix) {
                    drawRect(pix, piy, ix - pix, SCALED_INVADER_H, COLOR_BLACK);
                } else if (ix < pix) {
                    drawRect(ix + SCALED_INVADER_W, piy, pix - ix, SCALED_INVADER_H, COLOR_BLACK);
                }

                invaders[r][c].prevX = ix;
                invaders[r][c].prevY = iy;

                const uint16_t* sprite = (r == 0) ? (animFrame ? squidF2 : squidF1) :
                                         (r < 3)  ? (animFrame ? crabF2 : crabF1) :
                                                    (animFrame ? octopusF2 : octopusF1);

                drawSpriteScaled(ix, iy, INVADER_WIDTH, INVADER_HEIGHT, SCALE, sprite);
            }
        }
    }

    // Render Bottom HUD
    if (lives != prevLives || score != prevScore || level != prevLevel) {
        prevLives = lives;
        prevScore = score;
        prevLevel = level;
        drawRect(5, 303, DISPLAY_WIDTH - 10, 14, COLOR_BLACK);

        for (int i = 0; i < lives; i++) {
            drawSprite(10 + i * (CANNON_WIDTH + 6), 305, CANNON_WIDTH, CANNON_HEIGHT, cannonSprite);
        }

        char lvlBuf[16];
        sprintf(lvlBuf, "LVL %u", level);
        int lvlLen = 0;
        while (lvlBuf[lvlLen]) lvlLen++;
        int lvlWidth = (lvlLen * 5 + (lvlLen - 1)) * 2;
        drawText((DISPLAY_WIDTH - lvlWidth) / 2, 303, lvlBuf, COLOR_GREEN, 2);

        char scoreBuf[16];
        sprintf(scoreBuf, "%04lu", (unsigned long)score);
        sprintf(scoreBuf, "%04lu", (unsigned long)score);
        drawText(DISPLAY_WIDTH - 60, 303, scoreBuf, COLOR_GREEN, 2);
    }
}

static void spaceInvadersDestroy(void) {
    fillDisplayScreen(COLOR_BLACK);
}

const Game spaceInvadersGame = {
    .gameTitle = "Space Invaders",
    .init = spaceInvadersInit,
    .update = spaceInvadersUpdate,
    .render = spaceInvadersRender,
    .destroy = spaceInvadersDestroy
};