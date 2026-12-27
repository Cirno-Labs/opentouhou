#pragma once

#include "th095/anm.h"
#include "th095/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs the enemy bullets: fires the patterns of enemy scripts, moves the
// bullets by their commands, hits Aya with them and clears the ones in the
// frame of a photo.

#define BULLET_COUNT 0x640
#define BULLET_TYPE_COUNT 24
#define BULLET_COMMAND_COUNT 18
#define BULLET_LAYER_COUNT 6 // the draw passes, drawn from 0

// Selects how BulletPool_FirePattern aims the bullets of a pattern.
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

// Selects the extra behaviors of a bullet, one bit each. A command only
// flag acts at once and starts nothing.
typedef enum : uint32_t {
    // Starts 5 faster and slows to its speed over 16 frames.
    BULLET_FLAG_START_FAST = 0x1,
    // Plays spawn interrupt 7, 8 or 9 first, from 4 frames back, at half
    // the velocity until the script sets its variable 10000.
    BULLET_FLAG_SPAWN_1 = 0x2,
    BULLET_FLAG_SPAWN_2 = 0x4,
    BULLET_FLAG_SPAWN_3 = 0x8,
    // Adds args[0] along angle args[1] to the velocity, and args[0] to the
    // speed, for `frames` frames. An angle of -990 or less is the angle of
    // the bullet.
    BULLET_FLAG_ACCELERATE = 0x10,
    // Adds args[0] to the speed and args[1] to the angle each frame, for
    // `frames` frames.
    BULLET_FLAG_CURVE = 0x20,
    // Slows to a stop over `frames` frames, then turns by args[0] and takes
    // speed args[1], or the speed it had when that is -999 or less;
    // `count` times.
    BULLET_FLAG_TURN = 0x40,
    // Is like BULLET_FLAG_TURN, but aims at Aya turned by args[0].
    BULLET_FLAG_TURN_AT_PLAYER = 0x80,
    // Is like BULLET_FLAG_TURN, but sets the angle to args[0].
    BULLET_FLAG_TURN_TO = 0x100,
    // Plays the sound of the shooter, panned, when the pattern fires.
    BULLET_FLAG_SOUND = 0x200,
    // Bounces off the edges of the play area `frames` times, taking speed
    // args[0], or keeping its own when that is negative.
    BULLET_FLAG_BOUNCE = 0x400,
    // Is like BULLET_FLAG_BOUNCE, but the bottom edge does not turn it.
    BULLET_FLAG_BOUNCE_NO_BOTTOM = 0x800,
    // Command only: starts script `count` of type `frames` on the sprite.
    BULLET_FLAG_CHANGE_TYPE = 0x4000,
    // Runs for `frames` frames, which holds back the commands that are not
    // concurrent.
    BULLET_FLAG_WAIT = 0x8000,
    // Command only: makes the bullet fade, without its fade interrupt.
    BULLET_FLAG_FADE = 0x10000,
    // Command only: plays sound `frames`, panned at the bullet.
    BULLET_FLAG_PLAY_SOUND = 0x20000,
    // Wraps the bullet from one side of the play area to the other for
    // `frames` frames, left and right or top and bottom.
    BULLET_FLAG_WRAP_X = 0x100000,
    BULLET_FLAG_WRAP_Y = 0x200000,
    // Command only: fires a pattern from the bullet, with the commands of
    // the bullet, packed in this command and the next.
    BULLET_FLAG_FIRE = 0x400000,
    // Command only: sets the tag of the bullet to `frames`.
    BULLET_FLAG_TAG = 0x1000000,
    // Command only: goes on from command `frames`.
    BULLET_FLAG_JUMP = 0x2000000,
} BULLET_FLAG;

// Holds one step of a bullet's behavior, started when the steps before it
// have started. A flag of 0 ends the steps.
typedef struct {
    float args[2];
    int32_t frames;
    int32_t count; // the turns of BULLET_FLAG_TURN*
    uint32_t flag; // one BULLET_FLAG
    bool concurrent;
} BULLET_COMMAND;

typedef enum {
    BULLET_FREE = 0,
    BULLET_FLYING = 1,
    BULLET_SPAWNING = 2, // with BULLET_FLAG_SPAWN_*
    BULLET_FADING = 3, // freed when the script ends
} BULLET_STATE;

