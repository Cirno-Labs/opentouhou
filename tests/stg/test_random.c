#include "tests/test.h"

#include "core/base/utils.h"
#include "stg/random.h"

#include <stdint.h>
#include <string.h>

typedef struct {
    uint16_t seed;
    uint16_t u16s[3];
} U16_CASE;

TEST(u16_matches_the_reference_sequence)
{
    static const U16_CASE cases[] = {
        { 0x0000, { 0xc374, 0xbfc7, 0x1293 } },
        { 0x0001, { 0xc378, 0xbfd7, 0x1253 } },
        { 0x1234, { 0x7ac4, 0x1e86, 0x8d8c } },
        { 0xffff, { 0x11f0, 0x89b4, 0xe8c6 } },
    };
    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        Random_Seed(cases[i].seed);
        for (int j = 0; j < 3; j++) {
            CHECK_EQ_INT(Random_U16(), cases[i].u16s[j]);
            CHECK_EQ_INT(g_Random->generated, j + 1);
        }
    }
}

TEST(u32_takes_the_high_half_first)
{
    Random_Seed(0x1234);
    CHECK_EQ_INT(Random_U32(), 0x7ac41e86u);
    CHECK_EQ_INT(g_Random->generated, 2);
}

typedef struct {
    uint16_t seed;
    uint32_t bits;
} F32_CASE;

TEST(f32_divides_the_rounded_u32_by_2_32)
{
    static const F32_CASE cases[] = {
        { 0x0000, 0x3f4374c0 },
        { 0x0001, 0x3f4378c0 },
        { 0x1234, 0x3ef5883d },
    };
    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        Random_Seed(cases[i].seed);
        const float f = Random_F32();
        uint32_t bits;
        memcpy(&bits, &f, sizeof(bits));
        CHECK_EQ_INT(bits, cases[i].bits);
    }
}

TEST(f32_in_range_scales_f32)
{
    Random_Seed(0x1234);
    const float expected = Random_F32() * 7.0f;
    Random_Seed(0x1234);
    CHECK(Random_F32InRange(7.0f) == expected);
}

TEST(f32_signed_stretches_f32_over_minus_one_to_one)
{
    static const uint16_t seeds[] = { 0x0000, 0x0001, 0x1234, 0xffff };
    for (size_t i = 0; i < ARRAY_SIZE(seeds); i++) {
        Random_Seed(seeds[i]);
        const float expected = Random_F32() * 2.0f - 1.0f;
        Random_Seed(seeds[i]);
        CHECK(Random_F32Signed() == expected);
    }
}

TEST(f32_signed_in_range_scales_f32_signed)
{
    Random_Seed(0x1234);
    const float expected = Random_F32Signed() * 7.0f;
    Random_Seed(0x1234);
    CHECK(Random_F32SignedInRange(7.0f) == expected);
}

TEST(u16_in_range_is_modulo)
{
    Random_Seed(0x1234);
    CHECK_EQ_INT(Random_U16InRange(7), 5);
    CHECK_EQ_INT(g_Random->generated, 1);
}

TEST(u16_in_range_zero_does_not_advance)
{
    Random_Seed(0x1234);
    CHECK_EQ_INT(Random_U16InRange(0), 0);
    CHECK_EQ_INT(g_Random->generated, 0);
}

TEST(u32_in_range_is_modulo)
{
    Random_Seed(5);
    CHECK_EQ_INT(Random_U32InRange(100), 75);
    CHECK_EQ_INT(g_Random->generated, 2);
}

TEST(u32_in_range_zero_does_not_advance)
{
    Random_Seed(5);
    CHECK_EQ_INT(Random_U32InRange(0), 0);
    CHECK_EQ_INT(g_Random->generated, 0);
}

TEST(reset_generated_keeps_the_seed)
{
    Random_Seed(0x1234);
    Random_U16();
    Random_ResetGenerated();
    CHECK_EQ_INT(g_Random->seed, 0x7ac4);
    CHECK_EQ_INT(g_Random->generated, 0);
}

TEST(restore_seed_keeps_the_count)
{
    Random_Seed(0x1234);
    Random_U16();
    Random_RestoreSeed(0x1234);
    CHECK_EQ_INT(g_Random->seed, 0x1234);
    CHECK_EQ_INT(g_Random->generated, 1);
}
