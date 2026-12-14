#pragma once

#include "th09/anm.h"
#include "th09/side.h"

#include "core/base/result.h"
#include "core/math/vec.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs each side's enemy bullets and lasers: fires the patterns of enemy
// scripts and attacks, moves them, and hands them to the side's player,
// whose hit areas clear them and send them on to the other side.

// The two sets of bullets of a side, each searched from its first slot.
#define BULLET_ATTACK_COUNT 0xaf
#define BULLET_SCRIPT_COUNT 0x168
#define BULLET_COUNT (BULLET_ATTACK_COUNT + BULLET_SCRIPT_COUNT)
#define LASER_COUNT 0x30
// The first 23 types have sprites; the others stay empty.
#define BULLET_TYPE_COUNT 0x20
#define BULLET_SPAWN_SPRITE_COUNT 3
#define BULLET_COMMAND_COUNT 18
#define BULLET_SIZE_CLASS_COUNT 6

// Selects the set a pattern fires into. Each set fills up on its own.
typedef enum {
    // The bullets of attacks: those the other side sends, the spirits'
    // bursts and the patterns that bullets fire.
    BULLET_SET_ATTACK = 0,
    BULLET_SET_SCRIPT = 1, // the patterns of enemy scripts
    BULLET_SET_COUNT,
} BULLET_SET;

// Selects how BulletPool_FirePattern aims the bullets of a pattern. Enemy
// scripts select a mode by number, so the numbers are fixed. A fan spreads
// its columns by angle2 around angle1. A ring spaces its columns evenly
// around a circle from angle1 and turns each row by angle2. Each row is
// slower than the row before it, from speed1 towards speed2.
typedef enum {
    BULLET_AIM_FAN_AT_PLAYER = 0, // also aims a laser at the player
    BULLET_AIM_FAN = 1,
    BULLET_AIM_RING_AT_PLAYER = 2,
    BULLET_AIM_RING = 3,
    BULLET_AIM_RING_OFFSET_AT_PLAYER = 4, // turned by half a column
    BULLET_AIM_RING_OFFSET = 5,
    BULLET_AIM_RANDOM_ANGLE = 6, // between angle2 and angle1
    BULLET_AIM_RING_RANDOM_SPEED = 7, // between speed2 and speed1
    BULLET_AIM_RANDOM = 8, // a random angle and speed, as in 6 and 7
} BULLET_AIM;

// Selects the extra behaviors of a bullet, one bit each. A bullet runs
// only the commands whose flag it has; they start in order (see
// BULLET_COMMAND). The running behaviors all run each frame, in the
// order START_FAST, ACCELERATE, CURVE, TURN, TURN_TO, TURN_AT_PLAYER, the
// bounces, WRAP_X, WRAP_Y and WAIT. The fields of the command hold their
// values. A command only flag acts at once and starts nothing.
typedef enum {
    // Starts 5 faster and slows to its speed over 16 frames.
    BULLET_FLAG_START_FAST = 0x1,
    // Plays spawn sprite 1, 2 or 3 first, at 1/2, 1/2.5 or 1/3 of the
    // velocity.
    BULLET_FLAG_SPAWN_1 = 0x2,
    BULLET_FLAG_SPAWN_2 = 0x4,
    BULLET_FLAG_SPAWN_3 = 0x8,
    // Adds args[0] along angle args[1] to the velocity for `frames` frames.
    // An angle of -990 or less is the angle of the bullet. Plays the sound
    // of the bullet as it starts, unless it is the first command.
    BULLET_FLAG_ACCELERATE = 0x10,
    // Adds args[0] to the speed and args[1] to the angle each frame, for
    // `frames` frames. Plays the sound as BULLET_FLAG_ACCELERATE does.
    BULLET_FLAG_CURVE = 0x20,
    // Turns by args[0] every `frames` frames, `count` times, each time
    // taking speed args[1], or the speed it started with when that is -999
    // or less. The speed falls towards 0 between two turns. Each turn plays
    // the sound of the bullet.
    BULLET_FLAG_TURN = 0x40,
    // Is like BULLET_FLAG_TURN, but aims at the player turned by args[0].
    BULLET_FLAG_TURN_AT_PLAYER = 0x80,
    // Is like BULLET_FLAG_TURN, but sets the angle to args[0].
    BULLET_FLAG_TURN_TO = 0x100,
    // Posts the sound of the shooter, panned, when the pattern fires.
    BULLET_FLAG_SOUND = 0x200,
    // Bounces off the edges of the play area `frames` times, taking speed
    // args[0], or keeping its own when that is negative. Every frame
    // outside counts as one bounce, and each bounce plays the sound of the
    // bullet.
    BULLET_FLAG_BOUNCE = 0x400,
    // Is like BULLET_FLAG_BOUNCE, but the bottom edge does not turn the
    // bullet.
    BULLET_FLAG_BOUNCE_NO_BOTTOM = 0x800,
    // Is not cleared by a hit area.
    BULLET_FLAG_RESIST_CLEAR = 0x1000,
    // Command only: skips the play area test for `frames` frames.
    BULLET_FLAG_STAY_OUTSIDE = 0x2000,
    // Command only: takes the sprites of type `frames`, in color `count`.
    BULLET_FLAG_CHANGE_TYPE = 0x4000,
    // Runs for `frames` frames, which holds back the commands that are not
    // concurrent.
    BULLET_FLAG_WAIT = 0x20000,
    // Command only: fades the bullet out.
    BULLET_FLAG_FADE = 0x40000,
    // Command only: plays sound `frames`, panned at the bullet.
    BULLET_FLAG_PLAY_SOUND = 0x80000,
    // Marks the bullet for the ECL patterns that act on marked bullets.
    BULLET_FLAG_MARKED = 0x100000,
    // Wraps the bullet from one side of the play area to the other for
    // `frames` frames, left and right or top and bottom. Both share the
    // count.
    BULLET_FLAG_WRAP_X = 0x400000,
    BULLET_FLAG_WRAP_Y = 0x800000,
    // Command only: fires a pattern from the bullet into
    // BULLET_SET_ATTACK, with the commands of the bullet. Bit 31 of
    // `frames` fades the bullet after it, bits 24 to 30 hold the
    // BULLET_AIM, 16 to 23 the type, 8 to 15 the color and 0 to 7 the
    // first command. count gives the columns and args speed1 and speed2.
    // The next command gives the rows in `frames`, the flags in `count`,
    // and angle1 and angle2 in args.
    BULLET_FLAG_FIRE = 0x1000000,
} BULLET_FLAG;

