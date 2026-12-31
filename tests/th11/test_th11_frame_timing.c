#include "tests/test.h"
#include "th11/frame_timing.h"

#include <math.h>
#include <stdint.h>

static uint32_t m_Flags;
static uint32_t m_ClearCalls;
static double m_ElapsedAtClear;
static double m_LimitAtClear;
static uint32_t m_FramesAtClear;

static void M_ClearFlags(const uint32_t mask)
{
    CHECK_EQ_INT(mask, 0x80);
    m_ClearCalls++;
    m_ElapsedAtClear = g_FrameTiming->elapsed;
    m_LimitAtClear = g_FrameTiming->limit;
    m_FramesAtClear = g_FrameTiming->frames;
    m_Flags &= ~mask;
}

static const FRAME_TIMING_GAME m_Game = {
    .flags = &m_Flags,
    .clear_flags = M_ClearFlags,
};

static void M_Reset(void)
{
    FrameTiming_LatchClock(0, 0);
    FrameTiming_Reset();
    m_Flags = 0;
    m_ClearCalls = 0;
}

TEST(exact_second_settles_before_adding_the_current_frames)
{
    M_Reset();
    FrameTiming_Update(57);
    FrameTiming_LatchClock(999999, 0);
    FrameTiming_Update(3);
    CHECK(g_FrameTiming->fps == 0);
    CHECK_EQ_INT(g_FrameTiming->frames, 60);
    FrameTiming_LatchClock(1000000, 0);
    FrameTiming_Update(2);
    CHECK(g_FrameTiming->fps == 60);
    CHECK(g_FrameTiming->sample_time == 1);
    CHECK_EQ_INT(g_FrameTiming->frames, 2);
    CHECK(g_FrameTiming->elapsed == 0 && g_FrameTiming->limit == 0);
}

TEST(fractional_and_long_windows_keep_the_full_sample_delta)
{
    M_Reset();
    FrameTiming_Update(75);
    FrameTiming_LatchClock(1250000, 0);
    FrameTiming_Update(25);
    CHECK(g_FrameTiming->fps == 60);
    CHECK(g_FrameTiming->sample_time == 1.25);
    FrameTiming_LatchClock(2000000, 0);
    FrameTiming_Update(95);
    CHECK(g_FrameTiming->fps == 60);
    CHECK_EQ_INT(g_FrameTiming->frames, 120);
    FrameTiming_LatchClock(3750000, 0);
    FrameTiming_Update(0);
    CHECK(g_FrameTiming->fps == 48);
    CHECK(g_FrameTiming->sample_time == 3.75);
}

TEST(frame_counts_wrap_without_clamping_or_signed_overflow)
{
    M_Reset();
    FrameTiming_Update(UINT32_MAX);
    FrameTiming_Update(2);
    CHECK_EQ_INT(g_FrameTiming->frames, 1);
    FrameTiming_LatchClock(1000000, 0);
    FrameTiming_Update(UINT32_MAX);
    CHECK(g_FrameTiming->fps == 1);
    CHECK_EQ_INT(g_FrameTiming->frames, UINT32_MAX);
    FrameTiming_LatchClock(2000000, 0);
    FrameTiming_Update(0);
    CHECK(g_FrameTiming->fps == (float)UINT32_MAX);
    CHECK_EQ_INT(g_FrameTiming->fast_windows, 1);
}

TEST(epoch_microseconds_are_subtracted_before_conversion)
{
    M_Reset();
    const uint64_t origin = UINT64_C(1700000000000000000);
    FrameTiming_LatchClock(origin + 1, origin);
    CHECK(g_FrameTiming->clock_seconds == 0.000001);
    FrameTiming_LatchClock(origin + 999999, origin);
    FrameTiming_Update(60);
    CHECK(g_FrameTiming->fps == 0);
    FrameTiming_LatchClock(origin + 1000000, origin);
    FrameTiming_Update(1);
    CHECK(g_FrameTiming->fps == 60);
}

