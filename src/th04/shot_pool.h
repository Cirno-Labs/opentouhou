#pragma once

#include "th04/background.h"
#include "th04/session.h"

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

// A shot, as a weapon fills it in. pattern is the global pattern of its
// first cel; angle is the last one Aim set.
typedef struct {
    uint8_t flag;
    uint8_t age;
    MATH16_VECTOR position;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    int16_t pattern;
    uint8_t damage;
    uint8_t angle;
} SHOT;

// What a volley fires from, and what it carries from shot to shot.
typedef struct {
    MATH16_VECTOR player;
    MATH16_VECTOR options;
    MATH16_VECTOR homing;
    // The angle the volley's shots step through.
    int16_t angle;
    // The shot level, 2..9.
    uint8_t level;
    // False when there is no homing target.
    bool target;
} SHOT_VOLLEY;

// One shot type's volleys.
typedef struct {
    // The shot of levels 0 and 1.
    int16_t pattern;
    // Runs first at level 2 and up; may be null.
    void (*prepare)(const SHOT_VOLLEY *volley);
    // Returns how many shots the volley fires.
    uint8_t (*count)(SHOT_VOLLEY *volley);
    // Fills in each shot as remaining counts down to 1.
    void (*shoot)(SHOT_VOLLEY *volley, SHOT *shot, uint8_t remaining);
} SHOT_WEAPON;

// One character's A and B shot types.
typedef struct {
    SHOT_WEAPON weapons[SHOT_COUNT];
} SHOT_POOL_STRATEGY;

// The two characters' shots.
extern const SHOT_POOL_STRATEGY g_ShotPoolReimu;
extern const SHOT_POOL_STRATEGY g_ShotPoolMarisa;

typedef struct {
    uint8_t power;
    uint8_t level;
    uint16_t overflow;
} SHOT_POWER;

extern const SHOT_POWER *const g_ShotPower;

// Starts MAIN with power one. Borrows a 16 by 16 packed pattern bank
// covering global patterns 28..71 until End. Requires valid character/type.
void ShotPool_Begin(
    CHARACTER character, SHOT_TYPE type,
    const BFNT_PATTERN_BANK *small_patterns);
void ShotPool_End(void);

// Clears the 68 active slots. Rebuild the list with Update before using
// it after this reset.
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

// Advances the 18/12/6 trigger and runs a whole firing call. Returns
// whether to post effect 1 at once. Uses the previous option and homing
// positions; homing Y -15984 means no target.
bool ShotPool_UpdateFire(
    bool pressed, MATH16_VECTOR player, MATH16_VECTOR options,
    MATH16_VECTOR homing, SHOT_TAIL_VALUES *tail);

void ShotPool_Update(MATH16_VECTOR options);

// Tests the cached positions without rechecking flags.
uint16_t ShotPool_Hit(
    MATH16_VECTOR center, MATH16_VECTOR radius, bool against_boss, bool bombing,
    uint16_t frame);

void ShotPool_Invalidate(void);
void ShotPool_Draw(uint16_t frame, bool scroll_active);

// Moves a shot pixels to the right.
void Shot_Offset(SHOT *shot, int16_t pixels);

// Sets the velocity to 12 pixels per frame at the angle.
void Shot_Aim(SHOT *shot, int16_t angle);

// Aims a shot at homing, from its own X and the player's Y, turned by
// offset.
void Shot_Home(
    SHOT *shot, MATH16_VECTOR player, MATH16_VECTOR homing, int16_t offset);

// Returns base plus a random number masked by mask.
int16_t ShotPool_Jitter(uint16_t mask, int16_t base);

// Starts or keeps Marisa A's laser at level 2..9 from the options, and
// fires its two ring shots on four of every eight volleys.
void ShotPool_FireLaser(
    uint8_t level, MATH16_VECTOR player, MATH16_VECTOR options);

// Steps the extra-shot cycle and returns whether this volley is the one
// of every divisor that gets the extra shots. With restart, the trigger's
// first frame starts the cycle over.
bool ShotPool_CountExtra(bool restart, uint8_t divisor);
