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

// One body shot of a volley, as a shot type aims it.
typedef struct {
    // Pixels right of the body origin.
    int16_t offset;
    uint8_t angle;
    // The index of the body shot that ends the volley.
    uint8_t last;
    // Starts the shot 16 pixels higher.
    bool lift;
} SHOT_BODY;

// One option shot of a volley, as a shot type aims it.
typedef struct {
    // Velocity in subpixels per frame.
    ENTITY_POINT velocity;
    // The index of the option shot that ends the volley.
    uint8_t last;
} SHOT_OPTION;

// One shot type's volleys. Each function reads the weapon level from shots.
typedef struct {
    // Runs before each volley; nullptr for none.
    void (*prepare)(SHOT_POOL *shots);
    // Aims body shot index of the volley fired from origin, and may set the
    // sprite of the shots after it.
    SHOT_BODY (*body)(SHOT_POOL *shots, ENTITY_POINT origin, uint8_t index);
    // Returns whether the options fire this volley, and may update the
    // pool's aim; runs only for a type with option shots.
    bool (*option_ready)(SHOT_POOL *shots);
    // Aims option shot index; nullptr when the type has no option shots.
    SHOT_OPTION (*option)(const SHOT_POOL *shots, uint8_t index);
} SHOT_POOL_STRATEGY;

// The three shot types' volleys.
extern const SHOT_POOL_STRATEGY g_ShotPoolMobility;
extern const SHOT_POOL_STRATEGY g_ShotPoolDefense;
extern const SHOT_POOL_STRATEGY g_ShotPoolAttack;

typedef struct {
    uint32_t frame;
    uint8_t back;
    uint8_t bomb_frame_mask;
} SHOT_HIT_INPUT;

// Initializes the shots once per run, with a four-frame option aging period.
void ShotPool_Init(void);

// Frees every slot at once, without tile invalidation.
void ShotPool_FreeAll(void);

// Clears the shots' stage state for type 0..2; type 2 shortens the option aging
// period.
void ShotPool_BeginStage(uint8_t type);

// Invalidates the tiles under the shots, then frees removed slots.
void ShotPool_Invalidate(bool reduce_effects);

// Runs and draws one shot frame; needs a nonzero option aging period.
void ShotPool_Update(
    bool reduce_effects, uint32_t frame, const PATTERN_BANK *patterns);

// Clears the fire target.
void ShotPool_ResetTarget(void);

// Sets the weapon level directly, for item pickups and penalties.
void ShotPool_SetWeaponLevel(uint8_t level);

// Points homing fire at a point, for boss intros and attacks.
void ShotPool_SetTarget(ENTITY_POINT target);

// Fires for keys from the body and its option on page back, for shot type 0..2,
// with retail's diagonal, speed and first-cycle quirks.
void ShotPool_Fire(
    uint8_t back, uint16_t keys, uint8_t type, ENTITY_POINT body,
    ENTITY_POINT option);

// Returns the shot damage strictly inside the box for level 0..9, back 0..1.
// The caller adds it to score.delta's low word, without carry.
int16_t ShotPool_Hit(
    SHOT_HIT_INPUT input, int16_t left, int16_t top, int16_t width,
    int16_t height);
