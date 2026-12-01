#pragma once

// Owns the two chain rings and fireballs. Explosion queries apply all
// matching chains immediately, including allocations into later slots.

#include "th03/random.h"

#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

typedef struct {
    int16_t foreground_shift[2];
    uint16_t result_frame;
    uint8_t speed;
} COMBAT_FRAME;

typedef struct {
    COMBAT_FRAME frame;
    uint8_t bullet_speed;
    bool bombs[2];
    bool damage_all[2];
    bool banner;
} COMBAT_INPUT;

void Combat_Init(void);

// Frees fireballs while preserving payloads, chains and shared query state.
void Combat_BeginRound(void);

// Tests the pellet's inclusive six-pixel radius against all explosions in
// enemy then fireball slot order. Applies score, gauge, combo and fireball
// effects before continuing the scan, even after an earlier match.
bool Combat_CheckPellet(
    uint8_t player, MATH16_VECTOR center, RANDOM *random,
    const COMBAT_FRAME *frame);

// Advances fireballs after enemy updates. Only falling fireballs are
// cleared by Bombs; crossing to the other field skips collision this tick.
void Combat_UpdateFireballs(const bool bombs[2]);

// Tests an Extra or Boss target against shots, charge and even-frame Bomb
// damage, without consuming chain explosions.
// Banner defeat and targets above the top edge suppress the whole test.
uint8_t Combat_HitAttack(
    uint8_t player, MATH16_VECTOR center, MATH16_VECTOR radius, bool bomb,
    bool banner, RANDOM *random, const COMBAT_FRAME *frame);

// Tests spawned enemies below the top edge in reverse slot order. Each
// hit consumes shots, then chain explosions, then charge and even-frame
// Bomb damage, and spends one health step or kills. A kill applies the
// chain's rewards: a direct kill starts a chain, an explosion kill
// extends the hit chain. Damage all starts explosions without rewards.
void Combat_HitEnemies(RANDOM *random, const COMBAT_INPUT *input);

// Tests falling fireballs in reverse slot order at the battle draw point.
void Combat_HitFireballs(RANDOM *random, const COMBAT_INPUT *input);

// Draws fireballs from EN2.PI and explosions from ENEMYxx.PI, without
// field clipping.
void Combat_DrawFireballs(
    const PI_IMAGE *enemy, const PI_IMAGE *frame,
    const int16_t foreground_shift[2]);
