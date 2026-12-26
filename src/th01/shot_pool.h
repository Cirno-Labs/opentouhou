#pragma once

#include "th01/orb.h"

#define SHOTS_COUNT 8
#define SHOTS_PTN 1

typedef struct {
    int16_t left;
    int16_t top;
    bool moving;
    uint8_t decay_frame;
} SHOT;

typedef struct {
    SHOT slots[SHOTS_COUNT];
} SHOT_POOL;

extern const SHOT_POOL *const g_ShotPool;

// Zeroes the shots for a new world.
void ShotPool_Init(void);

// Validates stage sprite storage and image count before shot ticks.
RESULT ShotPool_ValidateSprites(const PTN *sprites);

// Takes the first idle slot for X 0..639, playing AUDIO_EFFECT_SHOT on success.
bool ShotPool_Add(int16_t left, int16_t top);
void ShotPool_EraseAndReset(void);

// Runs shots; only PelletPool_UpdateAndRender calls it, between pellet passes.
void ShotPool_UpdateAndRender(const PTN *sprites);
bool ShotPool_HitTestOrb(int32_t slot);

// Tests a pellet with two-pixel margins; a hit restores the shot and plays
// AUDIO_EFFECT_SHOT_HIT.
bool ShotPool_HitTestPellet(int16_t left, int16_t top);

// Tests against the boss bounds. size is the visual hitbox minus the shot's
// 16 pixels.
bool ShotPool_HitTestBoss(
    int16_t left, int16_t top, int16_t width_minus_shot,
    int16_t height_minus_shot);
