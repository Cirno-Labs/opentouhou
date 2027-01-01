#pragma once

#include "th11/anm.h"
#include "th11/bullet_type.h"
#include "th11/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs the enemy bullets: fires the patterns of enemy scripts, moves the
// bullets and clears them. Lasers run in laser_pool.

struct PLAYER_SHOTS;

#define BULLET_COUNT 2000
#define BULLET_COMMAND_COUNT 18
#define BULLET_LAYER_COUNT 6 // the draw passes, drawn from 0
#define BULLET_ANM_SLOT 6
// The bullet sound of a shooter whose bullets play none.
#define BULLET_NO_SOUND (-1)

// Bound the restricted spell cards, during which clears are smaller:
// BulletPool_ClearAll does nothing and the circle and band are a third.
#define BULLET_RESTRICTED_SPELL_FIRST 158
#define BULLET_RESTRICTED_SPELL_LAST 161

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

// Names the edges of the play area that BULLET_FLAG_BOUNCE bounces off.
typedef enum : uint32_t {
    BULLET_SIDE_TOP = 0x1,
    BULLET_SIDE_BOTTOM = 0x2,
    BULLET_SIDE_LEFT = 0x4,
    BULLET_SIDE_RIGHT = 0x8,
} BULLET_SIDE;

// Names the commands of a bullet, one bit each; the same bits mark the
// behaviors that run. args, frames and count are the fields of the
// command. A command only flag acts at once and starts nothing. An angle
// of -990 or less is the bullet's own, and one of 990 or more aims at the
// player.
typedef enum : uint32_t {
    // Starts 5 faster and slows to its speed over 16 frames.
    BULLET_FLAG_START_FAST = 0x1,
    // As command 0 only: plays spawn interrupt 7 + `frames` of its sprite
    // first, at half speed.
    BULLET_FLAG_SPAWN = 0x2,
    // Adds args[0] along angle args[1] to the velocity, and args[0] to
    // the speed, for `frames` frames.
    BULLET_FLAG_ACCELERATE = 0x4,
    // Adds args[0] to the speed and args[1] to the angle each frame, for
    // `frames` frames.
    BULLET_FLAG_CURVE = 0x8,
    // Turns by args[0] every `frames` frames, `count` times, each time
    // taking speed args[1], or its speed when that is -999 or less.
    BULLET_FLAG_TURN = 0x10,
    // Is like BULLET_FLAG_TURN, but aims at the player turned by args[0].
    BULLET_FLAG_TURN_AT_PLAYER = 0x20,
    // Is like BULLET_FLAG_TURN, but sets the angle to args[0].
    BULLET_FLAG_TURN_TO = 0x40,
    // Posts the shooter's sound, panned, when the pattern fires.
    BULLET_FLAG_SOUND = 0x80,
    // Bounces `frames` times off the BULLET_SIDE edges in `count`. Takes
    // speed args[0] each frame unless that is -990 or less.
    BULLET_FLAG_BOUNCE = 0x100,
    // Command only: is left by the cancels that skip the bullets with a
    // countdown for `frames` frames.
    BULLET_FLAG_COUNTDOWN = 0x200,
    // Command only: skips the play area test for `frames` frames; starts
    // the next command at once.
    BULLET_FLAG_STAY_OUTSIDE = 0x400,
    // Command only: takes the sprite of type `frames`, in color `count`.
    BULLET_FLAG_CHANGE_TYPE = 0x800,
    // Runs for `frames` frames, which holds back the commands that are not
    // concurrent.
    BULLET_FLAG_WAIT = 0x1000,
    // Command only: cancels the bullet.
    BULLET_FLAG_CANCEL = 0x2000,
    // Command only: plays sound `frames`, panned at the bullet.
    BULLET_FLAG_PLAY_SOUND = 0x4000,
    // Wraps the bullet from one side of the play area to the other,
    // `frames` times, left and right or top and bottom.
    BULLET_FLAG_WRAP_X = 0x20000,
    BULLET_FLAG_WRAP_Y = 0x40000,
    // Command only: fires a pattern from the bullet, with the commands of
    // the bullet. Takes this command and the next one; the layout of the
    // pair is in bullet_pool.c.
    BULLET_FLAG_FIRE = 0x80000,
    // Command only: stores `frames` in command_value; starts the next
    // command at once.
    BULLET_FLAG_STORE = 0x200000,
    // Command only: goes on from command `frames`.
    BULLET_FLAG_JUMP = 0x400000,
    // Turns towards the player, turned by args[1], by args[0] of the
    // difference each frame, for `frames` frames.
    BULLET_FLAG_HOME = 0x800000,
    // Command only: is like BULLET_FLAG_CHANGE_TYPE, and also sends the
    // sprite its fly interrupt.
    BULLET_FLAG_CHANGE_TYPE_FLY = 0x1000000,
    // Moves to the position in args over `frames` frames, eased, then
    // takes back its speed.
    BULLET_FLAG_MOVE = 0x2000000,
    // Command only: sets the angle to args[0] and the speed to args[1], or
    // aims at the player.
    BULLET_FLAG_SET_VELOCITY = 0x4000000,
    // Adds a velocity of speed args[1] along angle args[0] to the position
    // each frame, with no end. When `frames` is 0 or less, ends
    // BULLET_FLAG_SPAWN and BULLET_FLAG_CURVE each frame instead.
    BULLET_FLAG_DRIFT = 0x8000000,
    // Command only: blends the sprite additively when `frames` is nonzero,
    // by alpha otherwise.
    BULLET_FLAG_BLEND = 0x10000000,
    // Command only: does nothing and starts the next command at once.
    BULLET_FLAG_NOP = 0x80000000,
} BULLET_FLAG;

