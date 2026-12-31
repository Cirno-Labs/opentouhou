#pragma once

#include "th11/anm.h"
#include "th11/bullet_type.h"
#include "th11/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Owns enemy bullet patterns, motion, collisions, cancellation and VMs.
// Borrows actual player collision functions and gameplay facts.

struct PLAYER_SHOTS;

#define BULLET_COUNT 2000
#define BULLET_COMMAND_COUNT 18
#define BULLET_LAYER_COUNT 6 // the draw passes, drawn from 0
#define BULLET_ANM_SLOT 6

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

// Names the commands of a bullet, one bit each; the same bits mark the
// behaviors that run. args, frames and count are the fields of the
// command. A command only flag acts at once and starts nothing. An angle
// of -990 or less is the bullet's own, and one of 990 or more aims at the
// player.
typedef enum : uint32_t {
    // Adds a five-unit speed boost that decays over seventeen frames.
    BULLET_FLAG_START_FAST = 0x1,
    // Only command zero selects spawn interrupt frames + 7 and half speed.
    BULLET_FLAG_SPAWN = 0x2,
    // Adds args[0] along args[1] for frames; sentinel angles use the rules
    // above.
    BULLET_FLAG_ACCELERATE = 0x4,
    // Adds args[0] to speed and args[1] to angle each frame.
    BULLET_FLAG_CURVE = 0x8,
    // Slows to zero over frames, turns by args[0], takes speed args[1],
    // and repeats count times. Speeds at most -999 retain the old speed.
    BULLET_FLAG_TURN = 0x10,
    // Turns toward the player plus args[0], using TURN timing and speed.
    BULLET_FLAG_TURN_AT_PLAYER = 0x20,
    // Sets angle args[0], using TURN timing and speed.
    BULLET_FLAG_TURN_TO = 0x40,
    // Posts the shooter sound after firing, even when the pool is full.
    BULLET_FLAG_SOUND = 0x80,
    // Reflects frames times at the sides in count: top1,bottom2,left4,right8.
    // Takes args[0] speed when above -990, even without a reflection.
    BULLET_FLAG_BOUNCE = 0x100,
    // Sets the cancellation-filter countdown to frames.
    BULLET_FLAG_COUNTDOWN = 0x200,
    // Defers outside removal for frames and starts the next command at once.
    BULLET_FLAG_STAY_OUTSIDE = 0x400,
    // Changes to type frames and color count, retaining the draw layer.
    BULLET_FLAG_CHANGE_TYPE = 0x800,
    // Holds nonconcurrent commands for frames scaled frames.
    BULLET_FLAG_WAIT = 0x1000,
    // Cancels the bullet, continuing the command stream.
    BULLET_FLAG_CANCEL = 0x2000,
    // Posts sound frames, panned at the bullet.
    BULLET_FLAG_PLAY_SOUND = 0x4000,
    // Wraps frames times across the horizontal or vertical playfield edges.
    BULLET_FLAG_WRAP_X = 0x20000,
    BULLET_FLAG_WRAP_Y = 0x40000,
    // Consumes two records. First: speeds args, columns count, packed frames
    // with detach bit31, aim bits24..30, type16..23, signed color8..15 and
    // first-command0..7. Second: angles args, rows frames and flags count.
    // Copies the command stream into the children; detach skips one more.
    BULLET_FLAG_FIRE = 0x80000,
    // Retains frames as command_value; no motion behavior reads it.
    BULLET_FLAG_STORE = 0x200000,
    // Continues at command frames.
    BULLET_FLAG_JUMP = 0x400000,
    // Turns args[0] of the shortest angle toward player plus args[1].
    BULLET_FLAG_HOME = 0x800000,
    // Changes appearance and sends interrupt 2.
    BULLET_FLAG_CHANGE_TYPE_FLY = 0x1000000,
    // Tweens to args XY over frames. count low byte is ANM_EASE; bit8 adds
    // the initial position. Restores scalar speed after reaching the goal.
    BULLET_FLAG_MOVE = 0x2000000,
    // Takes angle args[0] and speed args[1] when at least -990. Angles
    // at least 990 aim at the player with offset args[0] - 999.
    BULLET_FLAG_SET_VELOCITY = 0x4000000,
    // Adds the args[0] angle, args[1] speed vector for frames. Resets its
    // timer each update; expiry clears bits 0xA instead of stopping drift.
    BULLET_FLAG_DRIFT = 0x8000000,
    // Selects additive blending for nonzero frames, alpha otherwise.
    BULLET_FLAG_BLEND = 0x10000000,
    // Starts the next command at once without changing running behaviors.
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
    // Holds the play area test back while above 0; set to 10 on firing.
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
    int32_t command_value; // retained by BULLET_FLAG_STORE
    int32_t conversion; // used by stage-specific bullet fields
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
        uint32_t sides; // top 1, bottom 2, left 4, right 8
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
    float spawn_distance;
    BULLET_COMMAND commands[BULLET_COMMAND_COUNT]; // copied into each bullet
    int16_t columns;
    int16_t rows;
    BULLET_AIM aim;
    uint32_t flags; // BULLET_FLAG
    int32_t sound; // posted with BULLET_FLAG_SOUND
    int32_t bullet_sound; // BULLET::sound
    int32_t first_command; // the command each bullet starts from
} BULLET_SHOOTER;

