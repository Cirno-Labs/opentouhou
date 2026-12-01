#pragma once

// Animates hit circles and the separate ring of twelve attack bursts. Cursors
// and active animations survive retries; positions capture the foreground
// shift at spawn.

#include "th03/random.h"

#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

void Effects_Init(void);
void Effects_AddHit(
    uint8_t player, MATH16_VECTOR center, int16_t foreground_shift);
void Effects_AddPlayerHit(
    uint8_t player, MATH16_VECTOR center, int16_t foreground_shift);
void Effects_UpdateHits(void);

// Draws the current circles from the 640x48 enemy sheet (EN2.PI), without
// changing state.
void Effects_DrawHits(const PI_IMAGE *frame, uint16_t result_frame);

void Effects_AddExplosion(
    uint8_t player, MATH16_VECTOR center, int16_t foreground_shift);
void Effects_AddConvergence(
    uint8_t player, MATH16_VECTOR center, int16_t foreground_shift);

// Consumes one random angle, including when overwriting an active slot.
void Effects_AddRotatingQuad(
    uint8_t player, MATH16_VECTOR center, int16_t foreground_shift,
    RANDOM *random);
void Effects_UpdateBursts(void);

// Rotates quads once per actual draw, in alternating slot directions.
void Effects_DrawBursts(void);
