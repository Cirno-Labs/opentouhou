#pragma once

// Runs the two chain rings and fireballs. Explosion queries apply all
// matching chains immediately, including allocations into later slots.

#include "th03/playfield.h"

#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

typedef struct {
    PLAYFIELD_FRAME frame;
    uint8_t bullet_speed;
    bool bombs[2];
    bool damage_all[2];
    bool banner;
} COMBAT_INPUT;

void Combat_Init(void);

// Frees fireballs while preserving payloads, chains and shared query state.
void Combat_BeginRound(void);

// Tests the pellet's inclusive six-pixel radius against all explosions.
bool Combat_CheckPellet(
    uint8_t player, MATH16_VECTOR center, const PLAYFIELD_FRAME *frame);

// Advances fireballs after enemy updates.
void Combat_UpdateFireballs(const bool bombs[2]);

// Tests spawned enemies below the top edge against shots, chain
// explosions and Bomb damage. A kill applies the chain's rewards, while a
// hit from damage_all starts explosions without rewards.
void Combat_HitEnemies(const COMBAT_INPUT *input);

// Tests falling fireballs in reverse slot order at the battle draw point.
void Combat_HitFireballs(const COMBAT_INPUT *input);

// Draws fireballs and explosions, without field clipping.
void Combat_DrawFireballs(
    const PI_IMAGE *enemy, const PI_IMAGE *frame,
    const int16_t foreground_shift[2]);
