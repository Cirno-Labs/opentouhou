#pragma once

// Owns both players' human motion, health and knockback state, CPU charge
// thresholds, movement history and shared velocity.

#include "th03/random.h"
#include "th03/session.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

typedef struct {
    bool knockback;
    bool knockback_started;
} PLAYER_MOTION;

typedef struct {
    uint8_t halfhearts;
    bool hit;
    bool defeated;
} PLAYER_HIT;

typedef struct {
    bool active;
    bool started;
    bool finished;
    int16_t foreground_shift;
    int16_t palette_tone;
} PLAYER_LOSS;

typedef enum {
    PLAYER_BOMB_NONE,
    PLAYER_BOMB_STARTED,
    PLAYER_BOMB_HYPER,
} PLAYER_BOMB;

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

// Advances a loss countdown and the shared explosion geometry. Active
// ticks request two reset frames. started requests sound 14, the explosion
// phase and damage to the other field; finished requests the winner,
// round-win HUD, banner phase and result-frame reset. The battle's banner
// phase must skip this call, including the second player's same-tick call.
PLAYER_LOSS Player_UpdateLoss(
    uint8_t player, int16_t foreground_shift, uint16_t result_frame);

MATH16_VECTOR Player_GetCenter(uint8_t player);

// Adds available gauge up to 4080 outside Hyper. Round retries retain it.
void Player_AddGauge(uint8_t player, uint8_t amount);

// Clears accumulated charge while a charge-shot family is active.
void Player_ClearCharge(uint8_t player);

// Enables or disables ordinary firing for charge-shot animation locks.
void Player_SetShooting(uint8_t player, bool enabled);

// Spends one Bomb and grants 180 protection frames. With no stock and
// full gauge, starts Hyper instead; HYPER requests damage-all on this field.
// Existing Bombs and Hyper suppress the request and its skill penalty.
PLAYER_BOMB Player_UseBomb(
    uint8_t player, SESSION *session, int16_t foreground_shift);

// Restores a CPU retry's position, keeping shared velocity and normal pose.
void Player_RestoreCenter(uint8_t player, MATH16_VECTOR center);

// Attempts one exact direction without human conflicting-key retries.
// Invalid and idle input clear velocity; only valid input moves the center.
bool Player_Move(uint8_t player, uint16_t direction);

// Draws normal poses from the selected nine-cell 32x32 CH.BF2 banks or
// the shared explosion's three rings from ENEMYxx.PI, in player order.
// Excludes invincibility overlays and charged-gauge rings; reads state only.
void Player_Draw(
    const BFNT *const patterns[2], const PI_IMAGE *enemy,
    const int16_t foreground_shift[2]);
