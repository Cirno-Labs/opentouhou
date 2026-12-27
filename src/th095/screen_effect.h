#pragma once

#include <stdint.h>

// Runs the screen's flashes: each an update element at calc priority 2 and
// a draw element at the caller's priority, counting frames at the game
// speed until it ends.

// Flashes the play area count times, at least once, in color
// (0xAARRGGBB), fading from its alpha to 0 over duration frames each.
void ScreenEffect_Flash(
    int16_t priority, int32_t duration, int32_t count, uint32_t color);
