#include "th11/angle.h"

#include "stg/angle.h"

float Angle_Normalize(const float value)
{
    return value == 0.0f ? value : Angle_AddNormalizeWide(value, 0.0f);
}
