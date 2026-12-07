#pragma once

// Pellets hit the player, and the player's bomb raises their speed, so this
// module and the player include each other as the original's units do.

#include "th01/assets/loaders/sprite_assets.h"
#include "th01/player.h"

#include "pc98/zun/math16.h"

#define PELLETS_COUNT 100

typedef enum {
    PELLET_REGULAR = 0,
    PELLET_GRAVITY,
    PELLET_SLING_AIMED,
    PELLET_BOUNCE_FROM_TOP_THEN_GRAVITY,
    PELLET_FALL_STRAIGHT_FROM_TOP_THEN_REGULAR,
    PELLET_SPIN,
    PELLET_CHASE,
} PELLET_MOTION;

typedef enum {
    PELLET_GROUP_SINGLE = 1,
    PELLET_GROUP_SINGLE_AIMED = 12,
    PELLET_GROUP_TWO_WIDE,
    PELLET_GROUP_TWO_NARROW,
    PELLET_GROUP_THREE_WIDE,
    PELLET_GROUP_THREE_NARROW,
    PELLET_GROUP_FOUR_WIDE,
    PELLET_GROUP_FOUR_NARROW,
    PELLET_GROUP_FIVE_WIDE,
    PELLET_GROUP_FIVE_NARROW,
    PELLET_GROUP_TWO_WIDE_AIMED,
    PELLET_GROUP_TWO_NARROW_AIMED,
    PELLET_GROUP_THREE_WIDE_AIMED,
    PELLET_GROUP_THREE_NARROW_AIMED,
    PELLET_GROUP_FOUR_WIDE_AIMED,
    PELLET_GROUP_FOUR_NARROW_AIMED,
    PELLET_GROUP_FIVE_WIDE_AIMED,
    PELLET_GROUP_FIVE_NARROW_AIMED,
    PELLET_GROUP_RANDOM_NARROW_AIMED,
    PELLET_GROUP_RANDOM_WIDE,
} PELLET_GROUP;

typedef struct {
    bool moving;
    bool not_rendered;
    uint8_t motion_type;
    int16_t left;
    int16_t top;
    int16_t previous_left;
    int16_t previous_top;
    int16_t from_group;
    MATH16_VECTOR spin_center;
    MATH16_VECTOR velocity;
    MATH16_VECTOR spin_velocity;
    int16_t age;
    int16_t speed;
    int16_t decay_frame;
    int16_t cloud_frame;
    int16_t cloud_left;
    int16_t cloud_top;
    int16_t angle;
    int16_t sling_direction;
} PELLET;

typedef struct {
    PELLET slots[PELLETS_COUNT];
    int16_t alive_count_excluding_clouds_after_reset;
    // Uses 1/40 pixel units, normally -15 through 20.
    int16_t speed;
    // Accumulates destroyed-pellet score in unsigned 16 bits until committed.
    uint16_t destroy_score_delta;
    bool interlace_field;
    bool interlace;
    bool spawn_with_cloud;
} PELLET_POOL;

extern const PELLET_POOL *const g_PelletPool;

// Zeroes the pellets and their shared speed for a new world.
void PelletPool_Init(void);

// Removes moving pellets and sets the count to zero; delay clouds survive.
// The count can go negative and does not report pool occupancy.
void PelletPool_EraseAndResetMoving(void);

// Spawns a group into free slots, in Q12.4 speeds and integer-pixel positions.
// Rejects groups outside [-8,639] by [56,400], whose velocities the original
// reads uninitialized.
void PelletPool_AddGroup(
    int32_t difficulty, int16_t left, int16_t top, PELLET_GROUP group,
    int16_t speed);
void PelletPool_AddSingle(
    int32_t difficulty, int16_t left, int16_t top, uint8_t angle,
    int16_t speed_base, PELLET_MOTION motion, int16_t speed_for_motion,
    int16_t spin_center_x, int16_t spin_center_y);

// Slows each moving, non-decaying pellet, starts decay and awards 10.
// Pending clouds are excluded. Overflow of the shared score wraps.
void PelletPool_Decay(void);
void PelletPool_SpeedLower(int16_t max, int16_t delta);
void PelletPool_SpeedRaise(int16_t delta);

// Sets the speed, unclamped.
void PelletPool_SetSpeed(int16_t speed);

// Sets whether new pellets start as a cloud.
void PelletPool_SpawnWithCloud(bool cloud);

// Clears the destroyed-pellet score once the caller adds it.
void PelletPool_ClearDestroyScore(void);

// Draws and tests every other moving pellet per frame, alternating, until
// PelletPool_Init.
void PelletPool_Interlace(void);

// Moves pellets, updates shots once, then draws pellets and tests the Orb
// and player. Run it as the Orb composite's pellets_update, after its wait;
// never update shots separately.
void PelletPool_UpdateAndRender(
    const PELLET_ASSETS *assets, const PTN *stage_sprites);
