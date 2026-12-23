#pragma once

#include <stdint.h>

// Runs fades, flashes, dims and screen shakes: each an update element at
// calc priority 14 and, but for the shakes, a draw element at the caller's
// priority, counting frames at the game speed until it ends.

// Fades the whole screen in from color (0xRRGGBB) over duration frames.
void ScreenEffect_FadeIn(int16_t priority, int32_t duration, uint32_t color);

// Fades the play area in from color over duration frames.
void ScreenEffect_FadeInPlayArea(
    int16_t priority, int32_t duration, uint32_t color);

// Fades the whole screen out to color over duration frames, and holds it
// for 2 more.
void ScreenEffect_FadeOut(int16_t priority, int32_t duration, uint32_t color);

// Fades the whole screen out to black over 32 frames, above the menus,
// to cover it while the game loads.
void ScreenEffect_StartLoadingFade(void);

// Fades the play area out to color over duration frames, as
// ScreenEffect_FadeOut.
void ScreenEffect_FadeOutPlayArea(
    int16_t priority, int32_t duration, uint32_t color);

// Flashes the play area count times, at least once, in color
// (0xAARRGGBB), fading from its alpha to 0 over duration frames each.
void ScreenEffect_Flash(
    int16_t priority, int32_t duration, int32_t count, uint32_t color);

// Darkens the whole screen to half black over duration frames and holds it.
void ScreenEffect_Dim(int16_t priority, int32_t duration);

// Darkens the play area as ScreenEffect_Dim.
void ScreenEffect_DimPlayArea(int16_t priority, int32_t duration);

// Shakes the screen (render.h) for duration frames, by from pixels at the
// start to to pixels at the end, in a direction on each axis that the
// game's generator (stg/random.h) picks every frame.
void ScreenEffect_Shake(int32_t duration, int32_t from, int32_t to);

// Shakes the screen by up to amplitude pixels, rising over rise frames,
// holding for hold frames and falling over fall frames, as
// ScreenEffect_Shake, while a game runs and is not paused. Until then the
// effect stays without shaking; ScreenEffect_Freeze ends it.
void ScreenEffect_ShakeRamp(
    int32_t amplitude, int32_t rise, int32_t hold, int32_t fall);

// Ends every effect but the dims at its next update while set; a flash
// then ends without its last frame.
void ScreenEffect_Freeze(bool frozen);
