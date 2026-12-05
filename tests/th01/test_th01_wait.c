#include "tests/test.h"
#include "th01/display/video.h"
#include "th01/wait.c"
#include "th01/wait.h"

#include <string.h>

TEST(raw_wait_requires_next_edge_and_delay_reuses_it)
{
    Wait_BeginApplication();
    m_VSync.count1 = 37;
    m_VSync.count2 = 65516;
    VSYNC_WAIT wait;
    Wait_BeginEdge(&wait);
    CHECK(!Wait_EdgeReady(&wait));
    CHECK(!Wait_EdgeReady(&wait));
    CHECK_EQ_INT(m_VSync.count1, 37);
    Wait_VSync();
    CHECK(Wait_EdgeReady(&wait));
    CHECK_EQ_INT(m_VSync.count1, 38);
    CHECK_EQ_INT(m_VSync.count2, 65517);
    CHECK(Wait_DelayReady(1));
    CHECK_EQ_INT(m_VSync.count1, 0);
    CHECK_EQ_INT(m_VSync.count2, 65517);
    CHECK(!Wait_DelayReady(1));
    Wait_BeginEdge(&wait);
    CHECK(!Wait_EdgeReady(&wait));
    Wait_VSync();
    CHECK(Wait_EdgeReady(&wait));
    CHECK(Wait_DelayReady(1));
}

TEST(delay_resets_on_exit_and_wraps_at_sixteen_bits)
{
    Wait_BeginApplication();
    m_VSync.count1 = 1;
    m_VSync.count2 = 32767;
    CHECK(!Wait_DelayReady(2));
    CHECK_EQ_INT(m_VSync.count1, 1);
    Wait_VSync();
    CHECK_EQ_INT(m_VSync.count2, 32768);
    CHECK(Wait_DelayReady(2));
    CHECK_EQ_INT(m_VSync.count1, 0);
    m_VSync.count1 = 32767;
    Wait_VSync();
    CHECK_EQ_INT(m_VSync.count1, 32768);
    CHECK(Wait_DelayReady(32768));
    m_VSync.count1 = 65535;
    CHECK(Wait_DelayReady(65535));
    m_VSync.count1 = 65535;
    Wait_VSync();
    CHECK_EQ_INT(m_VSync.count1, 0);
    CHECK(!Wait_DelayReady(65535));
    m_VSync.count1 = 19;
    CHECK(Wait_DelayReady(0));
    CHECK_EQ_INT(m_VSync.count1, 0);
}

TEST(program_switch_counts_the_latched_vsync)
{
    Wait_BeginApplication();
    m_VSync.count1 = 37;
    m_VSync.count2 = 65516;
    m_VSync.edges = 5;
    Wait_BeginProgram();
    CHECK_EQ_INT(m_VSync.count1, 1);
    CHECK_EQ_INT(m_VSync.count2, 1);
    CHECK_EQ_INT((int32_t)m_VSync.edges, 5);
    CHECK(Wait_DelayReady(1));
}

TEST(idle_wait_is_ready_at_once)
{
    WAIT wait;
    memset(&wait, 0, sizeof(wait));
    CHECK(Wait_Idle(&wait));
    CHECK(Wait_Ready(&wait, 0));
    CHECK(Wait_Idle(&wait));
}

TEST(delay_polls_once_and_arms_on_failure)
{
    Wait_BeginApplication();
    WAIT wait;
    memset(&wait, 0, sizeof(wait));
    CHECK(!Wait_Delay(&wait, 2));
    CHECK(!Wait_Idle(&wait));
    CHECK(!Wait_Ready(&wait, 0));
    Wait_VSync();
    CHECK(!Wait_Ready(&wait, 0));
    Wait_VSync();
    CHECK(Wait_Ready(&wait, 0));
    CHECK(Wait_Idle(&wait));
}

TEST(delay_succeeds_at_once_without_arming)
{
    Wait_BeginApplication();
    WAIT wait;
    memset(&wait, 0, sizeof(wait));
    CHECK(Wait_Delay(&wait, 0));
    CHECK(Wait_Idle(&wait));
}

TEST(scroll_always_arms_and_sets_scroll_on_the_next_edge)
{
    Wait_BeginApplication();
    WAIT wait;
    memset(&wait, 0, sizeof(wait));
    CHECK(!Wait_Scroll(&wait, 37));
    CHECK(!Wait_Idle(&wait));
    CHECK(!Wait_Ready(&wait, 0));
    Wait_VSync();
    Video_SetScroll(0);
    CHECK(Wait_Ready(&wait, 0));
    CHECK(Wait_Idle(&wait));
    CHECK_EQ_INT(g_Video->scroll_top, 37);
}

TEST(ticks_waits_the_given_host_ticks)
{
    WAIT wait;
    memset(&wait, 0, sizeof(wait));
    CHECK(!Wait_Ticks(&wait, 100, 6));
    CHECK(!Wait_Idle(&wait));
    CHECK(!Wait_Ready(&wait, 103));
    CHECK(!Wait_Ready(&wait, 105));
    CHECK(Wait_Ready(&wait, 106));
    CHECK(Wait_Idle(&wait));
}

TEST(ticks_of_zero_is_ready_at_once)
{
    WAIT wait;
    memset(&wait, 0, sizeof(wait));
    CHECK(Wait_Ticks(&wait, 100, 0));
    CHECK(Wait_Idle(&wait));
}
