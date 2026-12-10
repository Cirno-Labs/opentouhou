#pragma once

#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

// Runs MAIN's 180 pellets and 220 16 by 16 bullets, the eight gather
// circles that fire a stored template, bullet clears and the zap that
// turns bullets into points.

#define BULLET_POINT_DROP_CAPACITY 100

// Spawn types; BULLET_NO_DECELERATE combines with the low ones.
typedef enum {
    BULLET_NORMAL = 0x00,
    BULLET_GATHER_PELLET = 0x01,
    BULLET_CLOUD_FORWARDS = 0x02,
    BULLET_CLOUD_BACKWARDS = 0x03,
    BULLET_NO_DECELERATE = 0x10,
    BULLET_GATHER_SPECIAL = 0xfe,
    BULLET_GATHER_ONLY = 0xff,
} BULLET_SPAWN;

// Groups: bit 0 aims at the player; stacks combine with spreads and rings.
typedef enum {
    BULLET_SINGLE = 0,
    BULLET_SINGLE_AIMED = 1,
    BULLET_SPREAD = 2,
    BULLET_SPREAD_AIMED = 3,
    BULLET_RING = 4,
    BULLET_RING_AIMED = 5,
    BULLET_STACK = 6,
    BULLET_STACK_AIMED = 7,
    BULLET_SPREAD_STACK = 8,
    BULLET_SPREAD_STACK_AIMED = 9,
    BULLET_RING_STACK = 10,
    BULLET_RING_STACK_AIMED = 11,
    BULLET_RANDOM = 12,
    BULLET_RANDOM_SPEED = 13,
    BULLET_FORCE_SINGLE = 14,
    BULLET_FORCE_AIMED = 15,
} BULLET_GROUP;

// Special motions of bullets spawned with special set.
typedef enum {
    BULLET_TURN_AIMED = 1,
    BULLET_TURN = 2,
    BULLET_ACCELERATE = 3,
    BULLET_TURN_TO_ANGLE = 4,
    BULLET_BOUNCE_X = 5,
    BULLET_BOUNCE_Y = 6,
    BULLET_BOUNCE_XY = 7,
    BULLET_BOUNCE_X_TOP = 8,
    BULLET_GRAVITY = 9,
    BULLET_EXACT_LINEAR = 10,
    BULLET_MOTION_NONE = 0xff,
} BULLET_MOTION;

// The original's 14-byte template. Pattern 0 spawns a pellet; patterns 52
// and up turn with the angle.
typedef struct {
    uint8_t spawn_type;
    uint8_t pattern;
    MATH16_VECTOR origin;
    uint8_t group;
    uint8_t special_motion;
    uint8_t spread;
    uint8_t spread_delta;
    uint8_t stack;
    uint8_t stack_delta;
    uint8_t angle;
    uint8_t speed;
} BULLET_TEMPLATE;

// A gather circle's start: center, motion, radius, points and color.
typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    int16_t radius;
    int16_t ring_points;
    uint8_t color;
    uint8_t angle_delta;
} GATHER_TEMPLATE;

// The pool's state that scripts and gameplay read. slowed reports that the
// last Update slowed the frame down; point_drops lists where the last zap
// with point items dropped one, in order.
typedef struct {
    BULLET_TEMPLATE template;
    GATHER_TEMPLATE gather_template;
    uint8_t special_angle;
    uint8_t special_control;
    uint8_t clear_time;
    uint8_t zap;
    uint16_t graze;
    bool slowed;
    uint8_t point_drop_count;
    MATH16_VECTOR point_drops[BULLET_POINT_DROP_CAPACITY];
} BULLET_POOL;

// The pool's state, valid between Begin and End.
extern const BULLET_POOL *const g_BulletPool;