// Selects the extra behaviors of a laser, from the shooter's flags.
typedef enum {
    // Fades in over its start and again over its end, instead of
    // widening and narrowing. Both fades take the start's length.
    LASER_FLAG_FADE = 0x1,
} LASER_FLAG;

// Holds one step of a bullet's behavior, started when the steps before
// it have started. A step that is not concurrent waits until no
// behavior runs. A flag of 0 ends the steps.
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
    BULLET_SPAWNING_1 = 2, // with BULLET_FLAG_SPAWN_1, and so on
    BULLET_SPAWNING_2 = 3,
    BULLET_SPAWNING_3 = 4,
    BULLET_FADING = 5, // freed when the fade script ends
} BULLET_STATE;

// Holds the sprites of a bullet type and the hitbox they give it.
typedef struct {
    ANM_VM flying;
    ANM_VM spawning[BULLET_SPAWN_SPRITE_COUNT];
    ANM_VM fading;
    VEC3 hitbox_size;
    // Picks the draw pass: 5 up to 8 high, 4 or 3 up to 16, 2 or 1 up to
    // 32, 0 above.
    uint8_t size_class;
    int32_t first_sprite; // the flying sprite of the type's first color
} BULLET_SPRITES;

typedef struct BULLET {
    // Holds a copy of the sprites of the bullet type, set to its color.
    BULLET_SPRITES sprites;
    VEC3 pos;
    VEC3 velocity;
    float speed;
    float angle;
    TIMER timer;
    int32_t keep_outside_frames;
    uint32_t running; // the BULLET_FLAG of the behaviors that run
    uint32_t flags; // BULLET_FLAG
    int16_t type; // as fired; BULLET_FLAG_CHANGE_TYPE keeps it
    int16_t color;
    BULLET_STATE state;
    // Counts up while a turning or bouncing bullet is outside, freed at
    // 0x80; otherwise counts down outside and frees at 0.
    uint16_t out_of_bounds_frames;
    bool grazed; // once set, the bullet is tested only for hit areas
    bool harmless; // skips the tests against the player; ECL sets it
    // The times its pattern crossed from one side to the other.
    int8_t sent_count;
    bool doubled; // by an extra attack, which doubles a bullet once
    struct BULLET *next_drawn; // only drawing reads it
    int32_t pattern_state; // 0 when fired; the ECL patterns use it as they like
    int32_t sound; // played as a behavior starts or turns; -1 for none
    int32_t next_command;
    BULLET_COMMAND commands[BULLET_COMMAND_COUNT];

    struct {
        TIMER timer;
    } start_fast;

    struct {
        TIMER timer;
        VEC3 accel;
        int32_t frames;
    } accelerate;

    struct {
        TIMER timer;
        float speed;
        float angle;
        int32_t frames;
    } curve;

    struct {
        TIMER timer;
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
        TIMER timer;
    } wait;

    struct {
        TIMER timer;
    } wrap;
} BULLET;

// Holds what a pattern fires: rows rows of columns bullets each. Aim
// gives angle1, angle2, speed1 and speed2 their meaning (see BULLET_AIM).
// A pattern made on the fly starts from BulletPool_ResetShooter.
typedef struct {
    int16_t type;
    int16_t color;
    VEC3 pos;
    float angle1;
    float angle2;
    float speed1;
    float speed2;
    BULLET_COMMAND commands[BULLET_COMMAND_COUNT]; // copied into each bullet

    struct {
        float start_offset;
        float end_offset;
        float max_length;
        float width;
        int32_t start_frames;
        int32_t firing_frames;
        int32_t end_frames;
        int32_t hit_start_frame;
        int32_t end_hit_frames;
    } laser;

    int16_t columns;
    int16_t rows;
    BULLET_AIM aim;
    int32_t flags; // BULLET_FLAG
    int32_t sound; // posted with BULLET_FLAG_SOUND
    int32_t bullet_sound; // BULLET::sound; -1 for none
    int32_t first_command; // the command each bullet starts from
    int8_t sent_count; // BULLET::sent_count
} BULLET_SHOOTER;

