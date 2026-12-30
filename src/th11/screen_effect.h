#pragma once

#include <stdint.h>

// Runs fades, flashes, dims and camera shakes on the update chain at
// priority 14. Drawn effects use the supplied draw priority.

typedef struct SCREEN_EFFECT SCREEN_EFFECT;

void ScreenEffect_FadeIn(int16_t priority, int32_t duration, uint32_t color);
void ScreenEffect_FadeInPlayArea(
    int16_t priority, int32_t duration, uint32_t color);
void ScreenEffect_FadeOut(int16_t priority, int32_t duration, uint32_t color);
void ScreenEffect_FadeOutPlayArea(
    int16_t priority, int32_t duration, uint32_t color);

// Flashes the play area count times, fading from color's alpha each time.
void ScreenEffect_Flash(
    int16_t priority, int32_t duration, int32_t count, uint32_t color);

// Darkens the screen or play area to half black and holds. The returned
// handle is valid until destroyed, released or removed with the chain.
SCREEN_EFFECT *ScreenEffect_Dim(int16_t priority, int32_t duration);
SCREEN_EFFECT *ScreenEffect_DimPlayArea(int16_t priority, int32_t duration);

// Starts the dim's release and consumes the handle. Accepts nullptr.
void ScreenEffect_EndDim(SCREEN_EFFECT *effect);

// Removes the effect and consumes the handle. Accepts nullptr.
void ScreenEffect_Destroy(SCREEN_EFFECT *effect);

// Shakes the background camera from from to to pixels over duration frames.
void ScreenEffect_Shake(int32_t duration, int32_t from, int32_t to);

// Shakes the play camera through rise, hold and fall while a game exists
// and neither update nor shake is blocked.
void ScreenEffect_ShakeRamp(
    int32_t amplitude, int32_t rise, int32_t hold, int32_t fall);

// Ends fades, flashes and shakes on their next update. Dims keep running.
void ScreenEffect_Freeze(bool frozen);

// Publishes game presence and its separate update and shake restrictions.
// An absent game advances fade-outs, but holds ramped shakes.
void ScreenEffect_SetGameState(
    bool exists, bool blocks_updates, bool blocks_shake);