TEST(backwards_samples_clamp_sample_time_and_preserve_pending_frames)
{
    M_Reset();
    FrameTiming_LatchClock(2000000, 0);
    FrameTiming_Update(60);
    FrameTiming_LatchClock(1500000, 0);
    FrameTiming_Update(5);
    CHECK(g_FrameTiming->sample_time == 1.5);
    CHECK(g_FrameTiming->clock_seconds == 1.5);
    CHECK_EQ_INT(g_FrameTiming->frames, 65);
    FrameTiming_LatchClock(2500000, 0);
    FrameTiming_Update(0);
    CHECK(g_FrameTiming->fps == 65);
}

TEST(origin_clamps_independently_and_changes_with_the_host_origin)
{
    M_Reset();
    FrameTiming_LatchClock(9000000, 10000000);
    CHECK(g_FrameTiming->clock_seconds == 0);
    FrameTiming_LatchClock(10000000, 10000000);
    CHECK(g_FrameTiming->clock_seconds == 1);
    FrameTiming_LatchClock(8500000, 10000000);
    CHECK(g_FrameTiming->clock_seconds == 0);
    FrameTiming_LatchClock(9500000, 10000000);
    CHECK(g_FrameTiming->clock_seconds == 1);
    FrameTiming_LatchClock(12500000, 12000000);
    CHECK(g_FrameTiming->clock_seconds == 0.5);
}

TEST(soft_reset_keeps_the_lowered_origin_and_clock_but_clears_the_owner)
{
    M_Reset();
    CHECK(Result_Ignore(FrameTiming_SetGame(&m_Game)));
    FrameTiming_LatchClock(9000000, 10000000);
    FrameTiming_LatchClock(12000000, 10000000);
    FrameTiming_Update(50);
    FrameTiming_Reset();
    CHECK(g_FrameTiming->clock_seconds == 3);
    CHECK(g_FrameTiming->sample_time == 0 && g_FrameTiming->fps == 0);
    CHECK(g_FrameTiming->elapsed == 0 && g_FrameTiming->limit == 0);
    CHECK_EQ_INT(g_FrameTiming->frames, 0);
    CHECK_EQ_INT(g_FrameTiming->fast_windows, 0);
    FrameTiming_LatchClock(13000000, 10000000);
    CHECK(g_FrameTiming->clock_seconds == 4);
    FrameTiming_Update(1);
    CHECK_EQ_INT(m_ClearCalls, 1);
}

TEST(live_flags_gate_totals_before_flag7_is_cleared)
{
    M_Reset();
    CHECK(Result_Ignore(FrameTiming_SetGame(&m_Game)));
    FrameTiming_Update(57);
    m_Flags = 0x80;
    FrameTiming_LatchClock(1000000, 0);
    FrameTiming_Update(58);
    CHECK(m_ElapsedAtClear == 57 && m_LimitAtClear == 60);
    CHECK_EQ_INT(m_FramesAtClear, 57);
    CHECK_EQ_INT(m_Flags, 0);
    m_Flags = 0x84;
    FrameTiming_LatchClock(2000000, 0);
    FrameTiming_Update(59);
    CHECK(m_ElapsedAtClear == 57 && m_LimitAtClear == 60);
    CHECK_EQ_INT(m_Flags, 4);
    m_Flags = 0x90;
    FrameTiming_LatchClock(3000000, 0);
    FrameTiming_Update(60);
    CHECK(g_FrameTiming->elapsed == 57 && g_FrameTiming->limit == 60);
    CHECK_EQ_INT(m_Flags, 0x10);
    m_Flags = 0;
    FrameTiming_LatchClock(4000000, 0);
    FrameTiming_Update(0);
    CHECK(g_FrameTiming->elapsed == 117 && g_FrameTiming->limit == 120);
    CHECK_EQ_INT(m_ClearCalls, 4);
}