// Holds one step of a bullet's behavior, started when the steps before it
// have started. A flag of 0 ends the steps.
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
    FRAME_TIMER auxiliary_timer;
    // Holds the play area test back while above 0; firing sets it to 10.
    int32_t keep_outside_frames;
    // Counts down; the cancels can skip a bullet while it is nonzero.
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
    bool circle_hitbox;
    int32_t command_value; // set by BULLET_FLAG_STORE
    // Marks a field bullet, one that a field conversion made and that can
    // turn back into a plain one.
    bool converted;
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
        uint32_t sides; // BULLET_SIDE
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
    struct {
        FRAME_TIMER timer;
        VEC3 goal;
        float speed;
        int32_t frames;
        ANM_INTERP_FLOAT interp;
    } move;
    struct {
        FRAME_TIMER timer;
        VEC3 velocity;
        int32_t frames;
    } drift;
} BULLET;

// Holds what a pattern fires: rows rows of columns bullets each. aim
// gives angle1, angle2, speed1 and speed2 their meaning (see BULLET_AIM).
typedef struct {
    int16_t type;
    int16_t color;
    VEC3 pos;
    float angle1;
    float angle2;
    float speed1;
    float speed2;
    float spawn_distance; // how far out from pos the bullets start
    BULLET_COMMAND commands[BULLET_COMMAND_COUNT]; // copied into each bullet
    int16_t columns;
    int16_t rows;
    BULLET_AIM aim;
    uint32_t flags; // BULLET_FLAG
    int32_t sound; // posted with BULLET_FLAG_SOUND
    int32_t bullet_sound; // BULLET::sound, or BULLET_NO_SOUND
    int32_t first_command; // the command each bullet starts from
} BULLET_SHOOTER;

// Holds what the bullets read of the player and the game. It must stay
// valid until BulletPool_Remove; the flags are read on each update.
typedef struct {
    const VEC3 *player_pos;
    // Tests a box against the player: 0 for none, 1 for a hit, 2 for a
    // graze.
    int32_t (*check_rectangle)(VEC3 pos, VEC2 size);
    // Tests a circle against the player, returning as check_rectangle.
    int32_t (*check_circle)(VEC3 pos, float radius);
    // Skips the update while set.
    bool blocks_updates;
    // Skips the update and the draw while set.
    bool hides_bullets;
    // Keeps the bullets still while set.
    bool freezes_bullets;
    // Points at SPELL_CARD::active, which is set while a card runs.
    const bool *spell_active;
    // Points at SPELL_CARD::card.
    const int32_t *spell_id;
} BULLET_INPUT;

typedef struct {
    BULLET bullets[BULLET_COUNT];
    BULLET *next_free; // where the search for a free bullet starts
    BULLET *layers[BULLET_LAYER_COUNT]; // the first bullet of each pass
    int32_t count; // the bullets of the last update
    // The distance squared from the player inside which no bullet fires.
    float spawn_distance_squared;
    // Holds the center of BulletPool_ClearRect's rectangle.
    VEC3 clear_center;
    // Holds the size of BulletPool_ClearRect's rectangle.
    VEC3 clear_size;
} BULLET_POOL;

extern const BULLET_POOL *const g_BulletPool;

// Loads bullet.anm into BULLET_ANM_SLOT, unless it is there, and adds the
// update (priority 20) and draw (29) elements, disabled and with no
// bullets. Fails, adding nothing, when input lacks a field or bullet.anm
// lacks a script.
RESULT BulletPool_Register(const BULLET_INPUT *input);

