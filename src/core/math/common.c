#include "core/math/common.h"

#include "core/math/libm/trig.h"

#include <math.h>

float Math_Abs(const float x)
{
    return fabsf(x);
}

float Math_Min(const float a, const float b)
{
    return a <= b ? a : b;
}

float Math_Max(const float a, const float b)
{
    return a >= b ? a : b;
}

float Math_Clamp(const float x, const float min, const float max)
{
    return Math_Max(min, Math_Min(max, x));
}

float Math_Lerp(const float a, const float b, const float t)
{
    return a + (b - a) * t;
}

float Math_Fmod(const float x, const float y)
{
    return fmodf(x, y);
}

double Math_FmodDouble(const double x, const double y)
{
    return fmod(x, y);
}

double Math_FloorDouble(const double x)
{
    return floor(x);
}

float Math_Acos(const float x)
{
    if (!(x >= -1.0f && x <= 1.0f)) {
        return NAN;
    }
    const double value = (double)x;
    return (float)otm_Atan2(sqrt(1.0 - value * value), value);
}
