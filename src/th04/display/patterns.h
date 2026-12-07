#pragma once

#include "core/base/types.h"

typedef enum {
    PATTERN_PICTURE,
    PATTERN_TEXT_BOX,
    PATTERN_FONT,
} PATTERN_MASK;

// Returns eight rows of a compiled 8-pixel digit, multiplier or spark.
const uint8_t *Patterns_GetPointDigit(uint8_t glyph);
const uint8_t *Patterns_GetSpark(uint8_t cel);

// Returns eight top rows or four bottom rows of the compiled pellet.
const uint8_t *Patterns_GetPelletRows(bool bottom);

// Returns a repeating dissolve WORD. Bits 7..0 cover the left byte.
uint16_t Patterns_GetMask(PATTERN_MASK kind, uint8_t cel, uint8_t row);
