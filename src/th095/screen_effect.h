#pragma once

#include <stdint.h>

// Runs the screen's flashes and shakes: each an update element at calc
// priority 2, a flash with a draw element at the caller's priority,
// counting frames at the game speed until it ends.

// Flashes the play area count times, at least once, in color
// (0xAARRGGBB), fading from its alpha to 0 over duration frames each.
void ScreenEffect_Flash(
    int16_t priority, int32_t duration, int32_t count, uint32_t color);

// Shakes the play area: its camera moves by up to amplitude pixels on
// each axis, 0, plus or minus, from two random numbers each calc. The
// shake rises over rise frames, holds for hold frames and falls over
// fall frames. It waits while a photo holds the list.
void ScreenEffect_ShakeRamp(
    int32_t amplitude, int32_t rise, int32_t hold, int32_t fall);
