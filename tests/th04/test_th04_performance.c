#include "tests/test.h"
#include "th04/performance.h"

#include "core/base/utils.h"

static const uint8_t m_Initial[] = { 16, 16, 20, 22, 16 };
static const uint8_t m_Minimum[] = { 4, 11, 20, 22, 16 };
static const uint8_t m_Maximum[] = { 16, 24, 32, 34, 20 };
static const uint8_t m_AfterMiss[] = { 12, 17, 20, 22, 16 };

TEST(rank_profiles_retain_their_minimum_and_maximum_through_adjustments)
{
    for (uint8_t rank = 0; rank < ARRAY_SIZE(m_Initial); rank++) {
        Performance_Begin(rank);
        CHECK_EQ_INT(Performance_GetValue(), m_Initial[rank]);
        for (unsigned i = 0; i < 32; i++) {
            Performance_Raise(1);
        }
        CHECK_EQ_INT(Performance_GetValue(), m_Maximum[rank]);
        for (unsigned i = 0; i < 32; i++) {
            Performance_Lower(1);
        }
        CHECK_EQ_INT(Performance_GetValue(), m_Minimum[rank]);
        Performance_End();
    }
}

TEST(adjustments_wrap_before_their_different_unsigned_and_signed_bounds)
{
    Performance_Begin(1);
    Performance_Raise(-17);
    CHECK_EQ_INT(Performance_GetValue(), 24);
    Performance_Raise(-25);
    CHECK_EQ_INT(Performance_GetValue(), 24);
    Performance_Lower(-1);
    CHECK_EQ_INT(Performance_GetValue(), 25);
    Performance_Lower(-128);
    CHECK_EQ_INT(Performance_GetValue(), 11);
    Performance_Raise(-11);
    CHECK_EQ_INT(Performance_GetValue(), 0);
    Performance_Lower(1);
    CHECK_EQ_INT(Performance_GetValue(), 11);
    Performance_End();
}

TEST(misses_cap_before_lowering_and_respect_the_selected_rank_minimum)
{
    for (uint8_t rank = 0; rank < ARRAY_SIZE(m_AfterMiss); rank++) {
        Performance_Begin(rank);
        Performance_Raise(32);
        Performance_RecordMiss();
        CHECK_EQ_INT(Performance_GetValue(), m_AfterMiss[rank]);
        Performance_End();
        Performance_End();
    }
    Performance_Begin(1);
    CHECK_EQ_INT(Performance_GetValue(), 16);
    Performance_End();
}
