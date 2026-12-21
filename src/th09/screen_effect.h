#pragma once

#include "th09/side.h"

#include <stdint.h>

// Runs full-screen fades, the camera shakes of each side and the fades of
// the loading screen, each in its own chain elements.

// Fades the whole screen in from color over duration frames. As every
// effect but the shake, adds an update element (priority 3) and a draw
// element (priority 0x23), removed when it ends, and counts frames at the
// game speed.
void ScreenEffect_FadeIn(int32_t duration, uint32_t color);

// Moves the sprites of side's view at random, by from pixels at the start
// down to to pixels at the end, over duration frames, through
// Playfield_SetShake. Leaves its last offset set. Adds an update element
// only.
void ScreenEffect_Shake(
    SIDE_ID side, int32_t duration, int32_t from, int32_t to);

// Fades the whole screen out to color over duration frames.
void ScreenEffect_FadeOutScreen(int32_t duration, uint32_t color);

// Starts the 300-frame white fade of the final dialogue and remembers it.
// The ending and the title finish the last fade started this way.
void ScreenEffect_StartDialogueFade(void);

// Finishes the remembered dialogue fade, as the ending and title do:
// lightens it from half white over 8 frames, with the loading fade's wrap.
void ScreenEffect_EndDialogueFade(void);

// Darkens the whole screen, or both play areas, to black over 60 frames,
// below every other drawing, and holds it until
// ScreenEffect_EndLoadingFade. Does nothing while a loading fade runs.
void ScreenEffect_StartLoadingFade(bool play_areas);

// Lightens the loading fade from half black over 8 frames, then ends it.
// The alpha drops below 0 after 4 frames and wraps, as in the original, so
// that the fade darkens again for its last 4 frames.
void ScreenEffect_EndLoadingFade(void);

// Ends the fade-outs and shakes that run, or that start, while frames are
// left. ScreenEffect_CountFrame counts them down.
void ScreenEffect_StopFor(int32_t frames);

// Counts down the frames of ScreenEffect_StopFor, once each calc.
void ScreenEffect_CountFrame(void);
