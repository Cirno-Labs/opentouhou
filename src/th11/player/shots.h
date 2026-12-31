#pragma once

#include "th11/player/movement.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Fires the player's shots, moves them and adds up the damage that they
// and the circles left by specials deal to enemies.

#define PLAYER_BULLET_COUNT 256
#define PLAYER_DAMAGE_SOURCE_COUNT 32
#define PLAYER_LASER_COUNT (PLAYER_OPTION_COUNT + 1)
#define PLAYER_SHOT_LAYER 22

typedef struct PLAYER_TARGET PLAYER_TARGET;

// Holds an enemy that homing shots can aim at, in a list of them. The
// pointers stay valid until Player_DropTarget.
struct PLAYER_TARGET {
    const VEC3 *pos;
    const uint32_t *flags;
    const PLAYER_TARGET *next;
};

// Holds how a bullet or a damage region moves. It steps by velocity, or
// with flags set, it turns around velocity as a center.
typedef struct {
    VEC3 pos;
    VEC3 velocity;
    float speed;
    float angle;
    float radius;
    float radial_velocity;
    float tilt;
    float ellipse_ratio;
    uint32_t flags;
} PLAYER_MOTION;

typedef enum {
    PLAYER_BULLET_FREE,
    PLAYER_BULLET_FLYING,
    // Plays its hit animation, slowed, and deals no more damage.
    PLAYER_BULLET_HIT,
} PLAYER_BULLET_STATE;

typedef struct {
    FRAME_TIMER timer;
    PLAYER_MOTION motion;
    PLAYER_BULLET_STATE state;
    ANM_ID vm;
    ANM_ID auxiliary_vm;
    // Points at the enemy that the bullet homes on, or is null.
    const PLAYER_TARGET *target;
    // Records that the bullet touched an enemy this frame.
    bool hit_this_frame;
    // Records that the bullet plays its hitting animation.
    bool hitting;
    int32_t damage;
    // Holds the sideways drift that some falling shots add each frame.
    float acceleration;
    const SHOT *shot;
} PLAYER_BULLET;

// Holds a region that damages the enemies it touches every few frames, until
// lifetime counts down to 0.
typedef struct {
    float radius;
    // Holds how much the radius grows each frame.
    float growth;
    float angle;
    float angular_velocity;
    float width;
    float height;
    PLAYER_MOTION motion;
    FRAME_TIMER lifetime;
    int32_t damage;
    // Adds up the damage dealt so far.
    int32_t accumulated;
    // Drops damage to 0 once accumulated reaches it.
    int32_t limit;
    // Skips the frames where lifetime is a multiple of it.
    int32_t period;
    uint32_t flags;
} PLAYER_DAMAGE_SOURCE;

typedef struct {
    // Lists the enemies that homing shots can aim at.
    const PLAYER_TARGET *targets;
    // Pulls gravity shots up by 0.6 rather than 0.38 a frame, as a running
    // special does.
    bool special_gravity;
    // Ends the lasers, as dialogue does.
    bool blocked;
    // Ends the lasers when false.
    bool host_present;
} PLAYER_SHOT_INPUT;

typedef struct PLAYER_SHOTS {
    const PLAYER_MOVEMENT *movement;
    // Counts the fire cycle, -1 while it stops.
    FRAME_TIMER fire_timer;
    PLAYER_BULLET bullets[PLAYER_BULLET_COUNT];
    // Records the lasers that are out, by firing point.
    bool laser_active[PLAYER_LASER_COUNT];
    // Points at the enemy that retaliation shots home on.
    const PLAYER_TARGET *tracked;
    // Keeps tracked until the fire cycle stops or the target is dropped.
    bool tracking_locked;
    PLAYER_DAMAGE_SOURCE damage_sources[PLAYER_DAMAGE_SOURCE_COUNT];
    SHOT retaliation_shot;
} PLAYER_SHOTS;

// Creates the shots with a stopped fire cycle, for movement and its shot
// type. Fails if movement is not set up or the shot type's lists do not
// fit the character and partner.
RESULT Player_CreateShots(PLAYER_SHOTS *shots, const PLAYER_MOVEMENT *movement);

// Removes the animations of the bullets and clears shots.
void Player_DestroyShots(PLAYER_SHOTS *shots);

// Runs the fire cycle for one frame, firing the shots of the power level
// that are due. A false can_fire stops the cycle. A player that is not
// alive fires nothing and forgets the tracked target.
void Player_UpdateFiring(
    PLAYER_SHOTS *shots, bool alive, bool can_fire, uint16_t word);

// Moves every bullet for one frame and removes those that leave the play
// area or end.
void Player_UpdateShots(PLAYER_SHOTS *shots, const PLAYER_SHOT_INPUT *input);

// Moves and grows the damage regions for one frame, ending those whose
// lifetime is out.
void Player_UpdateDamageSources(PLAYER_SHOTS *shots);

// Caps damage at 80, with diminishing returns past 30.
int32_t Player_CapDamage(int32_t damage);

// Returns the damage that the bullets, the regions and special_damage deal
// to the box of size centered on pos, and awards its score. The total is
// capped as Player_CapDamage does. Returns 0 when the frame did not
// change.
int32_t Player_CalcShotDamage(
    PLAYER_SHOTS *shots, VEC3 pos, VEC3 size, bool frame_changed,
    bool bomb_active, int32_t special_damage);

// Adds a damage circle that grows by growth each frame for lifetime frames.
// Does nothing when every region is in use.
void Player_AddDamageCircle(
    PLAYER_SHOTS *shots, VEC3 pos, float radius, float growth, int32_t lifetime,
    int32_t damage);

// Makes target the one that retaliation shots home on, unless tracking is
// locked. Either way it locks tracking.
void Player_TrackTarget(PLAYER_SHOTS *shots, const PLAYER_TARGET *target);

// Forgets target in every bullet and in tracking. Call it before target is
// freed.
void Player_DropTarget(PLAYER_SHOTS *shots, const PLAYER_TARGET *target);

// Fires a retaliation shot from pos along angle, which homes on the tracked
// target. Does nothing when every bullet is in use.
void Player_FireRetaliationShot(PLAYER_SHOTS *shots, VEC3 pos, float angle);
