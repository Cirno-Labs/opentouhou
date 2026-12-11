#pragma once

// Sparks, the ring of 64 dot or sprite particles that bombs and hits spawn,
// and the stage weather: stage 1's storm sparks, stage 2's rain, stage 3's
// color vortex, stage 4's portal reveal and stages 1 and 2's lightning.

#include "th02/assets/loaders/sprite_assets.h"
#include "th02/display/draw.h"
#include "th02/playfield.h"

// Clears the sparks, once per MAIN process.
void EffectPool_InitSparks(void);

// Sets the horizontal drift applied to sparks.
void EffectPool_SetSparkDrift(int16_t acceleration_x);

// Adds sparks to the ring of 64, overwriting active ones; the cursor
// advances even for counts that add none.
void EffectPool_AddSparks(
    uint8_t back, int16_t left, uint16_t top, int16_t speed, int16_t count,
    bool as_sprite);

// Invalidates the tiles under the sparks and frees removed slots.
void EffectPool_InvalidateSparks(void);

// Moves and draws the sparks; sprites ignore clipping, dots do not.
void EffectPool_UpdateSparks(const SPARK_IMAGES *images);

// Initializes weather and particles, once per run.
void EffectPool_InitWeather(void);

// Reseeds every spark slot, sets the spark interval and age limit, resets
// the vortex timer and selects the stage's weather at stage entry.
void EffectPool_BeginStage(uint8_t stage, bool reduce_effects);

// Invalidates the tiles under the weather particles.
void EffectPool_InvalidateWeather(void);

// Runs one effects frame on the back page; requires tile sources and image
// or disabled tile mode.
void EffectPool_UpdateWeather(
    uint8_t stage, bool reduce_effects, uint8_t *slowdown);

// Starts the storm sparks (stage 1's entrance).
void EffectPool_StartStorm(void);

// Starts the shared lightning flashes.
void EffectPool_StartLightning(void);

// Stops the shared lightning flashes.
void EffectPool_StopLightning(void);
