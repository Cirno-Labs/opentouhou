#pragma once

#include "pc98/zun/math16.h"

// Runs MAIN's 64 sparks: small 8 by 8 cels that fly out of hits and
// explosions, fall and expire after 40 frames.

// Starts a fresh MAIN process's spark pool and allocation cursor.
void SparkPool_Begin(void);

// Stops the pool and clears every spark.
void SparkPool_End(void);

// Clears the 64 sparks while retaining the process allocation cursor.
void SparkPool_ResetStage(void);

// Draws 96 direct RNG bytes and puts the first 64 into the angle low bytes,
// as the original walks 96 slots of its 64-slot pool. Then clears only the
// allocation cursor's low byte. Keeps this separate from pool clearing so
// stage initialization can refill the shared ring and seed item drops first.
void SparkPool_SeedAngles(void);

// Attempts consecutive ring slots, consuming shared-ring RNG only for free
// slots. Count zero makes 65536 attempts. Clips centers outside the inclusive
// playfield before touching the cursor or RNG.
void SparkPool_AddRandom(MATH16_VECTOR center, int16_t radius, uint16_t count);

// Uses a WORD numerator decremented by 256, retaining its wrap and attempt
// count. Requires nonzero count when center is inside the playfield.
void SparkPool_AddCircle(MATH16_VECTOR center, int16_t radius, uint16_t count);

// Moves every alive spark, pulls it down by one subpixel per frame and
// removes it past the playfield or after 40 frames.
void SparkPool_Update(void);

// Invalidates every nonfree slot around its previous position, including
// removals. Background owns the drawing page's prepared origin.
void SparkPool_Invalidate(void);

// Draws alive sparks in color 12 using current scroll_line only when active.
// Keeps the source's single 400-row correction and leaves state unchanged.
void SparkPool_Draw(bool scroll_active);
