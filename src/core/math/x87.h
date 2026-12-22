#pragma once

#include "core/base/types.h"

// Reproduces what the originals got from the x87 FPU at 24-bit precision
// (docs/ARCHITECTURE.md, "Floating point"). Simulation code must call these,
// never the platform's trig or conversions, which differ in the last bit.

// Returns sin(x), cos(x) and tan(x), reproducing fsin, fcos and fptan at
// 24-bit precision. The trig functions compute in double from the vendored
// libm and round to float once, as the x87 rounds only in the fstp;
// tests/test_x87.c checks them against the real instructions on x86.
float X87_Sin(float x);
float X87_Cos(float x);
float X87_Tan(float x);

// Returns atan2(y, x), reproducing fpatan at 24-bit precision.
float X87_Atan2(float y, float x);

// Returns sin(x) and cos(x) together, reproducing fsincos at 24-bit
// precision. fsincos computes both from one argument reduction, but (since
// it does not round until the two fstp that store its results) gives the
// same two values X87_Sin and X87_Cos give separately.
void X87_SinCos(float angle, float *sin, float *cos);

// Sets *x = cos(angle) * radius and *y = sin(angle) * radius, reproducing
// fsincos followed by two fmuls at 24-bit precision. fsincos leaves its
// results at extended precision, so each product is rounded to float only
// once, after the multiply: *x and *y are not simply X87_Cos(angle) *
// radius and X87_Sin(angle) * radius, which round the trig result to
// float first and then round the product again (double rounding can give
// a different last bit).
void X87_SinCosScale(float angle, float radius, float *x, float *y);

// Sets *x = cos(angle) * a * b and *y = sin(angle) * a * b, as
// X87_SinCosScale followed by one more fmul. At 24-bit precision each fmul
// rounds its product, so the result is X87_SinCosScale's times b, rounded
// again.
void X87_SinCosScale2(float angle, float a, float b, float *x, float *y);

// Returns dividend / sin(x), reproducing an fdiv by a CRT sinf result still
// on the x87 stack: the sine stays at extended precision and only the
// quotient is rounded to float.
float X87_DivSin(float dividend, float x);

// Returns x rounded to the nearest integer, reproducing frndint in the
// default round-to-nearest-even mode. Ties round to the even integer:
// X87_Rint(0.5) is 0, X87_Rint(1.5) is 2, X87_Rint(2.5) is 2.
float X87_Rint(float x);

// Truncates x toward zero and returns it as a 32-bit integer, reproducing
// _ftol (fistp after setting the rounding mode to truncate). NaN and a
// value outside [INT32_MIN, INT32_MAX] return INT32_MIN, the x87 "integer
// indefinite", instead of invoking C's undefined behavior for an
// out-of-range conversion.
int32_t X87_Ftol(float x);

// Returns the square root of x. The x87's fsqrt and SSE2's sqrtf are both
// correctly rounded (IEEE 754 requires it for all basic operations
// including sqrt), so this needs no double-rounding or vendored-libm
// treatment; it exists here so simulation code has one place to get every
// x87 primitive from.
float X87_Sqrt(float x);
