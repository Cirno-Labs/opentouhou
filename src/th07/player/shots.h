#pragma once

#include "th07/anm.h"
#include "th07/player/shot_type.h"

#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Fires, moves, hits and draws the shots of the player (player/character.h),
// from the shot types of its character.

typedef struct PLAYER PLAYER;

#define PLAYER_BULLET_COUNT 0x60
#define PLAYER_LASER_COUNT 3
#define PLAYER_TRAIL_COUNT 16

typedef enum {
    PLAYER_BULLET_FREE = 0,
    PLAYER_BULLET_FLYING = 1,
    PLAYER_BULLET_HIT = 2, // freed when the hit script ends
} PLAYER_BULLET_STATE;

typedef struct {
    ANM_VM vm;
    VEC3 pos;
    VEC3 trail[PLAYER_TRAIL_COUNT]; // newest first
    VEC3 size;
    // A laser keeps its horizontal offset in z, which later shots in the
    // slot keep.
    VEC3 velocity;
    float speed;
    float angle;
    TIMER timer;
    int16_t damage;
    PLAYER_BULLET_STATE state;
    SHOT_KIND kind;
    // Hold the laser of a laser or trail laser: its entry of lasers and
    // its option from 1.
    int16_t laser;
    int16_t option;
    int16_t trail_length; // the trail points that a trail laser uses
    const SHOT *shot; // the shot fired into the bullet
} PLAYER_BULLET;

// Holds a laser: the frames left, its bullet while one flies, and the shot
// that fired it.
typedef struct {
    TIMER timer;
    PLAYER_BULLET *bullet;
    const SHOT *shot;
} PLAYER_LASER;

// Starts the fire timer of player from 0 unless it runs.
void Player_StartFiring(PLAYER *player);

// Runs the fire timer, firing on each new frame except during a bomb of
// Marisa B, and stops it after 30 frames or while dying or respawning.
void Player_UpdateFiring(PLAYER *player);

// Drops the lasers whose options are gone, or all of them while dying, runs
// down the laser timers, and moves the bullets through their behaviors.
void Player_UpdateShots(PLAYER *player);

// Draws the bullets in state, in the play area. Flying bullets also draw
// their trails.
void Player_DrawShots(
    PLAYER *player, PLAYER_BULLET_STATE state, const ANM_DRAW *draw);

// Returns the damage that the shots and the damage boxes of player deal
// this frame to the box of size centered on pos, an enemy, and nothing
// before its state timer has ticked, which leaves *hit_by_bomb
// unchanged. Each shot that touches the box deals its damage, or a
// third of it (at least 1) during a bomb; a hit behavior may skip the
// hit. Lasers deal it on even frames and never stop; piercing shots
// keep hitting at full speed; other shots stop, slowed to an eighth.
// Every 4th hit of a damage box bursts a spark. Sets *hit_by_bomb to
// whether a damage box touched it while a bomb runs.
int32_t Player_CalcShotDamage(
    PLAYER *player, VEC3 pos, VEC3 size, bool *hit_by_bomb);
