#include "tests/test.h"
#include "th05/performance.h"

#include "core/base/utils.h"

static const uint8_t m_Initial[] = { 32, 32, 44, 48, 32 };
static const uint8_t m_Minimum[] = { 16, 24, 44, 48, 32 };
static const uint8_t m_Maximum[] = { 32, 40, 54, 58, 36 };
static const uint8_t m_AfterMiss[] = { 28, 34, 44, 48, 32 };

TEST(rank_profiles_retain_their_minimum_and_maximum_through_adjustments)
{
    for (uint8_t rank = 0; rank < ARRAY_SIZE(m_Initial); rank++) {
        Performance_Begin(rank);
        CHECK_EQ_INT(Performance_GetValue(), m_Initial[rank]);
        for (unsigned i = 0; i < 32; i++) {
            Performance_Raise(1);
        }
        CHECK_EQ_INT(Performance_GetValue(), m_Maximum[rank]);
        for (unsigned i = 0; i < 64; i++) {
            Performance_Lower(1);
        }
        CHECK_EQ_INT(Performance_GetValue(), m_Minimum[rank]);
        Performance_End();
    }
}

TEST(adjustments_wrap_before_their_different_unsigned_and_signed_bounds)
{
    Performance_Begin(1);
    Performance_Raise(-33);
    CHECK_EQ_INT(Performance_GetValue(), 40);
    Performance_Raise(-41);
    CHECK_EQ_INT(Performance_GetValue(), 40);
    Performance_Lower(-1);
    CHECK_EQ_INT(Performance_GetValue(), 41);
    Performance_Lower(-128);
    CHECK_EQ_INT(Performance_GetValue(), 24);
    Performance_Raise(-24);
    CHECK_EQ_INT(Performance_GetValue(), 0);
    Performance_Lower(1);
    CHECK_EQ_INT(Performance_GetValue(), 24);
    Performance_End();
}

TEST(raising_by_a_small_negative_amount_can_drop_below_the_minimum)
{
    Performance_Begin(1);
    Performance_Raise(-17);
    CHECK_EQ_INT(Performance_GetValue(), 15);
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
    Performance_Begin(0);
    Performance_RecordMiss();
    CHECK_EQ_INT(Performance_GetValue(), 28);
    Performance_End();
}

TEST(speed_tuning_scales_by_performance_wraps_and_clamps)
{
    Performance_Begin(0);
    CHECK_EQ_INT(Performance_TuneSpeed(100), 100);
    CHECK_EQ_INT(Performance_TuneSpeed(255), 128);
    CHECK_EQ_INT(Performance_TuneSpeed(4), 8);
    Performance_End();
    Performance_Begin(3);
    CHECK_EQ_INT(Performance_TuneSpeed(60), 75);
    Performance_Raise(10);
    CHECK_EQ_INT(Performance_TuneSpeed(254), 101);
    Performance_End();
}