typedef enum {
    LASER_STARTING = 0,
    LASER_FIRING = 1,
    LASER_ENDING = 2,
} LASER_STATE;

// Holds a beam from pos along angle, between start_offset and end_offset.
// Each frame the end moves out by speed. Once the beam is max_length
// long, the start follows.
typedef struct {
    ANM_VM beam; // only drawing reads it
    ANM_VM origin; // the glow at the start; only drawing reads it
    VEC3 pos;
    float angle;
    float start_offset;
    float end_offset;
    float max_length;
    float width;
    // Holds the width the beam has grown to while it starts, then width;
    // opcode 121 ends the laser at it.
    float base_width;
    float speed;
    int32_t start_frames;
    int32_t hit_start_frame; // the frame of LASER_STARTING that starts to hit
    int32_t duration_frames; // the length of LASER_FIRING
    // Holds the length of LASER_ENDING. With 0, the laser ends after it
    // fires.
    int32_t end_frames;
    int32_t end_hit_frames; // how long the ending beam still hits
    bool active;
    TIMER timer;
    uint16_t flags; // LASER_FLAG
    LASER_STATE state;
    bool hide_origin_while_starting; // only drawing reads it; ECL sets it
} LASER;

typedef struct {
    BULLET_SPRITES types[BULLET_TYPE_COUNT];
    // BULLET_ATTACK_COUNT bullets of BULLET_SET_ATTACK, then those of
    // BULLET_SET_SCRIPT.
    BULLET bullets[BULLET_COUNT];
    LASER lasers[LASER_COUNT];
    // The bullets in play at the last update, per set and in all.
    int32_t counts[BULLET_SET_COUNT];
    int32_t count;
    BULLET *draw_lists[BULLET_SIZE_CLASS_COUNT]; // only drawing reads them
} BULLET_POOL;

// The pools of SIDE_P1 and SIDE_P2.
extern const BULLET_POOL *const g_BulletPools;

// Adds side's update element (priority 0xc + side) and draw element
// (0x15 + side), and zeroes its pool. The update stops while the side is
// frozen; the bullets of a frozen side still draw. Each update walks the
// bullets in slot order and hands each one that may hit to side's player,
// which tests them all in its own update: one that touches its hitbox
// fades. The lasers come after, also handed to the player while they hit.
// The draw draws the lasers, then the bullets by size class, each class in
// the reverse of the walk. The sprite scripts of a bullet are part of the
// simulation: its size comes from its sprite, and its spawn and fade
// states end with their scripts. Adding loads etama.anm when it is not
// loaded yet, and sets the bullet types up from it.
RESULT BulletPool_Register(SIDE_ID side);

// Removes both elements of side and zeroes its pool.
void BulletPool_Remove(SIDE_ID side);

// Frees side's bullets and lasers for a new round.
void BulletPool_Reset(SIDE_ID side);

// Fires the pattern of shooter into the free bullets of set on side, each
// set searched from its first slot, aimed at side's player in the modes
// that aim. Posts the sound with BULLET_FLAG_SOUND. Returns the last
// bullet fired, nullptr for no rows. A full set fires nothing more, and
// returns its first bullet in play instead.
BULLET *BulletPool_FirePattern(
    SIDE_ID side, BULLET_SET set, const BULLET_SHOOTER *shooter);

// Starts a laser from shooter in side's first free slot. Returns the
// laser, or a spare laser that never runs when no slot is free.
LASER *BulletPool_SpawnLaser(SIDE_ID side, const BULLET_SHOOTER *shooter);

// Doubles each bullet of side within radius of pos that was not doubled
// yet, but for those whose type starts at etama sprite 0x14a, the attack
// sets first: fires a copy of type type in color 0 into the bullet's set
// at its angle, faster by speeds[set], and marks both as doubled. Eiki's
// extra attack does it.
void BulletPool_DoubleNear(
    SIDE_ID side, VEC3 pos, float radius, int16_t type,
    const float speeds[BULLET_SET_COUNT]);

// Stops every bullet of side and of the other side, turns it to a random
// angle, holds it for 60 frames and then speeds it up by speed along that
// angle over 60 frames. Small bullets take color 15, on the other side
// only below sprite 0x157 of etama; every second one 16 high there,
// counting the original's spare slot, turns to type 0.
void BulletPool_Scatter(SIDE_ID side, float speed);

// Zeroes shooter, with no bullet sound.
void BulletPool_ResetShooter(BULLET_SHOOTER *shooter);

// Sets command index of shooter and adds its flag to the flags.
void BulletPool_SetShooterCommand(
    BULLET_SHOOTER *shooter, int32_t index, BULLET_COMMAND command);
