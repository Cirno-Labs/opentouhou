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

// Zero-initialize once. Add selects the first idle, non-decaying slot and
// plays AUDIO_EFFECT_SHOT only on success. Accepts X from 0 through 639.
bool ShotPool_Add(int16_t left, int16_t top);
void ShotPool_EraseAndReset(void);

// Moves, hit-tests and draws shots with stage PTN image 1. Called only by
// PelletPool_UpdateAndRender, between pellet motion and pellet drawing.
void ShotPool_UpdateAndRender(const PTN *sprites);
bool ShotPool_HitTestOrb(int32_t slot);

// Tests inclusive overlap with an 8 by 8 pellet, with two-pixel margins.
// First hit restores the shot, starts decay at 1 and plays
// AUDIO_EFFECT_SHOT_HIT.
bool ShotPool_HitTestPellet(int16_t left, int16_t top);

// Tests shot top-left against inclusive boss bounds. Width and height are
// visual hitbox dimensions minus the 16-pixel shot dimensions.
bool ShotPool_HitTestBoss(
    int16_t left, int16_t top, int16_t width_minus_shot,
    int16_t height_minus_shot);
