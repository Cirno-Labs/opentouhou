#pragma once

// Animates hit circles and the separate ring of twelve attack bursts. Cursors
// and active animations survive retries; positions capture the foreground
// shift at spawn.

#include "pc98/zun/math16.h"
#include "pc98/zun/pi.h"

void EffectPool_Init(void);
void EffectPool_AddHit(
    uint8_t player, MATH16_VECTOR center, int16_t foreground_shift);
void EffectPool_AddPlayerHit(
    uint8_t player, MATH16_VECTOR center, int16_t foreground_shift);
void EffectPool_UpdateHits(void);

// Draws the current circles from the 640x48 enemy sheet (EN2.PI), without
// changing state.
void EffectPool_DrawHits(const PI_IMAGE *frame, uint16_t result_frame);

void EffectPool_AddExplosion(
    uint8_t player, MATH16_VECTOR center, int16_t foreground_shift);
void EffectPool_AddConvergence(
    uint8_t player, MATH16_VECTOR center, int16_t foreground_shift);

// Consumes one random angle, including when overwriting an active slot.
void EffectPool_AddRotatingQuad(
    uint8_t player, MATH16_VECTOR center, int16_t foreground_shift);
void EffectPool_UpdateBursts(void);

// Rotates quads once per actual draw, in alternating slot directions.
void EffectPool_DrawBursts(void);
