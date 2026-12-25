#pragma once

#include "core/base/types.h"

// Reproduces what the originals got from the x87 FPU at 24-bit precision
// (docs/ARCHITECTURE.md, "Floating point"). Simulation code must call these,
// never the platform's trig or conversions, which differ in the last bit.

// Returns sin(x), cos(x) and tan(x), reproducing fsin, fcos and fptan at
// 24-bit precision.
float X87_Sin(float x);
float X87_Cos(float x);
float X87_Tan(float x);

// Returns atan2(y, x), reproducing fpatan at 24-bit precision.
float X87_Atan2(float y, float x);

// Returns sin(x) and cos(x) together, reproducing fsincos at 24-bit
// precision. The values equal those of X87_Sin and X87_Cos.
void X87_SinCos(float angle, float *sin, float *cos);

// Sets *x = cos(angle) * radius and *y = sin(angle) * radius, reproducing
// fsincos followed by two fmuls at 24-bit precision. Each product is
// rounded once, so the result can differ in the last bit from
// X87_Cos(angle) * radius.
void X87_SinCosScale(float angle, float radius, float *x, float *y);

// Sets *x = cos(angle) * a * b and *y = sin(angle) * a * b, as
// X87_SinCosScale followed by one more fmul.
void X87_SinCosScale2(float angle, float a, float b, float *x, float *y);

// Returns dividend / sin(x), reproducing an fdiv by a CRT sinf result still
// on the x87 stack, with only the quotient rounded to float.
float X87_DivSin(float dividend, float x);

// Returns x rounded to the nearest integer, ties to even, reproducing
// frndint in the default rounding mode.
float X87_Rint(float x);

// Truncates x toward zero and returns it as a 32-bit integer, reproducing
// _ftol. NaN and a value outside the int32_t range return INT32_MIN.
int32_t X87_Ftol(float x);

// Returns the square root of x, correctly rounded as fsqrt rounds it.
float X87_Sqrt(float x);
