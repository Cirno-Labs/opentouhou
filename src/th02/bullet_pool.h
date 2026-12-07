#pragma once

// The enemies' and bosses' bullets: pellets and sprites, their motion and
// spawn patterns.

#include "th02/assets/loaders/sprite_assets.h"
#include "th02/display/patterns.h"
#include "th02/playfield.h"

#define BULLET_COUNT 150

typedef enum {
    BULLET_PELLET = 1,
    BULLET_SPRITE,
} BULLET_KIND;

typedef enum {
    BULLET_MOTION_CHASE = 0x80,
    BULLET_MOTION_HOMING,
    BULLET_MOTION_SLOW_THEN_AIM,
    BULLET_MOTION_GRAVITY,
    BULLET_MOTION_DRIFT,
    BULLET_MOTION_DRIFT_CHASE,
    BULLET_MOTION_BOUNCE = 0x87,
    BULLET_MOTION_BOUNCE_VERTICAL,
    BULLET_MOTION_SINGLE = 0xff,
} BULLET_MOTION;

// The spawn pattern given to BulletPool_AddPellets, or the sprite motion given
// to BulletPool_AddSprites for motion<0x80.
typedef enum {
    BULLET_FAN2 = 1,
    BULLET_FAN2_MEDIUM,
    BULLET_FAN2_WIDE,
    BULLET_FAN2_AIMED,
    BULLET_FAN2_MEDIUM_AIMED,
    BULLET_FAN2_WIDE_AIMED,
    BULLET_FAN3,
    BULLET_FAN3_MEDIUM,
    BULLET_FAN3_WIDE,
    BULLET_FAN3_AIMED,
    BULLET_FAN3_MEDIUM_AIMED,
    BULLET_FAN3_WIDE_AIMED,
    BULLET_FAN4,
    BULLET_FAN4_MEDIUM,
    BULLET_FAN4_WIDE,
    BULLET_FAN4_AIMED,
    BULLET_FAN4_MEDIUM_AIMED,
    BULLET_FAN4_WIDE_AIMED,
    BULLET_FAN5,
    BULLET_FAN5_MEDIUM,
    BULLET_FAN5_WIDE,
    BULLET_FAN5_AIMED,
    BULLET_FAN5_MEDIUM_AIMED,
    BULLET_FAN5_WIDE_AIMED,
    BULLET_AIMED,
    BULLET_RANDOM_ONE,
    BULLET_RANDOM,
    BULLET_RANDOM_SPEED,
    BULLET_SINGLE = 0x20,
    BULLET_RING4,
    BULLET_RING2,
    BULLET_MIRROR,
    BULLET_RING8,
    BULLET_RING16,
    BULLET_FAN2_EXTRA_WIDE_AIMED,
    BULLET_RING32,
} BULLET_PATTERN;

typedef struct {
    uint8_t state;
    int8_t kind;
    ENTITY_POINT position[2];
    ENTITY_POINT velocity;
    uint8_t sprite;
    uint8_t motion;
    uint8_t angle;
    uint8_t speed;
    uint8_t phase;
    uint8_t reserved;
} BULLET;

typedef struct {
    BULLET slots[BULLET_COUNT];
    int16_t motion_a;
    int16_t motion_b;
    int16_t turn_limit;
} BULLET_POOL;

// Clears the bullet pool and spawn state, once per MAIN process.
void BulletPool_Init(void);

// Frees every slot at stage start. Keeps slot history, the spawn's
// slow_cycle and the RNG.
void BulletPool_BeginStage(int8_t difficulty);

// Fires pellets of a pattern aimed at player+(12,20); as in retail, a full
// pool skips the pattern's RNG but still tunes speed.
void BulletPool_AddPellets(
    uint8_t back, int16_t left, int16_t top, uint8_t angle, uint8_t pattern,
    int16_t speed);

// Fires sprite bullets, one un-aimed per layer for motion>=0x80; only
// gravity skips speed tuning.
void BulletPool_AddSprites(
    uint8_t back, int16_t left, int16_t top, uint8_t angle, uint8_t motion,
    int16_t image, int16_t speed);

// Invalidates the tiles under the bullets, then frees removed slots; as in
// retail, negative tops alias other tiles.
void BulletPool_Invalidate(void);

// Invalidates, then marks every bullet removed; a repeated call frees the
// previous call's removals.
void BulletPool_RemoveAll(void);

// Moves and draws the bullets; as in retail, hits set player.hit without
// testing protection or bombing.
void BulletPool_Update(
    uint32_t frame, const PATTERN_BANK *patterns, const BULLET_IMAGES *images);

// Blocks new bullets while set; the bomb sets it while it runs.
void BulletPool_SetBombing(bool bombing);

// Sets the BULLET_MOTION_DRIFT motion and drift-chase turn limit.
void BulletPool_SetMotion(int16_t motion_a, int16_t motion_b);

// Sets the turn limit used by homing and drift-chase bullets.
void BulletPool_SetTurnLimit(int16_t turn_limit);

// Sets the fan/ring spawn layer count to base_layers * multiplier.
void BulletPool_SetSpawnLayers(uint8_t multiplier);
