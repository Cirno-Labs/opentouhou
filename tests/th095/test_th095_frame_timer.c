#include "tests/test.h"
#include "th095/frame_timer.h"

TEST(reset_starts_at_0_with_no_previous_count)
{
    FRAME_TIMER timer = { .previous = 7, .current = 8, .elapsed = 8.5f };
    FrameTimer_Reset(&timer);
    CHECK_EQ_INT(timer.current, 0);
    CHECK_EQ_INT(timer.previous, -1);
    CHECK(timer.elapsed == 0.0f);
}

TEST(set_puts_the_previous_count_one_frame_back)
{
    FRAME_TIMER timer;
    FrameTimer_Reset(&timer);
    FrameTimer_Set(&timer, 30);
    CHECK_EQ_INT(timer.current, 30);
    CHECK_EQ_INT(timer.previous, 29);
    CHECK(timer.elapsed == 30.0f);
}

TEST(a_tick_near_full_speed_counts_exactly_one_frame)
{
    FRAME_TIMER timer;
    FrameTimer_Reset(&timer);
    FrameTimer_Tick(&timer, 1.0f);
    CHECK_EQ_INT(timer.current, 1);
    CHECK_EQ_INT(timer.previous, 0);
    CHECK(timer.elapsed == 1.0f);
    FrameTimer_Tick(&timer, 1.005f);
    CHECK_EQ_INT(timer.current, 2);
    CHECK_EQ_INT(timer.previous, 1);
    CHECK(timer.elapsed == 2.0f);
}

TEST(a_slow_tick_adds_the_speed_and_truncates_the_count)
{
    FRAME_TIMER timer;
    FrameTimer_Reset(&timer);
    FrameTimer_Tick(&timer, 0.5f);
    CHECK_EQ_INT(timer.current, 0);
    CHECK_EQ_INT(timer.previous, 0);
    CHECK(timer.elapsed == 0.5f);
    FrameTimer_Tick(&timer, 0.5f);
    CHECK_EQ_INT(timer.current, 1);
    CHECK_EQ_INT(timer.previous, 0);
    CHECK(timer.elapsed == 1.0f);
}

TEST(advance_scales_the_delta_only_off_full_speed)
{
    FRAME_TIMER timer;
    FrameTimer_Set(&timer, 10);
    FrameTimer_Advance(&timer, 2.5f, 1.0f);
    CHECK_EQ_INT(timer.current, 12);
    CHECK_EQ_INT(timer.previous, 10);
    CHECK(timer.elapsed == 12.5f);
    FrameTimer_Advance(&timer, 3.0f, 0.5f);
    CHECK_EQ_INT(timer.current, 14);
    CHECK_EQ_INT(timer.previous, 12);
    CHECK(timer.elapsed == 14.0f);
}

TEST(a_tick_above_full_speed_still_counts_one_frame)
{
    FRAME_TIMER timer;
    FrameTimer_Reset(&timer);
    FrameTimer_Tick(&timer, 2.0f);
    CHECK_EQ_INT(timer.current, 1);
    CHECK(timer.elapsed == 1.0f);
}
