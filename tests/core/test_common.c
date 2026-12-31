#include "tests/test.h"

#include "core/base/utils.h"
#include "core/math/common.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    uint32_t input_bits;
    uint32_t expected_bits;
} ACOS_CASE;

static const ACOS_CASE m_AcosCases[] = {
    { 0x00000000, 0x3fc90fdb }, { 0x80000000, 0x3fc90fdb },
    { 0x3f000000, 0x3f860a92 }, { 0xbf000000, 0x40060a92 },
    { 0x3f800000, 0x00000000 }, { 0xbf800000, 0x40490fdb },
    { 0x3f7fffff, 0x39b504f3 }, { 0xbf7fffff, 0x40490a32 },
    { 0x3eaaaaab, 0x3f9d9014 }, { 0xbeaaaaab, 0x3ff48fa1 },
    { 0x3d09ed37, 0x3fc4c03c }, { 0x3f3793e7, 0x3f456af1 },
    { 0x3e20836f, 0x3fb4ea27 }, { 0x3f602839, 0x3f010c21 },
    { 0x3f5cc0d1, 0x3f07ed8a }, { 0xbec77d14, 0x3ffc4a73 },
    { 0xbd140a1a, 0x3fcdb06d }, { 0x3f2641bf, 0x3f5d2bac },
};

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

TEST(acos_rounds_once_after_double_precision_intermediates)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_AcosCases); i++) {
        float input;
        memcpy(&input, &m_AcosCases[i].input_bits, sizeof(input));
        CHECK_EQ_INT(M_Bits(Math_Acos(input)), m_AcosCases[i].expected_bits);
    }
}

TEST(acos_reports_nan_outside_its_domain)
{
    CHECK(isnan(Math_Acos(NAN)));
    CHECK(isnan(Math_Acos(INFINITY)));
    CHECK(isnan(Math_Acos(-INFINITY)));
    CHECK(isnan(Math_Acos(1.00000011920928955078125f)));
    CHECK(isnan(Math_Acos(-1.00000011920928955078125f)));
}

TEST(double_remainder_retains_bits_beyond_float_precision)
{
    CHECK(Math_FmodDouble(0x1.0000000000001p0, 1.0) == 0x1p-52);
    CHECK(Math_FmodDouble(-0x1.0000000000001p0, 1.0) == -0x1p-52);
    CHECK(Math_FmodDouble(0x1.0000000000001p0, -1.0) == 0x1p-52);
    CHECK(Math_FmodDouble(0x1p-1074, 1.0) == 0x1p-1074);
}

TEST(double_remainder_preserves_signed_zero_and_handles_nonfinite_inputs)
{
    CHECK(signbit(Math_FmodDouble(-4.0, 2.0)) != 0);
    CHECK(signbit(Math_FmodDouble(4.0, 2.0)) == 0);
    CHECK(Math_FmodDouble(5.5, INFINITY) == 5.5);
    CHECK(isnan(Math_FmodDouble(INFINITY, 2.0)));
    CHECK(isnan(Math_FmodDouble(2.0, 0.0)));
    CHECK(isnan(Math_FmodDouble(NAN, 2.0)));
    CHECK(isnan(Math_FmodDouble(2.0, NAN)));
}

TEST(double_floor_keeps_values_on_each_side_of_an_integer_distinct)
{
    CHECK(Math_FloorDouble(0x1.fffffffffffffp-1) == 0.0);
    CHECK(Math_FloorDouble(0x1.0000000000001p0) == 1.0);
    CHECK(Math_FloorDouble(-0x1.0000000000001p0) == -2.0);
    CHECK(Math_FloorDouble(-0x1.fffffffffffffp-1) == -1.0);
    CHECK(Math_FloorDouble(0x1.0000000000001p52) == 0x1.0000000000001p52);
    CHECK(Math_FloorDouble(0x1p-1074) == 0.0);
    CHECK(Math_FloorDouble(-0x1p-1074) == -1.0);
}

TEST(double_floor_preserves_signed_zero_and_nonfinite_values)
{
    CHECK(signbit(Math_FloorDouble(-0.0)) != 0);
    CHECK(signbit(Math_FloorDouble(0.0)) == 0);
    CHECK(Math_FloorDouble(INFINITY) == INFINITY);
    CHECK(Math_FloorDouble(-INFINITY) == -INFINITY);
    CHECK(isnan(Math_FloorDouble(NAN)));
}
