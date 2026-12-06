#pragma once

#include "core/base/types.h"

// Packs and names colors the way the games store them: one 32-bit
// 0xAARRGGBB value.

#define COLOR_ARGB(a, r, g, b)                                                 \
    (COLOR_BYTE(a, 3) | COLOR_BYTE(r, 2) | COLOR_BYTE(g, 1) | COLOR_BYTE(b, 0))

// Shifts a value into byte index of a color, counted from the lowest.
#define COLOR_BYTE(value, index) ((uint32_t)(value) << (index) * 8)

#define COLOR_WHITE COLOR_ARGB(0xff, 0xff, 0xff, 0xff)
