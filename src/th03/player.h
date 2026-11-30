#pragma once

// Owns both players' positions, base speeds and human movement history,
// the CPU charge-threshold rings and the shared movement velocity.

#include "th03/random.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

// Starts a MAIN lifetime with zero-based character IDs 0..8.
void Player_Init(const uint8_t characters[2]);

// Centers both players and rolls 64 thresholds each with direct RNG
// draws, keeping base speeds, human movement history and shared velocity.
void Player_BeginRound(RANDOM *random);

// Runs human movement, including the single retry for conflicting keys,
// and selects its normal pose. Excludes CPU movement, locks and knockback.
void Player_UpdateMovement(uint8_t player, uint16_t keys);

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