// Keeps the view and referenced player storage alive until removal.
// Collision functions return 0 for none, 1 for a hit and 2 for a graze.
// Publish gameplay facts before calc20. Spell references stay live during
// clears.
typedef struct {
    const VEC3 *player_pos;
    int32_t (*check_rectangle)(VEC3 pos, VEC2 size);
    int32_t (*check_circle)(VEC3 pos, float radius);
    bool blocks_updates;
    bool hides_bullets;
    bool freezes_bullets;
    const uint32_t *spell_flags;
    const int32_t *spell_id;
} BULLET_INPUT;

typedef struct {
    BULLET bullets[BULLET_COUNT];
    BULLET *next_free;
    BULLET *layers[BULLET_LAYER_COUNT];
    int32_t count;
    float spawn_distance_squared;
} BULLET_POOL;

extern const BULLET_POOL *const g_BulletPool;

// Loads bullet.anm into slot 6 and registers calc20 and draw29 disabled.
// Borrows input and its actual player collision functions until removal.
// Invalid input or animation failure leaves no registration.
RESULT BulletPool_Register(const BULLET_INPUT *input);

// Removes both callbacks and VMs, keeping shared bullet.anm loaded.
void BulletPool_Remove(void);
void BulletPool_SetEnabled(bool enabled);

// Frees every bullet and marks all listed bullet.anm VMs for removal.
void BulletPool_Reset(void);

// Sets one aimed bullet at speed 2, sounds 7 and 24, and flags 0x83.
void BulletPool_ResetShooter(BULLET_SHOOTER *shooter);

// Fires rows in order until full and posts the pattern sound when requested.
void BulletPool_FirePattern(const BULLET_SHOOTER *shooter);

// Rejects spawns closer than distance_squared to the player when positive.
void BulletPool_SetSpawnDistanceSquared(float distance_squared);

// Cancels a flying or spawning bullet, leaving its fade to the sprite.
void Bullet_Clear(BULLET *bullet);

// Cancels all bullets unless the active spell is 158 through 161.
void BulletPool_ClearAll(void);
void BulletPool_ClearAllButCountdown(void);

// Cancels bullets touching the circle. Spells 158 through 161 divide its
// radius by three. Only bullets are cleared; actors and lasers have owners.
void BulletPool_ClearCircle(VEC3 pos, float radius);
void BulletPool_ClearCircleToItems(VEC3 pos, float radius);
void BulletPool_ClearCircleButCountdown(VEC3 pos, float radius, bool items);

// Sums sprite-width weights for bullets with a hitbox corner in the circle.
int32_t BulletPool_CountNearby(VEC3 pos, float radius);

// Cancels non-countdown bullets and fires the real player retaliation shot
// for visible hits, even without items. Restricted spells divide radius by 3.
void BulletPool_ClearCircleWithRetaliation(
    VEC3 pos, float radius, bool items, struct PLAYER_SHOTS *shots);

// Cancels non-countdown bullets within inclusive X bounds and at or above Y.
// Restricted spells divide half_width by 3. Actors are cleared by their owner.
void BulletPool_ClearBand(VEC3 pos, float half_width, bool items);
