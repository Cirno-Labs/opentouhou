#include "stg/angle.h"

#include "core/math/common.h"
#include "core/math/x87.h"

// The turns after which the loops of Angle_AddNormalize, and of
// Angle_AddNormalizeWide, stop: the original's test is turns++ > limit.
#define M_TURN_LIMIT 16
#define M_WIDE_TURN_LIMIT 32

static float M_AddNormalize(float a, const float b, const int32_t limit)
{
    int32_t turns = 0;
    a += b;
    while (a > MATH_PI) {
        a -= MATH_TWO_PI;
        if (turns++ > limit) {
            break;
        }
    }
    while (a < -MATH_PI) {
        a += MATH_TWO_PI;
        if (turns++ > limit) {
            break;
        }
    }
    return a;
}

float Angle_AddNormalize(const float a, const float b)
{
    return M_AddNormalize(a, b, M_TURN_LIMIT);
}

float Angle_AddNormalizeWide(const float a, const float b)
{
    return M_AddNormalize(a, b, M_WIDE_TURN_LIMIT);
}

void Angle_Rotate2D(VEC3 *const out, const VEC3 *const in, const float angle)
{
    const float s = X87_Sin(angle);
    const float c = X87_Cos(angle);
    out->x = c * in->x + s * in->y;
    out->y = c * in->y - s * in->x;
}
