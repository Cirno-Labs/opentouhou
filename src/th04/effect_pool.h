#pragma once

#include "pc98/zun/math16.h"

typedef enum {
    CIRCLE_FREE,
    CIRCLE_ALIVE,
    CIRCLE_REMOVE,
} CIRCLE_FLAG;

typedef struct {
    CIRCLE_FLAG flag;
    uint8_t age;
    MATH16_VECTOR center;
    int16_t radius;
    int16_t delta;
} EFFECT_CIRCLE;

typedef struct {
    EFFECT_CIRCLE circles[16];
    uint8_t circle_color;
    MATH16_VECTOR shake;
    int16_t shake_time;
    int8_t redraw_time;
} EFFECT_POOL;

extern const EFFECT_POOL *const g_EffectPool;

void EffectPool_Init(void);
void EffectPool_Shutdown(void);

// Clears stage circles and shake offsets, preserving process-lived timers.
void EffectPool_ResetStage(void);

// Adds a playfield Q12.4 center, dividing toward zero into physical pixels.
// Drops the request when all slots are occupied, including pending removals.
void EffectPool_AddCircle(MATH16_VECTOR center, bool growing);
void EffectPool_SetCircleColor(uint8_t color);

// Runs before actors. Circles added afterward keep their initial radius.
void EffectPool_UpdateCircles(void);
void EffectPool_DrawCircles(void);

void EffectPool_StartShake(int16_t frames);
void EffectPool_SetShakeOffset(MATH16_VECTOR offset);

// Runs once per admitted frame after overlays. Advances the signed timer,
// moves the physical page X then Y, retains vacated strips, and invalidates
// backgrounds for two frames. Retains horizontal border spill and wrapped
// hidden-tail writes. Clears applied offsets without moving TRAM.
void EffectPool_ApplyShake(uint32_t frame);
