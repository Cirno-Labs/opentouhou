#pragma once

#include "pc98/zun/math16.h"

// Runs MAIN's playfield effects: eight circles that grow or shrink for 16
// frames, and the shake that moves the drawing page by a few pixels.

// Names the states of a circle slot.
typedef enum {
    CIRCLE_FREE,
    CIRCLE_ALIVE,
    CIRCLE_REMOVE,
} CIRCLE_FLAG;

// Holds one circle, centered in physical pixels.
typedef struct {
    CIRCLE_FLAG flag;
    uint8_t age;
    MATH16_VECTOR center;
    int16_t radius;
    int16_t delta;
} EFFECT_CIRCLE;

// Holds the circles, their shared color and the shake state.
typedef struct {
    EFFECT_CIRCLE circles[8];
    uint8_t circle_color;
    MATH16_VECTOR shake;
    int16_t shake_time;
    int8_t redraw_time;
} EFFECT_POOL;

extern const EFFECT_POOL *const g_EffectPool;

// Starts the effects with color 13 for the circles.
void EffectPool_Init(void);

// Clears every effect.
void EffectPool_Shutdown(void);

// Clears stage circles and shake offsets, preserving process-lived timers.
void EffectPool_ResetStage(void);

// Adds a playfield Q12.4 center, dividing toward zero into physical pixels.
// Drops the request when all slots are occupied, including pending removals.
void EffectPool_AddCircle(MATH16_VECTOR center, bool growing);

// Sets the color of every circle.
void EffectPool_SetCircleColor(uint8_t color);

// Runs before actors. Circles added afterward keep their initial radius.
void EffectPool_UpdateCircles(void);

// Draws the alive circles, clipped to the playfield.
void EffectPool_DrawCircles(void);

// Shakes the playfield for the given number of frames.
void EffectPool_StartShake(int16_t frames);

// Sets the offset that the next ApplyShake moves the page by.
void EffectPool_SetShakeOffset(MATH16_VECTOR offset);

// Runs once per admitted frame after overlays. Advances the signed timer,
// moves the physical page X then Y, retains vacated strips, and invalidates
// backgrounds for two frames. Moves left offsets twice. Moves Y only within
// the playfield rows while the background does not scroll. Retains
// horizontal border spill and wrapped hidden-tail writes. Clears applied
// offsets without moving TRAM.
void EffectPool_ApplyShake(uint32_t frame);
