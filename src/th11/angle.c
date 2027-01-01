#include "th11/angle.h"

#include "core/math/common.h"
#include "stg/angle.h"

float Angle_Normalize(const float value)
{
    return value == 0.0f ? value : Angle_AddNormalizeWide(value, 0.0f);
}

float Angle_WrappedDifference(const float target, const float current)
{
    if (target - current > MATH_PI) {
        return target - (current + MATH_TWO_PI);
    }
    if (current - target > MATH_PI) {
        return target - (current - MATH_TWO_PI);
    }
    return target - current;
}
