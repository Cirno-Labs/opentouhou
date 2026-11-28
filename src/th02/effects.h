#pragma once

// Sparks: the ring of 64 particles bombs and hits spawn, as dots or
// sprites. Stage weather: the storm sparks of stage 1, the rain of
// stage 2, the color vortex of stage 3, the portal reveal of stage 4,
// and the lightning flashes stages 1 and 2 share.

#include "th02/assets/sprites.h"
#include "th02/display/draw.h"
#include "th02/entity.h"

#define SPARK_COUNT 64

typedef struct {
    uint8_t state;
    uint8_t age;
    ENTITY_POINT position[2];
    ENTITY_POINT velocity;
    uint8_t drawing;
    uint8_t reserved_1;
    uint8_t angle;
    uint8_t base_speed;
    uint8_t reserved_2;
    uint8_t preferred;
} SPARK;

typedef struct {
    SPARK slots[SPARK_COUNT];
    uint16_t next;
    int16_t acceleration_x;
    uint8_t sprite_interval;
    uint8_t age_limit;
} SPARKS;

extern const SPARKS *const g_Sparks;

#define STAGE_PARTICLE_COUNT 50

typedef struct {
    ENTITY_STATE state;
    ENTITY_POINT position[2];
    int16_t speed;
} STAGE_PARTICLE;

typedef struct {
    STAGE_PARTICLE particles[STAGE_PARTICLE_COUNT];
    int16_t storm_frame;
    uint16_t rain_frame;
    uint16_t lightning_frame;
    uint16_t lightning_next;
    uint16_t vortex_frame;
    bool rain_clip_reset;
    int16_t radius;
    int16_t center_x;
    int16_t center_y;
    uint8_t angle;
    ENTITY_POINT dots[2][64];
    uint16_t portal_top;
    uint8_t stage;
} STAGE_EFFECTS;

extern const STAGE_EFFECTS *const g_StageEffects;

// Clears the sparks, once per MAIN process.
void Effects_InitSparks(void);

// Reseeds every slot and sets the sprite interval and age limit at stage
// start.
void Effects_ResetSparksStage(bool reduce_effects);

// Sets the horizontal drift applied to sparks.
void Effects_SetSparkDrift(int16_t acceleration_x);

// Adds sparks to the ring of 64, overwriting active ones; the cursor
// advances even for counts that add none.
void Effects_AddSparks(
    uint8_t back, int16_t left, uint16_t top, int16_t speed, int16_t count,
    bool as_sprite);

// Invalidates the tiles under the sparks and frees removed slots.
void Effects_InvalidateSparks(PLAYFIELD_PAGES pages);

// Moves and draws the sparks; sprites ignore clipping, dots do not.
void Effects_UpdateSparks(PLAYFIELD_PAGES pages, const SPARK_IMAGES *images);

// Initializes weather and particles, once per run.
void Effects_InitWeather(void);

// Resets the vortex timer and selects the stage's effect at stage entry.
void Effects_ResetWeatherStage(uint8_t stage);

// Invalidates the tiles under the weather particles.
void Effects_InvalidateWeather(PLAYFIELD_PAGES pages);

// Runs one effects frame on the back page; requires tile sources and image
// or disabled tile mode.
void Effects_UpdateWeather(
    PLAYFIELD_PAGES pages, uint8_t stage, bool reduce_effects,
    uint8_t *slowdown);

// Starts the storm sparks (stage 1's entrance).
void Effects_StartStorm(void);

// Starts the shared lightning flashes.
void Effects_StartLightning(void);

// Stops the shared lightning flashes.
void Effects_StopLightning(void);
