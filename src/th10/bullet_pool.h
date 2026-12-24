#pragma once

#include "th10/anm.h"
#include "th10/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs the enemy bullets: fires the patterns of enemy scripts, runs the
// commands of each bullet, moves them, tests them against the player and
// clears them, into items for some clears. Lasers run in laser_pool.

#define BULLET_COUNT 2000
#define BULLET_TYPE_COUNT 27
#define BULLET_COMMAND_COUNT 18
#define BULLET_LAYER_COUNT 6 // the draw passes, drawn from 0
#define BULLET_ANM_SLOT 7 // bullet.anm, as EFFECT_POOL_SLOT

// Selects how BulletPool_FirePattern aims the bullets of a pattern. Enemy
// scripts select a mode by number, so the numbers are fixed. A fan spreads
// its columns by angle2 around angle1. A ring spaces its columns evenly
// around a circle from angle1 and turns each row by angle2. Each row is
// slower than the row before it, from speed1 towards speed2.
typedef enum {
    BULLET_AIM_FAN_AT_PLAYER = 0,
    BULLET_AIM_FAN = 1,
    BULLET_AIM_RING_AT_PLAYER = 2,
    BULLET_AIM_RING = 3,
    BULLET_AIM_RING_OFFSET_AT_PLAYER = 4, // turned by half a column
    BULLET_AIM_RING_OFFSET = 5,
    BULLET_AIM_RANDOM_ANGLE = 6, // between angle2 and angle1
    BULLET_AIM_RING_RANDOM_SPEED = 7, // between speed2 and speed1
    BULLET_AIM_RANDOM = 8, // a random angle and speed, as in 6 and 7
} BULLET_AIM;

// Names the commands of a bullet, one bit each, which are also the bits of
// the behaviors that run. A bullet starts its commands in order (see
// BULLET_COMMAND); the running behaviors all run each frame, in the order
// START_FAST, ACCELERATE, CURVE, TURN, TURN_TO, TURN_AT_PLAYER, the
// bounces, HOME and WAIT, and the wraps after the move. args, frames and
// count are the fields of the command. A command only flag acts at once
// and starts nothing. An angle of -990 or less is the bullet's own, and
// one of 990 or more aims at the player.
typedef enum : uint32_t {
    // Starts 5 faster and slows to its speed over 16 frames.
    BULLET_FLAG_START_FAST = 0x1,
    // Plays spawn interrupt 7, 8 or 9 of its sprite first, at half speed.
    BULLET_FLAG_SPAWN_1 = 0x2,
    BULLET_FLAG_SPAWN_2 = 0x4,
    BULLET_FLAG_SPAWN_3 = 0x8,
    // Adds args[0] along angle args[1] to the velocity, and args[0] to the
    // speed, for `frames` frames. Plays the bullet's sound as it starts,
    // unless it is the first command.
    BULLET_FLAG_ACCELERATE = 0x10,
    // Adds args[0] to the speed and args[1] to the angle each frame, for
    // `frames` frames. Plays the sound as BULLET_FLAG_ACCELERATE does.
    BULLET_FLAG_CURVE = 0x20,
    // Turns by args[0] every `frames` frames, `count` times, each time
    // taking speed args[1], or its speed when that is -999 or less. The
    // speed falls towards 0 between two turns. Each turn plays the sound.
    BULLET_FLAG_TURN = 0x40,
    // Is like BULLET_FLAG_TURN, but aims at the player turned by args[0].
    BULLET_FLAG_TURN_AT_PLAYER = 0x80,
    // Is like BULLET_FLAG_TURN, but sets the angle to args[0].
    BULLET_FLAG_TURN_TO = 0x100,
    // Posts the shooter's sound, panned, when the pattern fires.
    BULLET_FLAG_SOUND = 0x200,
    // Bounces off the edges of the play area `frames` times, taking speed
    // args[0] unless that is -990 or less. Every frame outside plays the
    // sound.
    BULLET_FLAG_BOUNCE_ALL = 0x400,
    // Is like BULLET_FLAG_BOUNCE_ALL, but not off the bottom.
    BULLET_FLAG_BOUNCE = 0x800,
    // Command only: is left by the cancels that skip the bullets with a
    // countdown for `frames` frames.
    BULLET_FLAG_COUNTDOWN = 0x1000,
    // Command only: skips the play area test for `frames` frames; starts
    // the next command at once.
    BULLET_FLAG_STAY_OUTSIDE = 0x2000,
    // Command only: takes the sprite of type `frames`, in color `count`.
    BULLET_FLAG_CHANGE_TYPE = 0x4000,
    // Runs for `frames` frames, which holds back the commands that are not
    // concurrent.
    BULLET_FLAG_WAIT = 0x8000,
    // Command only: cancels the bullet.
    BULLET_FLAG_CANCEL = 0x10000,
    // Command only: plays sound `frames`, panned at the bullet.
    BULLET_FLAG_PLAY_SOUND = 0x20000,
    // Wraps the bullet from one side of the play area to the other,
    // `frames` times, left and right or top and bottom.
    BULLET_FLAG_WRAP_X = 0x100000,
    BULLET_FLAG_WRAP_Y = 0x200000,
    // Command only: fires a fan aimed at the player from the bullet, with
    // the commands of the bullet. Bit 31 of `frames` cancels the bullet
    // after it, bits 8 to 15 hold the color, 0 to 7 the first command;
    // count gives the columns and args speed1 and speed2. The next command
    // gives the rows in `frames`, the flags in `count`, and angle1 and
    // angle2 in args.
    BULLET_FLAG_FIRE = 0x400000,
    // Command only: sets the turns done of BULLET_FLAG_TURN* to `frames`;
    // starts the next command at once.
    BULLET_FLAG_SET_TURNS = 0x1000000,
    // Command only: goes on from command `frames`.
    BULLET_FLAG_JUMP = 0x2000000,
    // Turns towards the player, turned by args[1], by args[0] of the
    // difference each frame, for `frames` frames.
    BULLET_FLAG_HOME = 0x4000000,
    // Is like BULLET_FLAG_BOUNCE_ALL, but only off the sides.
    BULLET_FLAG_BOUNCE_SIDES = 0x8000000,
    // Command only: does nothing and starts the next command at once.
    BULLET_FLAG_NOP = 0x80000000,
} BULLET_FLAG;

