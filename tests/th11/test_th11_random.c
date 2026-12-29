#include "tests/test.h"
#include "th11/random.h"

#include "core/base/utils.h"

#include <limits.h>
#include <string.h>

typedef struct {
    uint16_t seed;
    uint16_t values[3];
} U16_CASE;

static const U16_CASE m_U16Cases[] = {
    { 0x0000, { 0xc374, 0xbfc7, 0x1293 } },
    { 0x0001, { 0xc378, 0xbfd7, 0x1253 } },
    { 0x1234, { 0x7ac4, 0x1e86, 0x8d8c } },
    { 0xffff, { 0x11f0, 0x89b4, 0xe8c6 } },
};

typedef struct {
    uint16_t seed;
    uint32_t value;
    uint16_t final_seed;
    uint32_t unit_bits;
    uint32_t signed_bits;
} U32_CASE;

static const U32_CASE m_U32Cases[] = {
    { 0x0000, 0x30ddeff1, 0xbfc7, 0x3e4377c0, 0xbf1e4420 },
    { 0x0001, 0x30deeff5, 0xbfd7, 0x3e437bc0, 0xbf1e4220 },
    { 0x1234, 0x1eb187a1, 0x1e86, 0x3df58c3d, 0xbf429cf1 },
    { 0xffff, 0x047c226d, 0x89b4, 0x3c8f844e, 0xbf7707bb },
};

static uint32_t M_Bits(const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

TEST(u16_returns_the_rotated_seed_and_counts_each_draw)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_U16Cases); i++) {
        RANDOM_STATE state;
        RandomState_Seed(&state, m_U16Cases[i].seed);
        for (int32_t j = 0; j < 3; j++) {
            CHECK_EQ_INT(RandomState_U16(&state), m_U16Cases[i].values[j]);
            CHECK_EQ_INT(state.seed, m_U16Cases[i].values[j]);
            CHECK_EQ_INT(state.generated, j + 1);
        }
    }
}

TEST(u32_returns_the_intermediates_before_rotation)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_U32Cases); i++) {
        Random_Seed(m_U32Cases[i].seed);
        CHECK_EQ_INT(Random_U32(), m_U32Cases[i].value);
        CHECK_EQ_INT(g_Random->seed, m_U32Cases[i].final_seed);
        CHECK_EQ_INT(g_Random->generated, 2);
    }
    Random_Seed(0x1234);
    CHECK_EQ_INT(Random_U16(), 0x7ac4);
    CHECK_EQ_INT(Random_U16(), 0x1e86);
    CHECK_EQ_INT(g_Random->seed, 0x1e86);
    CHECK_EQ_INT(g_Random->generated, 2);
}

TEST(float_values_keep_the_unsigned_conversion_rounding)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_U32Cases); i++) {
        Random_Seed(m_U32Cases[i].seed);
        CHECK_EQ_INT(M_Bits(Random_F32()), m_U32Cases[i].unit_bits);
        CHECK_EQ_INT(g_Random->generated, 2);
        Random_Seed(m_U32Cases[i].seed);
        CHECK_EQ_INT(M_Bits(Random_F32Signed()), m_U32Cases[i].signed_bits);
        CHECK_EQ_INT(g_Random->generated, 2);
    }
}

TEST(range_functions_scale_one_unit_draw)
{
    Random_Seed(0x1234);
    const float unit = Random_F32();
    Random_Seed(0x1234);
    CHECK(Random_F32InRange(7.0f) == 7.0f * unit);
    Random_Seed(0x1234);
    const float signed_unit = Random_F32Signed();
    Random_Seed(0x1234);
    CHECK(Random_F32SignedInRange(7.0f) == 7.0f * signed_unit);
    CHECK_EQ_INT(g_Random->generated, 2);
}

TEST(reseeding_and_resetting_the_count_are_separate_operations)
{
    Random_Seed(0x1234);
    Random_U16();
    Random_RestoreSeed(0xabcd);
    CHECK_EQ_INT(g_Random->seed, 0xabcd);
    CHECK_EQ_INT(g_Random->generated, 1);
    Random_ResetGenerated();
    CHECK_EQ_INT(g_Random->seed, 0xabcd);
    CHECK_EQ_INT(g_Random->generated, 0);
    Random_Seed(0xffff);
    CHECK_EQ_INT(g_Random->seed, 0xffff);
    CHECK_EQ_INT(g_Random->generated, 0);
}

TEST(effect_seeding_does_not_change_gameplay_state)
{
    Random_Seed(0x1234);
    Random_U32();
    Random_SeedEffects(0xabcd);
    CHECK_EQ_INT(g_EffectRandom->seed, 0xabcd);
    CHECK_EQ_INT(g_EffectRandom->generated, 0);
    CHECK_EQ_INT(g_Random->seed, 0x1e86);
    CHECK_EQ_INT(g_Random->generated, 2);
}

TEST(draw_counts_wrap_as_unsigned_values)
{
    RANDOM_STATE state = { .seed = 0, .generated = UINT32_MAX };
    CHECK_EQ_INT(RandomState_U16(&state), 0xc374);
    CHECK_EQ_INT(state.generated, 0);
    state.generated = UINT32_MAX;
    CHECK_EQ_INT(RandomState_U32(&state), 0xeff1c4a4);
    CHECK_EQ_INT(state.generated, 1);
}
