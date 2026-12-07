#pragma once

// The player's shots: body fire by type and level, options, and the hit
// test enemies and bosses use against them.

#include "th02/display/patterns.h"
#include "th02/playfield.h"

#include "core/base/types.h"

#define SHOT_COUNT 38

typedef struct {
    uint8_t state;
    uint8_t age;
    ENTITY_POINT position[2];
    ENTITY_POINT velocity;
    uint8_t sprite;
    uint8_t from_option;
} SHOT;

typedef struct {
    uint8_t cycle[2];
    uint8_t cooldown[2];
    uint8_t level;
    uint8_t parameter[2];
    uint8_t maximum[2];
    int8_t spread;
} SHOTS_WEAPON;

typedef struct {
    SHOT slots[SHOT_COUNT];
    uint8_t frames[SHOT_COUNT];
    SHOTS_WEAPON weapon;
    ENTITY_POINT target;
    int16_t unused_target_x;
    uint8_t fire_cycle;
    uint8_t option_active;
    int8_t option_frames_per_age;
} SHOT_POOL;

extern const SHOT_POOL *const g_ShotPool;

typedef struct {
    uint32_t frame;
    uint8_t back;
    uint8_t bomb_frame_mask;
} SHOT_HIT_INPUT;

// Initializes the shots with a four-frame option aging period, once per
// run; resets the firing cycle, weapon parameters and target.
void ShotPool_Init(void);

// Frees every slot at once, without tile invalidation.
void ShotPool_FreeAll(void);

// Clears flags and option activity at stage start, resets spread and the
// per-stage maximums for type 0..2, and the target; type 2 shortens the
// option aging period.
void ShotPool_BeginStage(uint8_t type);

// Invalidates the tiles under the shots, then frees removed slots; only
// sprites>=124 with nonzero age use 32x32 footprints.
void ShotPool_Invalidate(bool reduce_effects);

// Runs and draws one shot frame, animating even when reduced effects skip
// drawing. Requires a nonzero option aging period.
void ShotPool_Update(
    bool reduce_effects, uint32_t frame, const PATTERN_BANK *patterns);

// Clears the fire target.
void ShotPool_ResetTarget(void);

// Sets the weapon level directly, for item pickups and penalties.
void ShotPool_SetWeaponLevel(uint8_t level);

// Points homing fire at a point, for boss intros and attacks.
void ShotPool_SetTarget(ENTITY_POINT target);

// Fires for keys from the player's body and its option on page back, for
// shot type 0..2, keeping retail's diagonal precedence, signed speed quirks
// and first-cycle firing priority.
void ShotPool_Fire(
    uint8_t back, uint16_t keys, uint8_t type, ENTITY_POINT body,
    ENTITY_POINT option);

// Returns the shot damage inside the box for level 0..9, back 0..1; as in
// retail, edges are strict. The caller adds the damage to score.delta's
// low word, without carry.
int16_t ShotPool_Hit(
    SHOT_HIT_INPUT input, int16_t left, int16_t top, int16_t width,
    int16_t height);