// Starts MAIN with rank 0..4 and its resolved turbo setting. Borrows the 16
// by 16 and 32 by 32 banks until End; small_first and large_first are the
// global pattern numbers of their first images. Bullets draw their pattern,
// pellet clouds 148..151 and decay cels 156..163 from the small bank; spawn
// clouds 12..19 from the large one.
void BulletPool_Begin(
    uint8_t rank, bool turbo, const BFNT_PATTERN_BANK *small_patterns,
    uint16_t small_first, const BFNT_PATTERN_BANK *large_patterns,
    uint16_t large_first);

// Stops the pool and clears everything.
void BulletPool_End(void);

// Clears bullets, all sixteen gather records, zap, graze and the slowdown
// report, and restores pellet color 9 and the gather template's stage
// defaults while retaining its center. Retains templates and clear time.
void BulletPool_ResetStage(void);

// Replaces the bullet template.
void BulletPool_SetTemplate(const BULLET_TEMPLATE *value);

// Replaces the gather template. Requires color 0..15.
void BulletPool_SetGatherTemplate(const GATHER_TEMPLATE *value);

// Sets the turn angle or target angle of special bullets spawned later.
void BulletPool_SetSpecialAngle(uint8_t value);

// Sets the shared turn count, speed step or gravity of special bullets.
void BulletPool_SetSpecialControl(uint8_t value);

// Tunes the template for play performance and rank, as the enemy and boss
// scripts do before spawning; Extra tunes as Normal.
void BulletPool_TuneTemplate(void);

// Spawns the template's group unless a zap runs, restoring its angle and
// speed afterwards. Sets player_hit for a template on the player and still
// spawns the bullets, as the original's clip does. fixed_speed skips the
// play performance speed tuning.
void BulletPool_Add(
    MATH16_VECTOR player, bool special, bool fixed_speed, bool *player_hit);

// Starts a clear of at least 20 frames.
void BulletPool_Clear(void);

// Sets the clear's remaining frames.
void BulletPool_SetClearTime(uint8_t frames);

// Sets the zap state; nonzero zaps every bullet at the next Update.
void BulletPool_SetZap(uint8_t value);

// Zaps every bullet at the next Update and drops a point item for every
// fourth one, until EndZapPoints, as boss defeats in the Extra stage do.
void BulletPool_ZapToPoints(void);

// Stops zaps from dropping point items.
void BulletPool_EndZapPoints(void);

// Sets the color of the pellets' lower half; ResetStage restores 9.
void BulletPool_SetPelletColor(uint8_t color);

// Updates bullets before enemies with the stage frame. Preserves incoming
// hit and slowdown; writes slowdown 2 at the source threshold on even
// frames, and the slowed report without turbo.
void BulletPool_Update(
    MATH16_VECTOR player, uint8_t invincibility, uint16_t frame,
    bool scroll_active, bool *player_hit, uint8_t *slowdown);

// Adds a gather circle that fires the current template.
void BulletPool_AddGather(void);

// Adds a gather circle that fires nothing.
void BulletPool_AddGatherOnly(void);

// Changes the retained color at frames 0 and 2, and reuses it at frame 4.
// Requires color0 and color2 in 0..15.
void BulletPool_AddGatherStack(uint16_t frame, uint8_t color0, uint8_t color2);

// Shrinks the gather circles and fires their templates through regular or
// special spawning after item updates.
void BulletPool_UpdateGathers(MATH16_VECTOR player, bool *player_hit);

// Marks the tiles under the previous bullet and gather positions. Also
// marks what the original's spark invalidation marks when it walks 28
// records past its pool over pellets 0..13: 8 by 8 boxes at each live
// one's previous position, and for each nonzero speed at the X its turn
// count and angle bytes make and the Y of its pattern number.
void BulletPool_Invalidate(void);

// Draws once after each Update. The top pellet pass overwrites the cached
// coordinates for the bottom pass; another Draw requires another Update.
// Borrows MAIN's pattern table for pellets that a zap or clear draws by
// global pattern.
void BulletPool_Draw(
    const BFNT_PATTERN_IMAGE patterns[256], bool scroll_active);

// Draws the gather circles' points.
void BulletPool_DrawGathers(bool scroll_active);
