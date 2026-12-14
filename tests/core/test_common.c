#include "tests/test.h"

#include "core/base/utils.h"
#include "core/math/common.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

TEST(abs_clears_the_sign)
{
    CHECK(Math_Abs(-3.5f) == 3.5f);
    CHECK(Math_Abs(3.5f) == 3.5f);
    CHECK(signbit(Math_Abs(-0.0f)) == 0);
}

TEST(min_and_max_pick_by_comparison)
{
    CHECK(Math_Min(2.0f, 5.0f) == 2.0f);
    CHECK(Math_Min(5.0f, 2.0f) == 2.0f);
    CHECK(Math_Max(2.0f, 5.0f) == 5.0f);
    CHECK(Math_Max(5.0f, 2.0f) == 5.0f);
}

TEST(min_and_max_pass_through_a_nan_second_argument)
{
    const float nan = nanf("");
    CHECK(isnan(Math_Min(3.0f, nan)));
    CHECK(isnan(Math_Max(3.0f, nan)));
    CHECK(Math_Min(nan, 3.0f) == 3.0f);
    CHECK(Math_Max(nan, 3.0f) == 3.0f);
}

TEST(clamp_keeps_values_inside_the_range)
{
    CHECK(Math_Clamp(5.0f, 0.0f, 10.0f) == 5.0f);
    CHECK(Math_Clamp(-5.0f, 0.0f, 10.0f) == 0.0f);
    CHECK(Math_Clamp(15.0f, 0.0f, 10.0f) == 10.0f);
}

TEST(lerp_reaches_both_ends_exactly)
{
    CHECK(Math_Lerp(2.0f, 8.0f, 0.0f) == 2.0f);
    CHECK(Math_Lerp(2.0f, 8.0f, 1.0f) == 8.0f);
    CHECK(Math_Lerp(0.0f, 10.0f, 0.5f) == 5.0f);
}

TEST(fmod_keeps_the_sign_of_x)
{
    CHECK(Math_Fmod(5.5f, 2.0f) == 1.5f);
    CHECK(Math_Fmod(-5.5f, 2.0f) == -1.5f);
    CHECK(Math_Fmod(5.5f, -2.0f) == 1.5f);
}

static uint32_t M_Bits(const float x)
{
    uint32_t bits = 0;
    memcpy(&bits, &x, sizeof(bits));
    return bits;
}

// Pins each ratio the games use to the float literal it replaced.
TEST(pi_ratios_hold_the_floats_the_games_wrote)
{
    const struct {
        float ratio;
        float literal;
    } pins[] = {
        { MATH_PI_RATIO(1, 1), 3.1415927f }, // raw pi: the old literal
        { MATH_PI_RATIO(2, 1), 6.2831855f }, // raw pi: the old literal
        { MATH_PI_RATIO(1, 2), 1.5707964f }, // raw pi: the old literal
        { MATH_PI_RATIO(1, 4), 0.7853982f }, // raw pi: the old literal
        { MATH_PI_RATIO(1, 16), 0.19634955f }, // raw pi: the old literal
        { MATH_PI_RATIO(1, 12), 0.2617994f }, // raw pi: the old literal
        { MATH_PI_RATIO(1, 8), 0.3926991f }, // raw pi: the old literal
        { MATH_PI_RATIO(1, 6), 0.5235988f }, // raw pi: the old literal
        { MATH_PI_RATIO(1, 3), 1.0471976f }, // raw pi: the old literal
        { MATH_PI_RATIO(3, 8), 1.1780972f }, // raw pi: the old literal
        { MATH_PI_RATIO(5, 12), 1.3089969f }, // raw pi: the old literal
        { MATH_PI_RATIO(2, 3), 2.0943952f }, // raw pi: the old literal
        { MATH_PI_RATIO(3, 4), 2.3561945f }, // raw pi: the old literal
        { MATH_PI_RATIO(5, 6), 2.6179938f }, // raw pi: the old literal
        { MATH_PI_RATIO(4, 3), 4.1887903f }, // raw pi: the old literal
        { MATH_PI_RATIO(3, 2), 4.712389f }, // raw pi: the old literal
        { MATH_PI_RATIO(5, 3), 5.2359877f }, // raw pi: the old literal
    };
    for (size_t i = 0; i < ARRAY_SIZE(pins); i++) {
        CHECK(M_Bits(pins[i].ratio) == M_Bits(pins[i].literal));
    }
}