typedef struct BULLET {
    ANM_VM vm;
    VEC3 pos;
    VEC3 velocity;
    float speed;
    float angle;
    VEC3 hitbox_size; // the box that hits Aya and that photos clear
    FRAME_TIMER timer; // since the bullet was fired or began to fade
    int32_t tag; // BULLET_FLAG_TAG
    uint32_t running; // the BULLET_FLAG of the behaviors that run
    uint32_t flags; // BULLET_FLAG
    BULLET_STATE state;
    bool harmless; // never hits Aya
    bool unphotographed; // no photo clears it
    struct BULLET *next_drawn; // in its layer; only drawing reads it
    // The next bullet that BulletPool_CaptureRect found; only photo/score
    // reads it.
    struct BULLET *next_captured;
    int32_t sound; // played as a behavior starts or turns; -1 for none
    int32_t next_command;
    int32_t layer; // the draw pass, by type
    int16_t type;
    int16_t color;
    BULLET_COMMAND commands[BULLET_COMMAND_COUNT];

    struct {
        FRAME_TIMER timer;
    } start_fast;

    struct {
        FRAME_TIMER timer;
        float speed;
        VEC3 accel;
        int32_t frames;
    } accelerate;

    struct {
        FRAME_TIMER timer;
        float speed;
        float angle;
        int32_t frames;
    } curve;

    struct {
        FRAME_TIMER timer;
        float angle;
        float speed;
        int32_t frames;
        int32_t count;
        int32_t max;
    } turn;

    struct {
        float speed;
        int32_t count;
        int32_t max;
    } bounce;

    struct {
        FRAME_TIMER timer;
    } wait;

    struct {
        FRAME_TIMER timer;
    } wrap;
} BULLET;

// Holds what a pattern fires: rows rows of columns bullets each.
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
    int32_t sound; // played with BULLET_FLAG_SOUND
    int32_t bullet_sound; // BULLET::sound; -1 for none
    int32_t first_command; // the command each bullet starts from
} BULLET_SHOOTER;

typedef struct {
    BULLET bullets[BULLET_COUNT];
    int32_t count; // the bullets in play at the last update
    BULLET *layers[BULLET_LAYER_COUNT]; // the first bullet of each pass
    int32_t next_bullet; // where a pattern looks for a free bullet first
    // The rectangle that BulletPool_ClearRect clears.
    VEC3 clear_center;
    VEC3 clear_size;
} BULLET_POOL;

extern const BULLET_POOL *const g_BulletPool;

// Adds the update element (calc priority 14) and the draw element (draw
// priority 14), and clears g_BulletPool. The bullets draw from bullet.anm,
// which the player loads into PLAYER_EFFECT_ANM_SLOT.
RESULT BulletPool_Register(void);

// Removes both elements and clears g_BulletPool.
void BulletPool_Remove(void);

// Zeroes shooter, with no bullet sound.
void BulletPool_ResetShooter(BULLET_SHOOTER *shooter);

// Fires the pattern of shooter into free bullets, aimed at Aya in the
// modes that aim, until the pool is full.
void BulletPool_FirePattern(const BULLET_SHOOTER *shooter);

// Returns the first script of type in bullet.anm; its colors follow it.
int32_t BulletPool_GetTypeScript(int32_t type);

// Makes every bullet that is flying or spawning fade out.
void BulletPool_FadeAll(void);

// Turns each bullet tagged tag into its type's second set of sprites,
// sixteen scripts on, keeping its rotation and no longer turning with
// its heading; it flies along angle at speed, can neither hit Aya nor be
// photographed. With turned, it flies along its own angle plus angle,
// at its own speed when speed is -999 or less, and its sprite takes a
// frame and fades to alpha 0x40 over the next.
void BulletPool_RedirectTagged(
    int32_t tag, float angle, float speed, bool turned);

// Turns every bullet back into its type's first set of sprites, flying
// along its own angle at its own speed, able to hit Aya and to be
// photographed.
void BulletPool_RestoreAll(void);

// Stops the behaviors of each bullet tagged tag and sends it along its
// own angle at speed 4.5.
void BulletPool_ResetTagged(int32_t tag);

// Fades the sprite of each unphotographed bullet tagged tag in from
// alpha 0x40 over 30 frames.
void BulletPool_FadeInTagged(int32_t tag);

// Sets the rectangle of BulletPool_ClearRect, the frame of a photo.
void BulletPool_SetClearRect(VEC3 center, VEC3 size);

// Returns the first bullet that touches the rectangle of size around
// center and is neither free, fading nor unphotographed, the others
// linked by next_captured, or nullptr.
const BULLET *BulletPool_CaptureRect(VEC3 center, VEC3 size);

// Counts the bullets near pos, those not free or fading with a corner of
// their hitbox within radius: 1 for one up to 16 pixels wide, 4 up to 32
// and 10 up to 64.
int32_t BulletPool_CountNear(VEC3 pos, float radius);

// Frees every bullet that touches the rectangle and is neither free,
// fading nor unphotographed, each with a burst in its color and a charge
// item of that color.
void BulletPool_ClearRect(void);