TEST(binding_validates_before_mutation_and_detachment_preserves_totals)
{
    M_Reset();
    CHECK(Result_Ignore(FrameTiming_SetGame(&m_Game)));
    FrameTiming_Update(66);
    FrameTiming_LatchClock(1000000, 0);
    FrameTiming_Update(7);
    const FRAME_TIMING_GAME missing_flags = { .clear_flags = M_ClearFlags };
    const FRAME_TIMING_GAME missing_mutator = { .flags = &m_Flags };
    CHECK(!Result_Ignore(FrameTiming_SetGame(&missing_flags)));
    CHECK(!Result_Ignore(FrameTiming_SetGame(&missing_mutator)));
    CHECK(g_FrameTiming->elapsed == 60 && g_FrameTiming->limit == 60);
    FrameTiming_LatchClock(2000000, 0);
    FrameTiming_Update(9);
    CHECK_EQ_INT(m_ClearCalls, 2);
    CHECK(g_FrameTiming->elapsed == 67 && g_FrameTiming->limit == 120);
    CHECK(Result_Ignore(FrameTiming_SetGame(nullptr)));
    FrameTiming_LatchClock(3000000, 0);
    FrameTiming_Update(11);
    CHECK_EQ_INT(m_ClearCalls, 2);
    CHECK(g_FrameTiming->elapsed == 67 && g_FrameTiming->limit == 120);
    CHECK(Result_Ignore(FrameTiming_SetGame(&m_Game)));
    CHECK(g_FrameTiming->elapsed == 0 && g_FrameTiming->limit == 0);
    CHECK(g_FrameTiming->sample_time == 3 && g_FrameTiming->fps == 9);
    CHECK_EQ_INT(g_FrameTiming->frames, 11);
}

TEST(borrowed_view_references_remain_live)
{
    M_Reset();
    uint32_t blocked = 4;
    FRAME_TIMING_GAME game = { .flags = &blocked, .clear_flags = M_ClearFlags };
    CHECK(Result_Ignore(FrameTiming_SetGame(&game)));
    FrameTiming_Update(60);
    FrameTiming_LatchClock(1000000, 0);
    FrameTiming_Update(60);
    CHECK(g_FrameTiming->limit == 0);
    game.flags = &m_Flags;
    FrameTiming_LatchClock(2000000, 0);
    FrameTiming_Update(0);
    CHECK(g_FrameTiming->elapsed == 60 && g_FrameTiming->limit == 60);
    CHECK(Result_Ignore(FrameTiming_SetGame(nullptr)));
}

TEST(thresholds_compare_the_rounded_float_sample)
{
    for (int32_t i = 0; i < 6; i++) {
        float rate = i < 3 ? 57 : 65;
        if (i % 3 != 1) {
            rate = nextafterf(rate, i % 3 == 0 ? -INFINITY : INFINITY);
        }
        M_Reset();
        CHECK(Result_Ignore(FrameTiming_SetGame(&m_Game)));
        const uint32_t frames = 57000000;
        FrameTiming_Update(frames);
        const uint64_t microseconds =
            (uint64_t)llround((double)frames / rate * 1000000.0);
        FrameTiming_LatchClock(microseconds, 0);
        FrameTiming_Update(0);
        CHECK(g_FrameTiming->fps == rate);
        CHECK(g_FrameTiming->elapsed == (rate > 57 ? 60 : (double)rate));
        CHECK_EQ_INT(g_FrameTiming->fast_windows, rate > 65 ? 1 : 0);
    }
}

TEST(fast_windows_are_consecutive_and_reset_at_65)
{
    M_Reset();
    FrameTiming_Update(66);
    FrameTiming_LatchClock(1000000, 0);
    FrameTiming_Update(67);
    CHECK_EQ_INT(g_FrameTiming->fast_windows, 1);
    FrameTiming_LatchClock(2000000, 0);
    FrameTiming_Update(65);
    CHECK_EQ_INT(g_FrameTiming->fast_windows, 2);
    FrameTiming_LatchClock(3000000, 0);
    FrameTiming_Update(0);
    CHECK_EQ_INT(g_FrameTiming->fast_windows, 0);
}
