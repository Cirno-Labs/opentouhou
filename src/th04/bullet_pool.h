#pragma once

#include "th04/assets/loaders/sprite_assets.h"

#include "pc98/zun/math16.h"

typedef enum {
    BULLET_GATHER_ONLY = 0,
    BULLET_PELLET = 1,
    BULLET_SPRITE = 2,
    BULLET_GATHER_PELLET = 3,
    BULLET_CLOUD_FORWARDS = 4,
    BULLET_CLOUD_BACKWARDS = 5,
} BULLET_SPAWN;

typedef enum {
    BULLET_SINGLE = 0x00,
    BULLET_SINGLE_AIMED = 0x01,
    BULLET_FORCE_RANDOM = 0x1a,
    BULLET_RANDOM = 0x1b,
    BULLET_RANDOM_SPEED = 0x1c,
    BULLET_RANDOM_AIMED = 0x1d,
    BULLET_RING = 0x26,
    BULLET_RING_AIMED = 0x2c,
    BULLET_SPREAD = 0x2d,
    BULLET_SPREAD_AIMED = 0x2e,
    BULLET_STACK = 0x2f,
    BULLET_STACK_AIMED = 0x30,
    BULLET_FORCE_SINGLE = 0x40,
    BULLET_FORCE_AIMED = 0x41,
} BULLET_GROUP;

typedef enum {
    BULLET_TURN_AIMED = 0x80,
    BULLET_TURN = 0x81,
    BULLET_ACCELERATE = 0x82,
    BULLET_TURN_TO_ANGLE = 0x83,
    BULLET_BOUNCE_X = 0x84,
    BULLET_BOUNCE_Y = 0x85,
    BULLET_BOUNCE_XY = 0x86,
    BULLET_BOUNCE_X_TOP = 0x87,
    BULLET_GRAVITY = 0x88,
    BULLET_MOTION_NONE = 0xff,
} BULLET_MOTION;

typedef struct {
    uint8_t spawn_type;
    uint8_t pattern;
    MATH16_VECTOR origin;
    MATH16_VECTOR velocity;
    uint8_t group;
    uint8_t angle;
    uint8_t speed;
    uint8_t count;
    uint8_t delta;
    uint8_t unused1;
    uint8_t special_motion;
    uint8_t unused2;
} BULLET_TEMPLATE;

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    int16_t radius;
    int16_t ring_points;
    uint8_t color;
    uint8_t angle_delta;
} GATHER_TEMPLATE;

typedef struct {
    BULLET_TEMPLATE template;
    GATHER_TEMPLATE gather_template;
    uint8_t special_angle;
    uint8_t special_control;
    uint8_t clear_time;
    uint8_t zap;
    uint16_t graze;
} BULLET_POOL;

extern const BULLET_POOL *const g_BulletPool;

// Starts MAIN with rank 0..4 and its resolved turbo setting. Borrows 16 by
// 16, 32 by 32 and raw 32 by 48 hero banks until End. Banks cover global
// patterns 28..115, 4..27 and 0..2 respectively. Ordinary tiny draws require
// patterns 0..2 or 28 upwards within the supplied banks; clouds use 20..27.
// Validate script patterns and directional cels before use. Unknown group
// bytes retain the original pool-filling behavior.
void BulletPool_Begin(
    uint8_t rank, bool turbo, const PATTERN_BANK *small_patterns,
    const PATTERN_BANK *large_patterns, const PATTERN_BANK *hero_patterns);
void BulletPool_End(void);

// Clears the active pools, zap and graze. Retains the pellet cache, clear
// time and bullet templates. Resets Gather velocity, radius, point count,
// color and angle delta to stage defaults while retaining its center.
void BulletPool_ResetStage(void);
void BulletPool_SetTemplate(const BULLET_TEMPLATE *value);

// Replaces the retained Gather template. Requires color 0..15.
void BulletPool_SetGatherTemplate(const GATHER_TEMPLATE *value);
void BulletPool_SetSpecialAngle(uint8_t value);
void BulletPool_SetSpecialControl(uint8_t value);
void BulletPool_TuneTemplate(void);

// Spawns synchronously, preserving incoming player_hit and updating it on
// near-player clipping even with a full pool. Reports a zero-count ring at
// its actual division attempt, after preceding effects and partial entity
// initialization. Failure retains template changes and permits only End.
RESULT BulletPool_Add(
    MATH16_VECTOR player, bool special, bool fixed_speed, bool *player_hit);

void BulletPool_Clear(void);
void BulletPool_SetClearTime(uint8_t frames);
void BulletPool_SetZap(uint8_t value);

// Updates bullets before enemies. Preserves incoming hit and slowdown;
// writes slowdown 2 only at the source threshold and frame parity.
void BulletPool_Update(
    MATH16_VECTOR player, uint8_t invincibility, uint16_t frame,
    bool scroll_active, bool *player_hit, uint8_t *slowdown);

void BulletPool_AddGather(void);
void BulletPool_AddGatherOnly(void);

// Changes the retained color at frames 0 and 2, and reuses it at frame 4.
// Requires color0 and color2 in 0..15.
void BulletPool_AddGatherStack(uint16_t frame, uint8_t color0, uint8_t color2);

// Releases captured templates through regular spawning after item updates.
// A division failure has the same retained-effects/End rule as Add.
RESULT BulletPool_UpdateGathers(MATH16_VECTOR player, bool *player_hit);

void BulletPool_Invalidate(void);

// Draws once after each Update. The top pellet pass overwrites the cached
// coordinates for the bottom pass; another Draw requires another Update.
void BulletPool_Draw(bool scroll_active);
void BulletPool_DrawGathers(bool scroll_active);
