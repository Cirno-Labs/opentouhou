#pragma once

// Owns both players' human motion, health and knockback state, CPU charge
// thresholds, movement history and shared velocity.

#include "th03/random.h"
#include "th03/session.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

typedef struct {
    bool knockback;
    bool knockback_started;
} PLAYER_MOTION;

typedef struct {
    uint8_t halfhearts;
    bool hit;
    bool defeated;
} PLAYER_HIT;

// Starts a MAIN lifetime with zero-based character IDs 0..8.
void Player_Init(const uint8_t characters[2]);

// Resets round health, protection and motion, then rolls 64 thresholds
// each with direct RNG draws. Keeps base speeds, movement history, normal
// poses, knockback angle/length and shared velocity.
void Player_BeginRound(RANDOM *random);

// Advances human motion, invincibility and locks, then knockback. The
// knockback flag includes its terminal tick; suppress charge and collision
// on that tick too. knockback_started requests sound 2. Excludes weapons,
// CPU controls and the loss animation.
PLAYER_MOTION Player_UpdateHuman(uint8_t player, uint16_t keys, RANDOM *random);

// Queries the player's four-tile collision box, updates damage and skill,
// and starts knockback or defeat. suppressed covers charge/Hyper/defeat and
// the current motion's knockback flag. tone and shift are simulation state.
PLAYER_HIT Player_CheckHit(
    uint8_t player, SESSION *session, uint8_t cpu_damage_additional,
    int16_t tone, int16_t foreground_shift, bool suppressed);

MATH16_VECTOR Player_GetCenter(uint8_t player);

// Restores a CPU retry's position, keeping shared velocity and normal pose.
void Player_RestoreCenter(uint8_t player, MATH16_VECTOR center);

// Attempts one exact direction without human conflicting-key retries.
// Invalid and idle input clear velocity; only valid input moves the center.
bool Player_Move(uint8_t player, uint16_t direction);

// Draws only the normal poses from each selected nine-cell 32x32 CH.BF2
// bank, with full-screen clipping. Does not draw invincibility overlays,
// charged-gauge rings or loss animations, or change simulation state.
void Player_DrawNormal(
    const BFNT *const patterns[2], const int16_t foreground_shift[2]);