// Holds one step of a bullet's behavior, started when the steps before it
// have started. A step that is not concurrent waits until no behavior
// runs. A flag of 0 ends the steps.
typedef struct {
    float args[2];
    int32_t frames;
    int32_t count;
    int32_t concurrent;
    uint32_t flag; // one BULLET_FLAG
} BULLET_COMMAND;

typedef enum {
    BULLET_FREE = 0,
    BULLET_FLYING = 1,
    BULLET_SPAWNING = 2, // until the sprite sets its variable 10000
    BULLET_CANCELLED = 3, // freed when the sprite's script ends
} BULLET_STATE;

// Holds a running BULLET_FLAG_ACCELERATE, of a bullet or a line laser.
typedef struct {
    FRAME_TIMER timer;
    float speed;
    float angle;
    VEC3 accel; // added to the velocity each frame
    int32_t frames;
} BULLET_ACCELERATE;

// Holds a running BULLET_FLAG_TURN*, of a bullet or a line laser.
typedef struct {
    FRAME_TIMER timer;
    float speed;
    float angle;
    int32_t frames;
    int32_t max;
    int32_t count; // the turns done
} BULLET_TURN;

typedef struct BULLET {
    ANM_VM sprite;
    VEC3 pos;
    VEC3 velocity;
    float speed;
    float angle;
    VEC2 hitbox_size;
    FRAME_TIMER timer; // counts the bullet's frames
    // Holds the play area test back while above 0; set to 10 on firing.
    int32_t keep_outside_frames;
    // Counts down; the cancels can skip a bullet while it is above 0.
    int32_t countdown;
    int32_t cancel_script; // the bullet.anm script of a cancel; -1 for none
    int32_t sound; // played as a behavior starts or turns; -1 for none
    uint32_t running; // the BULLET_FLAG of the behaviors that run
    uint32_t flags; // the BULLET_FLAG it was fired with
    int16_t type;
    int16_t color;
    BULLET_STATE state;
    int32_t layer; // the draw pass, by type
    bool harmful; // tested against the player
    bool grazed;
    bool removed; // freed at its next update
    struct BULLET *next_drawn; // in its layer; only drawing reads it
    int32_t next_command;
    BULLET_COMMAND commands[BULLET_COMMAND_COUNT];
    struct {
        FRAME_TIMER timer;
    } start_fast;
    BULLET_ACCELERATE accelerate;
    struct {
        FRAME_TIMER timer;
        float speed;
        float angle;
        int32_t frames;
    } curve;
    BULLET_TURN turn;
    struct {
        float speed;
        int32_t count;
        int32_t max;
    } bounce;
    struct {
        FRAME_TIMER timer;
        float rate;
        float angle;
        int32_t frames;
    } home;
    struct {
        FRAME_TIMER timer;
    } wait;
    struct {
        FRAME_TIMER x;
        FRAME_TIMER y;
    } wrap;
} BULLET;

