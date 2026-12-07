#include "tests/test.h"
#include "th01/display/video.h"
#include "th01/wait.h"

#include <string.h>

// Counts VSyncs until the frame counter reads count1.
static void M_SetCount1(const uint16_t count1)
{
    Wait_ResetFrame();
    for (uint32_t i = 0; i < count1; i++) {
        Wait_VSync();
    }
}

// Counts VSyncs from a fresh application until the counters read count1
// and count2; count2 must not be below count1.
static void M_SetCounts(const uint16_t count1, const uint16_t count2)
{
    Wait_BeginApplication();
    for (uint32_t i = 0; i < (uint32_t)(count2 - count1); i++) {
        Wait_VSync();
    }
    M_SetCount1(count1);
}

TEST(raw_wait_requires_next_edge_and_delay_reuses_it)
{
    M_SetCounts(37, 65516);
    VSYNC_WAIT wait;
    Wait_BeginEdge(&wait);
    CHECK(!Wait_EdgeReady(&wait));
    CHECK(!Wait_EdgeReady(&wait));
    CHECK_EQ_INT(g_WaitVSync->count1, 37);
    Wait_VSync();
    CHECK(Wait_EdgeReady(&wait));
    CHECK_EQ_INT(g_WaitVSync->count1, 38);
    CHECK_EQ_INT(g_WaitVSync->count2, 65517);
    CHECK(Wait_DelayReady(1));
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_WaitVSync->count2, 65517);
    CHECK(!Wait_DelayReady(1));
    Wait_BeginEdge(&wait);
    CHECK(!Wait_EdgeReady(&wait));
    Wait_VSync();
    CHECK(Wait_EdgeReady(&wait));
    CHECK(Wait_DelayReady(1));
}

TEST(delay_resets_on_exit_and_wraps_at_sixteen_bits)
{
    M_SetCounts(1, 32767);
    CHECK(!Wait_DelayReady(2));
    CHECK_EQ_INT(g_WaitVSync->count1, 1);
    Wait_VSync();
    CHECK_EQ_INT(g_WaitVSync->count2, 32768);
    CHECK(Wait_DelayReady(2));
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    M_SetCount1(32767);
    Wait_VSync();
    CHECK_EQ_INT(g_WaitVSync->count1, 32768);
    CHECK(Wait_DelayReady(32768));
    M_SetCount1(65535);
    CHECK(Wait_DelayReady(65535));
    M_SetCount1(65535);
    Wait_VSync();
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK(!Wait_DelayReady(65535));
    M_SetCount1(19);
    CHECK(Wait_DelayReady(0));
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
}

TEST(program_switch_counts_the_latched_vsync)
{
    M_SetCounts(37, 65516);
    const uint64_t edges = g_WaitVSync->edges;
    Wait_BeginProgram();
    CHECK_EQ_INT(g_WaitVSync->count1, 1);
    CHECK_EQ_INT(g_WaitVSync->count2, 1);
    CHECK(g_WaitVSync->edges == edges);
    CHECK(Wait_DelayReady(1));
}

TEST(idle_wait_is_ready_at_once)
{
    WAIT wait;
    memset(&wait, 0, sizeof(wait));
    CHECK(Wait_Idle(&wait));
    CHECK(Wait_Ready(&wait));
    CHECK(Wait_Idle(&wait));
}

TEST(delay_arms_and_polls_as_delay_ready)
{
    Wait_BeginApplication();
    WAIT wait;
    memset(&wait, 0, sizeof(wait));
    Wait_Delay(&wait, 2);
    CHECK(!Wait_Idle(&wait));
    CHECK(!Wait_Ready(&wait));
    Wait_VSync();
    CHECK(!Wait_Ready(&wait));
    Wait_VSync();
    CHECK(Wait_Ready(&wait));
    CHECK(Wait_Idle(&wait));
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
}

TEST(delay_of_zero_is_ready_at_once)
{
    Wait_BeginApplication();
    WAIT wait;
    memset(&wait, 0, sizeof(wait));
    Wait_Delay(&wait, 0);
    CHECK(Wait_Ready(&wait));
    CHECK(Wait_Idle(&wait));
}

TEST(scroll_sets_scroll_on_the_next_edge)
{
    Wait_BeginApplication();
    WAIT wait;
    memset(&wait, 0, sizeof(wait));
    Wait_Scroll(&wait, 37);
    CHECK(!Wait_Idle(&wait));
    CHECK(!Wait_Ready(&wait));
    Wait_VSync();
    Video_SetScroll(0);
    CHECK(Wait_Ready(&wait));
    CHECK(Wait_Idle(&wait));
    CHECK_EQ_INT(g_Video->scroll_top, 37);
}

TEST(ticks_waits_the_given_host_ticks)
{
    Wait_BeginApplication();
    WAIT wait;
    memset(&wait, 0, sizeof(wait));
    Wait_Ticks(&wait, 6);
    CHECK(!Wait_Idle(&wait));
    for (int32_t i = 0; i < 5; i++) {
        CHECK(!Wait_Ready(&wait));
        Wait_HostTick();
    }
    CHECK(!Wait_Ready(&wait));
    Wait_HostTick();
    CHECK(Wait_Ready(&wait));
    CHECK(Wait_Idle(&wait));
    CHECK_EQ_INT(g_WaitVSync->ticks, 6);
}

TEST(ticks_of_zero_is_ready_at_once)
{
    WAIT wait;
    memset(&wait, 0, sizeof(wait));
    Wait_Ticks(&wait, 0);
    CHECK(Wait_Ready(&wait));
    CHECK(Wait_Idle(&wait));
}
