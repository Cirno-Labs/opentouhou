#pragma once

// Scalar helpers that give the same bits on every compiler and FPU mode,
// safe inside and outside the simulation.

// num/den of pi as the float nearest the exact value, as the originals
// write it.
#define MATH_PI_RATIO(num, den)                                                \
    ((float)((num) * 3.14159265358979323846 / (den)))
#define MATH_PI MATH_PI_RATIO(1, 1)
#define MATH_TWO_PI MATH_PI_RATIO(2, 1)
#define MATH_HALF_PI MATH_PI_RATIO(1, 2)
#define MATH_QUARTER_PI MATH_PI_RATIO(1, 4)

// Returns the absolute value of x by clearing the sign bit. NaN keeps its
// payload.
float Math_Abs(float x);

// Return the smaller and the larger of a and b. With a NaN, both return b.
float Math_Min(float a, float b);
float Math_Max(float a, float b);

// Clamps x to [min, max]. The result is unspecified if min > max.
float Math_Clamp(float x, float min, float max);

// Interpolates linearly between a and b as a + (b - a) * t, the formula and
// operand order of D3DX8 and the originals.
float Math_Lerp(float a, float b, float t);

// Returns the remainder of x / y with the sign of x, as C's fmod and the
// x87's fprem compute it.
float Math_Fmod(float x, float y);

// Returns the double-precision remainder with the sign of x.
double Math_FmodDouble(double x, double y);

// Returns the greatest integer at most x, preserving signed zero.
double Math_FloorDouble(double x);

// Returns the inverse cosine of x in radians, with one float rounding.
// Returns NaN for NaN or a value outside [-1, 1].
float Math_Acos(float x);
