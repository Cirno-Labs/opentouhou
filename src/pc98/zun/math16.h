#pragma once

#include "core/base/result.h"
#include "core/base/types.h"

// Reproduces ZUN's fixed-point trig and vector math, as the PC-98 games'
// code used it instead of floating point.

typedef struct {
    int16_t x;
    int16_t y;
} MATH16_VECTOR;

// Return values scaled by 256, for angles of 256 units a turn. A positive
// sine points down the screen.
int16_t Math16_Sin(int32_t angle);
int16_t Math16_Cos(int32_t angle);

// Wraps to the signed low word.
int16_t Math16_Wrap(int32_t value);

// Adds the length times the cosine or sine, rounded down, to the center.
int16_t Math16_PolarX(int16_t center, int16_t length, int32_t angle);
int16_t Math16_PolarY(int16_t center, int16_t length, int32_t angle);

// Returns the amplitude times the sine, divided toward zero.
int16_t Math16_Wave(int16_t amplitude, int32_t angle);

// Return the byte angle of a direction, or zero for the zero vector.
// Math16_AngleAbs16 keeps 16-bit math for INT16_MIN, and fails on overflow
// with out unchanged.
uint8_t Math16_AngleAbs32(int16_t y, int16_t x);
RESULT Math16_AngleAbs16(int16_t y, int16_t x, uint8_t *out);

// Returns Math16_PolarX and Math16_PolarY around zero.
MATH16_VECTOR Math16_ToVector(int16_t length, int32_t angle);

// Aims from one point at another plus offset. The differences wrap to
// words.
MATH16_VECTOR Math16_Aim(
    MATH16_VECTOR from, MATH16_VECTOR to, int16_t length, uint8_t offset);

// Returns the square root rounded to the nearest integer, or zero below 0
// and above 0x3fff8000.
int16_t Math16_Sqrt(int32_t value);
int16_t Math16_Hypot(int16_t x, int16_t y);

// Converts between pixels and Q12.4, rounding down toward pixels.
int16_t Math16_FromPixel(int16_t pixel);
int16_t Math16_ToPixel(int16_t subpixel);
