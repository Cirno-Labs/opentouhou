#pragma once

#include <stdint.h>

// Runs full-screen fades, play area flashes, the sprite shakes and the
// fade of the loading screen, each in its own chain elements.

// Fades the whole screen in from color over duration frames. As every
// effect but the shakes, adds an update element (priority 3) and a draw
// element, removed when it ends, and counts frames at the game speed.
void ScreenEffect_FadeIn(int32_t duration, uint32_t color);

// Moves every sprite drawn at random, by from pixels at the start down to
// to pixels at the end, over duration frames. Leaves its last offset set.
// Adds an update element only. A frozen frame must skip it, drawing no
// random numbers (the freeze arrives with the player).
void ScreenEffect_Shake(int32_t duration, int32_t from, int32_t to);

// Moves every sprite drawn at random by up to amplitude pixels, rising over
// rise frames, holding for hold frames and falling over fall frames. Ends
// at once in the first two calcs of a stage. Adds an update element only,
// which a frozen frame must skip as the Shake one's.
void ScreenEffect_ShakeRamp(
    int32_t amplitude, int32_t rise, int32_t hold, int32_t fall);

// Fades the play area out to color over duration frames. Holds still while
// the pause or the continue menu is open.
void ScreenEffect_FadeOut(int32_t duration, uint32_t color);

// Fades the whole screen out to color over duration frames, as
// ScreenEffect_FadeOut.
void ScreenEffect_FadeOutScreen(int32_t duration, uint32_t color);

// Flashes the play area count times, at least once, in color
// (0xAARRGGBB), fading from its alpha to 0 over duration frames each.
void ScreenEffect_Flash(int32_t duration, int32_t count, uint32_t color);

// Darkens the whole screen to half black over 60 frames, below every other
// drawing, and holds it until ScreenEffect_EndLoadingFade. Does nothing
// while the loading fade runs.
void ScreenEffect_StartLoadingFade(void);

// Lightens the loading fade over 8 frames, then ends it.
void ScreenEffect_EndLoadingFade(void);

// Ends the fade-outs, flashes and Shake effects that run, or that start,
// while frames are left. ScreenEffect_CountFrame counts them down.
void ScreenEffect_StopFor(int32_t frames);

// Counts down the frames of ScreenEffect_StopFor, once at the end of each
// calc.
void ScreenEffect_CountFrame(void);
