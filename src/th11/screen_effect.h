#pragma once

#include <stdint.h>

// Runs fades, flashes, dims and camera shakes: each an update element at
// calc priority 14 and, but for the shakes, a draw element at the caller's
// priority, counting frames at the game speed until it ends.

typedef struct SCREEN_EFFECT SCREEN_EFFECT;

// Fades the whole screen in from color (0xRRGGBB) over duration frames.
void ScreenEffect_FadeIn(int16_t priority, int32_t duration, uint32_t color);

// Fades the play area in from color over duration frames.
void ScreenEffect_FadeInPlayArea(
    int16_t priority, int32_t duration, uint32_t color);

// Fades the whole screen out to color over duration frames, and holds it
// for 2 more.
void ScreenEffect_FadeOut(int16_t priority, int32_t duration, uint32_t color);

// Fades the play area out to color, as ScreenEffect_FadeOut.
void ScreenEffect_FadeOutPlayArea(
    int16_t priority, int32_t duration, uint32_t color);

// Flashes the play area count times in color (0xAARRGGBB), fading from its
// alpha to 0 over duration frames each.
void ScreenEffect_Flash(
    int16_t priority, int32_t duration, int32_t count, uint32_t color);

// Darkens the whole screen to half black over duration frames and holds
// it. The handle stays valid until ScreenEffect_EndDim or
// ScreenEffect_Destroy takes it, or the chain removes the effect.
SCREEN_EFFECT *ScreenEffect_Dim(int16_t priority, int32_t duration);

// Darkens the play area as ScreenEffect_Dim.
SCREEN_EFFECT *ScreenEffect_DimPlayArea(int16_t priority, int32_t duration);

// Lightens the dim back over 8 frames, then removes it. Takes the handle;
// accepts nullptr.
void ScreenEffect_EndDim(SCREEN_EFFECT *effect);

// Removes the effect at once. Takes the handle; accepts nullptr.
void ScreenEffect_Destroy(SCREEN_EFFECT *effect);

// Shakes the background camera for duration frames, by from pixels at the
// start to to pixels at the end, in a direction on each axis that the
// gameplay generator (random.h) picks every frame.
void ScreenEffect_Shake(int32_t duration, int32_t from, int32_t to);

// Shakes the play camera by up to amplitude pixels, rising over rise
// frames, holding for hold frames and falling over fall frames. It waits
// without shaking while ScreenEffect_SetGameState holds it back.
void ScreenEffect_ShakeRamp(
    int32_t amplitude, int32_t rise, int32_t hold, int32_t fall);

// Ends fades, flashes and shakes on their next update. Dims keep running.
void ScreenEffect_Freeze(bool frozen);

// Tells the effects whether a game exists and whether it holds back
// updates and shakes. A fade-out stops counting while a game holds back
// updates; a ramped shake waits unless a game exists and holds back
// neither.
void ScreenEffect_SetGameState(
    bool exists, bool blocks_updates, bool blocks_shake);
