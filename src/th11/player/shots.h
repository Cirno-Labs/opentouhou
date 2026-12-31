#pragma once

#include "th11/player/movement.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Owns firing, player projectiles and the regions that damage enemies.
// Borrows movement, shot data and ordered target views from their owners.

#define PLAYER_BULLET_COUNT 256
#define PLAYER_DAMAGE_SOURCE_COUNT 32
#define PLAYER_LASER_COUNT (PLAYER_OPTION_COUNT + 1)
#define PLAYER_SHOT_LAYER 22

typedef struct PLAYER_TARGET PLAYER_TARGET;

// Keeps references to an enemy's actual position and flags. The view and its
// storage remain valid until Player_DropTarget and removal from the list.
struct PLAYER_TARGET {
    const VEC3 *pos;
    const uint32_t *flags;
    const PLAYER_TARGET *next;
};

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
    PLAYER_BULLET_HIT,
} PLAYER_BULLET_STATE;

typedef struct {
    FRAME_TIMER timer;
    PLAYER_MOTION motion;
    PLAYER_BULLET_STATE state;
    ANM_ID vm;
    ANM_ID auxiliary_vm;
    const PLAYER_TARGET *target;
    bool hit_this_frame;
    bool hitting;
    int32_t damage;
    float acceleration;
    const SHOT *shot;
} PLAYER_BULLET;

typedef struct {
    float radius;
    float growth;
    float angle;
    float angular_velocity;
    float width;
    float height;
    PLAYER_MOTION motion;
    FRAME_TIMER lifetime;
    int32_t damage;
    int32_t accumulated;
    int32_t limit;
    int32_t period;
    uint32_t flags;
} PLAYER_DAMAGE_SOURCE;

typedef struct {
    const PLAYER_TARGET *targets;
    bool bomb_active;
    bool blocked;
    bool host_present; // differs from the host's enabled flag
} PLAYER_SHOT_INPUT;

typedef struct PLAYER_SHOTS {
    const PLAYER_MOVEMENT *movement;
    FRAME_TIMER fire_timer;
    PLAYER_BULLET bullets[PLAYER_BULLET_COUNT];
    bool laser_active[PLAYER_LASER_COUNT];
    const PLAYER_TARGET *tracked;
    bool tracking_locked;
    PLAYER_DAMAGE_SOURCE damage_sources[PLAYER_DAMAGE_SOURCE_COUNT];
    SHOT retaliation_shot;
} PLAYER_SHOTS;

// Creates empty pools and a stopped firing timer. Borrows initialized movement
// and its loaded shot type. Invalid layouts leave shots empty.
RESULT Player_CreateShots(PLAYER_SHOTS *shots, const PLAYER_MOVEMENT *movement);

// Removes owned projectile animations and clears shots, keeping borrowed data.
// Does nothing for empty shots.
void Player_DestroyShots(PLAYER_SHOTS *shots);

// Runs the fire cycle for the controller's alive and firing gates. A false
// can_fire stops the timer; a non-alive state only clears target tracking.
void Player_UpdateFiring(
    PLAYER_SHOTS *shots, bool alive, bool can_fire, uint16_t word);

// Moves every projectile with the actual bomb, dialogue and target facts.
// Targets and their list remain stable during the call.
void Player_UpdateShots(PLAYER_SHOTS *shots, const PLAYER_SHOT_INPUT *input);

// Advances damage regions in the controller's phase before firing and shots.
void Player_UpdateDamageSources(PLAYER_SHOTS *shots);

// Samples shots, actual special damage and regions, compresses the total and
// awards score. An unchanged state frame returns zero without mutations. The
// controller applies that gate before computing special_damage too.
// Both pos and size use playfield coordinates; size gives the full width and
// height of the target box centered on pos.
int32_t Player_CalcShotDamage(
    PLAYER_SHOTS *shots, VEC3 pos, VEC3 size, bool frame_changed,
    bool bomb_active, int32_t special_damage);

// Adds a growing circle to the first free region, dropping it when full.
void Player_AddDamageCircle(
    PLAYER_SHOTS *shots, VEC3 pos, float radius, float growth, int32_t lifetime,
    int32_t damage);

// Keeps the eligible target only while tracking is unlocked, then locks it.
void Player_TrackTarget(PLAYER_SHOTS *shots, const PLAYER_TARGET *target);

// Clears every reference before target and its referenced storage are freed.
void Player_DropTarget(PLAYER_SHOTS *shots, const PLAYER_TARGET *target);

// Fires the compiled retaliation shot from pos along angle, dropping it when
// the projectile pool is full. Keeps its descriptor alive in shots.
void Player_FireRetaliationShot(PLAYER_SHOTS *shots, VEC3 pos, float angle);