// Removes the elements and the bullets; leaves bullet.anm loaded.
void BulletPool_Remove(void);

// Enables or disables the update and draw elements together.
void BulletPool_SetEnabled(bool enabled);

// Frees every bullet without its cancel, and marks each VM that runs
// bullet.anm for removal.
void BulletPool_Reset(void);

// Sets shooter up as a script's RESET_SHOOTER does: one bullet at speed 2,
// sounds 7 and 0x18, flags START_FAST, SPAWN and SOUND.
void BulletPool_ResetShooter(BULLET_SHOOTER *shooter);

// Fires the pattern of shooter, row by row, until the pool is full; then
// posts its sound with BULLET_FLAG_SOUND.
void BulletPool_FirePattern(const BULLET_SHOOTER *shooter);

// Makes BulletPool_FirePattern skip the bullets that would start closer
// than the square root of distance_squared to the player. 0 skips none.
void BulletPool_SetSpawnDistanceSquared(float distance_squared);

// Cancels a flying or spawning bullet: in the play area it plays its
// cancel script and fades, outside it is freed.
void Bullet_Clear(BULLET *bullet);

// Sends every flying harmful bullet that bullet.anm script 34 draws back
// along its angle at speed, and cancels those within diameter / 2 of pos.
void BulletPool_Reverse(VEC3 pos, float speed, float diameter);

// Returns the next flying harmful bullet after previous that bullet.anm
// script draws, or nullptr past the last. A null previous starts the scan.
const BULLET *BulletPool_NextOfScript(const BULLET *previous, int32_t script);

// Cancels every bullet as Bullet_Clear does. Does nothing during a
// restricted spell card.
void BulletPool_ClearAll(void);

// Cancels the bullets as BulletPool_ClearAll does but for those whose
// countdown runs.
void BulletPool_ClearAllButCountdown(void);

// Frees the bullets whose hitboxes touch the pool's clear rectangle, each
// with a clear effect tinted by its color. Does nothing during a
// restricted spell card. Nothing sets the rectangle, so it stays a point
// at the origin.
void BulletPool_ClearRect(void);

// Frees the bullets as BulletPool_ClearRect does, each with an
// ITEM_CANCEL.
void BulletPool_ClearRectToItems(void);

// Returns radius as the circle clears use it: a third of it during a
// restricted spell card.
float BulletPool_ClearRadius(float radius);

// Cancels the bullets that touch a circle at pos of radius. During a
// restricted spell card, the radius is a third.
void BulletPool_ClearCircle(VEC3 pos, float radius);

// Cancels the bullets as BulletPool_ClearCircle does, and drops an
// ITEM_CANCEL for each that is in the play area.
void BulletPool_ClearCircleToItems(VEC3 pos, float radius);

// Cancels the bullets as BulletPool_ClearCircle does, or into items as
// BulletPool_ClearCircleToItems does, but for those whose countdown runs.
void BulletPool_ClearCircleButCountdown(VEC3 pos, float radius, bool items);

// Counts the bullets with a hitbox corner in a circle at pos of radius,
// weighted by sprite width: 1 up to 16 pixels, 4 up to 32, 10 up to 64.
int32_t BulletPool_CountNearby(VEC3 pos, float radius);

// Cancels the bullets as BulletPool_ClearCircleButCountdown does. Each in
// the play area also fires a player retaliation shot back along its path.
void BulletPool_ClearCircleWithRetaliation(
    VEC3 pos, float radius, bool items, struct PLAYER_SHOTS *shots);

// Cancels the bullets whose countdown is out within half_width of pos.x
// and at or above pos.y, as BulletPool_ClearCircleButCountdown does. During
// a restricted spell card, the half width is a third.
void BulletPool_ClearBand(VEC3 pos, float half_width, bool items);

// Clears the flying harmful bullets of color on the beam from pos at
// angle, which is 295 long and 16 wide.
void BulletPool_ClearBeam(VEC3 pos, float angle, int16_t color);

// Turns the flying harmful bullets well inside the ripple of radius
// around center into field bullets, with a sound. The field bullets
// outside it turn back into plain ones. Each keeps its color group.
void BulletPool_ConvertRadial(VEC3 center, float radius);

// Turns the flying harmful bullets that fly within width of an angle into
// field bullets, with a sound. The field bullets outside it turn back into
// plain ones. Bullets of color 1 and 6 go by paired_angle, the rest by
// other_angle. Each also first takes type 1 if it is of color 1 or 6 and
// type 0 if not, even one that stays as it is.
void BulletPool_ConvertAngular(
    float paired_angle, float other_angle, float width);