// Holds what a pattern fires: rows rows of columns bullets each. aim gives
// angle1, angle2, speed1 and speed2 their meaning (see BULLET_AIM). An
// enemy's shooters start from BulletPool_ResetShooter.
typedef struct {
    int16_t type;
    int16_t color;
    VEC3 pos;
    float angle1;
    float angle2;
    float speed1;
    float speed2;
    BULLET_COMMAND commands[BULLET_COMMAND_COUNT]; // copied into each bullet
    int16_t columns;
    int16_t rows;
    BULLET_AIM aim;
    uint32_t flags; // BULLET_FLAG
    int32_t sound; // posted with BULLET_FLAG_SOUND
    int32_t bullet_sound; // BULLET::sound
    int32_t first_command; // the command each bullet starts from
} BULLET_SHOOTER;

typedef struct {
    BULLET bullets[BULLET_COUNT];
    BULLET *next_free; // where the search for a free bullet starts
    BULLET *layers[BULLET_LAYER_COUNT]; // the first bullet of each pass
    int32_t count; // the bullets of the last update
    // The rectangle that BulletPool_ClearRectToItems clears.
    VEC3 clear_center;
    VEC3 clear_size;
} BULLET_POOL;

extern const BULLET_POOL *const g_BulletPool;

// Loads bullet.anm into BULLET_ANM_SLOT, unless it is there, and adds the
// update (priority 20) and draw (29) elements, with no bullets.
RESULT BulletPool_Register(void);

// Removes the elements and the bullets.
void BulletPool_Remove(void);

// Frees every bullet without its cancel, and marks each VM that runs
// bullet.anm for removal, the effects of the stage before too, as the
// original's reset at the start of a stage does (0x00405ed0).
void BulletPool_Reset(void);

// Sets shooter up as a script's RESET_SHOOTER does: one bullet at speed 2,
// sounds 7 and 0x18, flags START_FAST, SPAWN_1 and SOUND.
void BulletPool_ResetShooter(BULLET_SHOOTER *shooter);

// Fires the pattern of shooter, row by row, until the pool is full; then
// posts its sound with BULLET_FLAG_SOUND.
void BulletPool_FirePattern(const BULLET_SHOOTER *shooter);

// Cancels every flying or spawning bullet: in the play area it plays its
// cancel script and fades, outside it is freed.
void BulletPool_ClearAll(void);

// Cancels the bullets as BulletPool_ClearAll does but for those whose
// countdown runs.
void BulletPool_ClearAllButCountdown(void);

// Cancels the flying or spawning bullets that touch a circle at pos of
// radius, as BulletPool_ClearAll does.
void BulletPool_ClearCircle(VEC3 pos, float radius);

// Cancels the bullets as BulletPool_ClearCircle does, and drops an
// ITEM_CANCEL for each that is in the play area.
void BulletPool_ClearCircleToItems(VEC3 pos, float radius);

// Cancels the bullets as BulletPool_ClearCircle does, or into items as
// BulletPool_ClearCircleToItems does, but for those whose countdown runs.
void BulletPool_ClearCircleButCountdown(VEC3 pos, float radius, bool items);

// Sets the rectangle of BulletPool_ClearRect and
// BulletPool_ClearRectToItems.
void BulletPool_SetClearRect(VEC3 center, VEC3 size);

// Frees the bullets whose boxes touch the clear rectangle, each with the
// clear effect.
void BulletPool_ClearRect(void);

// Frees the bullets as BulletPool_ClearRect does, each with an
// ITEM_CANCEL.
void BulletPool_ClearRectToItems(void);
