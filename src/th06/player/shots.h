#pragma once

#include "th06/anm.h"

#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Fires, moves, hits and draws the shots of the player (player/character.h),
// from the shot type of its character (player/shot_type.h).

typedef struct PLAYER PLAYER;

#define PLAYER_BULLET_COUNT 0x50
#define PLAYER_LASER_COUNT 2

typedef enum {
    PLAYER_BULLET_STRAIGHT = 0,
    // Steers to homing_target for its first 40 frames, or speeds up to
    // 10 when there is none.
    PLAYER_BULLET_HOMING = 1,
    // Accelerates upwards. It keeps hitting after its first hit, with a
    // quarter of the damage and a larger size each time.
    PLAYER_BULLET_RISING = 2,
    // Stays on its option and reaches to the top of the play area, while
    // its entry of laser_timers runs.
    PLAYER_BULLET_LASER = 3,
} PLAYER_BULLET_TYPE;

typedef enum {
    PLAYER_BULLET_FREE = 0,
    PLAYER_BULLET_FLYING = 1,
    PLAYER_BULLET_HIT = 2, // freed when the hit script ends
} PLAYER_BULLET_STATE;

typedef struct {
    ANM_VM vm;
    VEC3 pos;
    VEC3 size;
    VEC3 velocity;
    float speed;
    float angle;
    TIMER timer;
    int16_t damage;
    PLAYER_BULLET_STATE state;
    PLAYER_BULLET_TYPE type;
    // Hold the laser of a PLAYER_BULLET_LASER: its entry of laser_timers,
    // its option from 1, and its horizontal offset from that option.
    int16_t laser;
    int16_t option;
    float laser_offset_x;
} PLAYER_BULLET;

// Starts the fire timer of player from 0 unless it runs.
void Player_StartFiring(PLAYER *player);

// Runs the fire timer, firing on each new frame except during a bomb of
// Marisa B, and stops it after 30 frames or while dying or respawning.
void Player_UpdateFiring(PLAYER *player);

// Runs down the laser timers and moves the bullets by their type.
void Player_UpdateShots(PLAYER *player);

// Draws the bullets in state, in the play area.
void Player_DrawShots(PLAYER *player, PLAYER_BULLET_STATE state);

// Returns the damage that the shots of player and the bomb deal this
// frame to the box of size centered on pos, an enemy. Each shot that
// touches the box deals its damage, or a third of it (at least 1) during
// a bomb. A straight or homing shot then stops; a rising shot keeps
// going, weaker.
// Sets *hit_by_bomb to whether a box of a running bomb touched it.
int32_t Player_CalcShotDamage(
    PLAYER *player, VEC3 pos, VEC3 size, bool *hit_by_bomb);
