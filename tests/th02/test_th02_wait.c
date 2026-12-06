#include "tests/test.h"
#include "tests/th02/th02_vsync.h"
#include "th02/input.h"
#include "th02/wait.h"

#include "core/base/utils.h"

#include <string.h>

TEST(application_start_restarts_the_clock_but_program_handoffs_do_not)
{
    TestVSync_Set(999, 999, 0);
    for (size_t tick = 0; tick < 7; tick++) {
        Wait_HostTick();
    }
    for (size_t application = 0; application < 3; application++) {
        Wait_BeginApplication();
        CHECK_EQ_INT(g_WaitVSync->edges, 0);
        CHECK_EQ_INT(g_WaitVSync->count1, 0);
        CHECK(!Wait_HostTick());
        CHECK(Wait_HostTick());
        Wait_VSync();
        CHECK_EQ_INT(g_WaitVSync->count1, 1);
        Wait_BeginProgram();
        CHECK_EQ_INT(g_WaitVSync->count1, 0);
        CHECK_EQ_INT(g_WaitVSync->count2, 0);
        CHECK_EQ_INT(g_WaitVSync->edges, 1);
        CHECK(Wait_HostTick());
        Wait_VSync();
        CHECK_EQ_INT(g_WaitVSync->edges, 2);
        CHECK_EQ_INT(g_WaitVSync->count1, 1);
    }
}

TEST(interrupt_counters_wrap_independently)
{
    TestVSync_Set(65535, 32767, 0);
    const uint64_t edges = g_WaitVSync->edges;
    Wait_VSync();
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_WaitVSync->count2, 32768);
    CHECK_EQ_INT(g_WaitVSync->edges, edges + 1);
}

TEST(delay_discards_old_count_on_entry_and_retains_count_on_completion)
{
    TestVSync_Set(27, 51, 0);
    WAIT delay;
    Wait_Delay(&delay, 2);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_WaitVSync->count2, 51);
    CHECK(!Wait_Ready(&delay, false, 0));
    Wait_VSync();
    CHECK(!Wait_Ready(&delay, false, 0));
    Wait_VSync();
    CHECK(Wait_Ready(&delay, false, 0));
    CHECK_EQ_INT(g_WaitVSync->count1, 2);
    CHECK_EQ_INT(g_WaitVSync->count2, 53);
    CHECK(Wait_Ready(&delay, false, 0));
    Wait_Delay(&delay, 0);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK(Wait_Ready(&delay, false, 0));
}

TEST(delay_comparison_keeps_unsigned_thresholds)
{
    static const uint16_t thresholds[] = {
        0, 1, 2, 255, 256, 32767, 32768, 65534, 65535,
    };
    TestVSync_Set(0, 0, 0);
    WAIT delay;
    for (size_t i = 0; i < ARRAY_SIZE(thresholds); i++) {
        const uint16_t frames = thresholds[i];
        Wait_Delay(&delay, frames);
        for (uint32_t frame = 0; frame < frames; frame++) {
            CHECK(!Wait_Ready(&delay, false, 0));
            Wait_VSync();
        }
        CHECK(Wait_Ready(&delay, false, 0));
        CHECK_EQ_INT(g_WaitVSync->count1, frames);
    }
}

TEST(raw_wait_completes_on_a_counter_change_and_keeps_delay_counts)
{
    TestVSync_Set(65535, 31, 0);
    WAIT wait;
    Wait_Edge(&wait);
    CHECK(!Wait_Ready(&wait, false, 0));
    Wait_VSync();
    CHECK(Wait_Ready(&wait, false, 0));
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_WaitVSync->count2, 32);
    TestVSync_SetFrame(wait.count);
    CHECK(!Wait_Ready(&wait, false, 0));
    WAIT delay;
    Wait_Delay(&delay, 1);
    CHECK(!Wait_Ready(&delay, false, 0));
}

TEST(key_frames_needs_two_clear_release_samples_before_a_new_press_pair)
{
    const INPUT_SAMPLE held = { .shot = true };
    const INPUT_SAMPLE clear = {};
    WAIT wait;
    Wait_KeyFrames(&wait, Input_HasWaitKey(&held));
    CHECK(!Wait_StepKey(&wait, Input_HasWaitKey(&clear)));
    CHECK(!Wait_StepKey(&wait, Input_HasWaitKey(&clear)));
    CHECK_EQ_INT(wait.key_phase, WAIT_KEY_RELEASE);
    CHECK(!Wait_StepKey(&wait, Input_HasWaitKey(&held)));
    CHECK(!Wait_StepKey(&wait, Input_HasWaitKey(&clear)));
    CHECK_EQ_INT(wait.key_phase, WAIT_KEY_PRESS);
    CHECK(!Wait_StepKey(&wait, Input_HasWaitKey(&clear)));
    CHECK(Wait_StepKey(&wait, Input_HasWaitKey(&held)));
    CHECK_EQ_INT(wait.key_phase, WAIT_KEY_DONE);
    const WAIT completed = wait;
    CHECK(Wait_StepKey(&wait, Input_HasWaitKey(&clear)));
    CHECK(memcmp(&wait, &completed, sizeof(wait)) == 0);
}

TEST(key_frames_ignores_taps_between_pair_endpoints_and_space_during_wait)
{
    const INPUT_SAMPLE clear = {}, held = { .ok = true },
                       space = { .alt_shot = true };
    WAIT wait;
    Wait_KeyFrames(&wait, Input_HasWaitKey(&clear));
    CHECK(!Wait_StepKey(&wait, Input_HasWaitKey(&held)));
    CHECK(!Wait_StepKey(&wait, Input_HasWaitKey(&clear)));
    CHECK_EQ_INT(wait.key_phase, WAIT_KEY_PRESS);
    CHECK(!Wait_StepKey(&wait, Input_HasWaitKey(&held)));
    CHECK(!Wait_StepKey(&wait, Input_HasWaitKey(&space)));
    CHECK_EQ_INT(wait.key_phase, WAIT_KEY_PRESS);
    CHECK(!Wait_StepKey(&wait, Input_HasWaitKey(&clear)));
    CHECK(Wait_StepKey(&wait, Input_HasWaitKey(&held)));
}
