#include "tests/test.h"
#include "th11/angle.h"

#include "core/math/common.h"

#include <stdint.h>
#include <string.h>

static uint32_t M_GetBits(const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

TEST(normalize_preserves_both_zero_signs)
{
    CHECK_EQ_INT(M_GetBits(Angle_Normalize(0.0f)), 0);
    CHECK_EQ_INT(M_GetBits(Angle_Normalize(-0.0f)), 0x80000000u);
}

TEST(normalize_uses_float_rounded_pi_and_two_pi)
{
    CHECK_EQ_INT(M_GetBits(Angle_Normalize(MATH_PI)), M_GetBits(MATH_PI));
    CHECK_EQ_INT(M_GetBits(Angle_Normalize(-MATH_PI)), M_GetBits(-MATH_PI));
    CHECK_EQ_INT(M_GetBits(Angle_Normalize(MATH_TWO_PI)), 0);
    CHECK_EQ_INT(M_GetBits(Angle_Normalize(-MATH_TWO_PI)), 0);
    const uint32_t above_bits = M_GetBits(MATH_PI) + 1;
    float above;
    memcpy(&above, &above_bits, sizeof(above));
    CHECK_EQ_INT(
        M_GetBits(Angle_Normalize(above)), M_GetBits(above - MATH_TWO_PI));
    CHECK_EQ_INT(
        M_GetBits(Angle_Normalize(-above)), M_GetBits(-above + MATH_TWO_PI));
}

TEST(wrapped_difference_rounds_each_step_to_float)
{
    // In double each wrap would round once, to 0x1.7fdca8p+1 in size.
    const float difference =
        Angle_WrappedDifference(0x1.8e4024p+0f, -0x1.ba8566p+0f);
    CHECK_EQ_INT(M_GetBits(difference), M_GetBits(-0x1.7fdca6p+1f));
    CHECK_EQ_INT(
        M_GetBits(Angle_WrappedDifference(-0x1.ba8566p+0f, 0x1.8e4024p+0f)),
        M_GetBits(0x1.7fdca4p+1f));
}

TEST(normalize_keeps_ordinary_angles_and_corrects_turns)
{
    CHECK(Angle_Normalize(1.0f) == 1.0f);
    CHECK(Angle_Normalize(-2.0f) == -2.0f);
    CHECK(Angle_Normalize(4.0f) == 4.0f - MATH_TWO_PI);
    CHECK(Angle_Normalize(-4.0f) == -4.0f + MATH_TWO_PI);
    float expected = -177.0f;
    for (int32_t i = 0; i < 28; i++) {
        expected += MATH_TWO_PI;
    }
    CHECK(Angle_Normalize(-177.0f) == expected);
    CHECK(expected >= -MATH_PI && expected <= MATH_PI);
}

TEST(normalize_stops_after_thirty_four_corrections)
{
    float positive = 300.0f;
    float negative = -300.0f;
    for (int32_t i = 0; i < 34; i++) {
        positive -= MATH_TWO_PI;
        negative += MATH_TWO_PI;
    }
    CHECK(Angle_Normalize(300.0f) == positive);
    CHECK(Angle_Normalize(-300.0f) == negative);
    CHECK(positive > MATH_PI);
    CHECK(negative < -MATH_PI);
}
