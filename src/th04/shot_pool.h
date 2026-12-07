#pragma once

#include "th04/assets/loaders/sprite_assets.h"
#include "th04/background.h"
#include "th04/session.h"

#include "pc98/zun/math16.h"

typedef struct {
    uint8_t power;
    uint8_t level;
    uint16_t overflow;
} SHOT_POWER;

extern const SHOT_POWER *const g_ShotPower;

// Starts MAIN with power one. Borrows a 16 by 16 packed pattern bank
// covering global patterns 28..71 until End. Requires valid character/type.
void ShotPool_Begin(
    CHARACTER character, SHOT_TYPE type, const PATTERN_BANK *small_patterns);
void ShotPool_End(void);

// Clears the 68 active slots. Retains the cached hit list, clocks and tail.
// Rebuild the list with Update before using it after this reset.
void ShotPool_ResetPool(void);

// Clears trigger time and laser time/style, retaining other laser fields.
void ShotPool_ResetFiring(void);

// Sets power 1..128 without refreshing the shot level or HUD.
void ShotPool_SetPower(uint8_t power);

// Selects the shot level from power and draws the power HUD.
void ShotPool_RefreshLevel(void);
void ShotPool_ResetOverflow(void);

// Adds with WORD arithmetic, then clamps the index to 42.
uint16_t ShotPool_AddOverflow(uint8_t amount);

// Limits the laser to 33 frames when the player is hit.
void ShotPool_LimitLaser(void);

// Advances the 18/12/6 trigger and runs a whole firing call. Returns whether
// to post effect 1 immediately. Uses the previous option/homing positions;
// homing Y -15984 denotes no target. Imports and returns live background
// aliases reached by allocation past the active pool. Commit tail to its
// real owners on every Player return or yield, before the next consumer.
// Keeps the private tail between stages; never updates phantom allocations.
bool ShotPool_UpdateFire(
    bool pressed, MATH16_VECTOR player, MATH16_VECTOR options,
    MATH16_VECTOR homing, SHOT_TAIL_VALUES *tail);

void ShotPool_Update(MATH16_VECTOR options);

// Tests the cached positions without rechecking flags. Emits hit sparks
// inside the collision loop and adds the accumulated damage to Score.
uint16_t ShotPool_Hit(
    MATH16_VECTOR center, MATH16_VECTOR radius, bool against_boss, bool bombing,
    uint16_t frame);

void ShotPool_Invalidate(void);
void ShotPool_Draw(uint16_t frame, bool scroll_active);
