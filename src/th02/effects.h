#pragma once

// Sparks: the ring of 64 particles bombs and hits spawn, as dots or
// sprites. Stage weather: the storm sparks of stage 1, the rain of
// stage 2, the color vortex of stage 3, the portal reveal of stage 4,
// and the lightning flashes stages 1 and 2 share.

#include "th02/assets/sprites.h"
#include "th02/display/draw.h"
#include "th02/playfield.h"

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
