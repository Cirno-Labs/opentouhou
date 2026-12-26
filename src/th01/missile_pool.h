#pragma once

#include "th01/player.h"

#include "pc98/zun/math16.h"

// Clears all state for a new gameplay session.
void MissilePool_Init(void);

// Validates boss3_m.ptn: images 0..3 are missiles, 4 the explosion.
RESULT MissilePool_ValidateSprites(const PTN *sprites);

// Adds a missile with finite velocities; false when the pool is full.
bool MissilePool_Add(
    int16_t left, int16_t top, double velocity_x, double velocity_y,
    int8_t reserved);

// Clears flags only, without restoring pixels or clearing history.
void MissilePool_Reset(void);

// Runs every missile; frame_rand bit 0 picks the slots that draw and explode.
void MissilePool_UpdateAndRender(uint16_t frame_rand, const PTN *sprites);
