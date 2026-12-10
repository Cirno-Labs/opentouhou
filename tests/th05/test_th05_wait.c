#include "tests/test.h"
#include "th05/wait.h"

TEST(pinned_epoch_first_edge_is_on_host_tick_two)
{
    Wait_BeginApplication();
    Wait_BeginProgram();
    CHECK(!Wait_HostTick());
    CHECK(Wait_HostTick());
    CHECK_EQ_INT(g_WaitVSync->edges, 0);
    Wait_VSync();
    CHECK_EQ_INT(g_WaitVSync->edges, 1);
    CHECK_EQ_INT(g_WaitVSync->count1, 1);
    CHECK_EQ_INT(g_WaitVSync->count2, 1);
    Wait_BeginProgram();
    CHECK(Wait_HostTick());
    CHECK_EQ_INT(g_WaitVSync->edges, 1);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_WaitVSync->count2, 0);
}

TEST(ended_program_counts_physical_edges_only)
{
    Wait_BeginApplication();
    Wait_BeginProgram();
    Wait_VSync();
    CHECK_EQ_INT(g_WaitVSync->count1, 1);
    Wait_EndProgram();
    CHECK(!Wait_HandlerInstalled());
    Wait_VSync();
    CHECK_EQ_INT(g_WaitVSync->edges, 2);
    CHECK_EQ_INT(g_WaitVSync->count1, 1);
    CHECK_EQ_INT(g_WaitVSync->count2, 1);
}

TEST(delay_uses_live_unsigned_count1_and_clears_only_that_counter)
{
    WAIT wait;
    Wait_BeginApplication();
    Wait_BeginProgram();
    Wait_VSync();
    Wait_Delay(&wait, 2);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_WaitVSync->count2, 1);
    CHECK(!Wait_Ready(&wait));
    Wait_VSync();
    Wait_ResetFrame();
    Wait_VSync();
    CHECK(!Wait_Ready(&wait));
    Wait_VSync();
    CHECK(Wait_Ready(&wait));
    CHECK_EQ_INT(g_WaitVSync->count2, 4);
    Wait_Delay(&wait, 0);
    CHECK(Wait_Ready(&wait));
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_WaitVSync->count2, 4);
}

TEST(next_wait_snapshots_irq_or_gdc_ownership_at_entry)
{
    WAIT irq;
    WAIT gdc;
    Wait_BeginApplication();
    Wait_Edge(&gdc);
    Wait_BeginProgram();
    Wait_Edge(&irq);
    Wait_EndProgram();
    Wait_VSync();
    CHECK(Wait_Ready(&gdc));
    CHECK(!Wait_Ready(&irq));
    Wait_BeginProgram();
    Wait_VSync();
    CHECK(Wait_Ready(&irq));
}

TEST(tick_wait_takes_every_host_tick_with_or_without_an_edge)
{
    WAIT wait;
    Wait_BeginApplication();
    Wait_BeginProgram();
    Wait_Ticks(&wait, 1);
    CHECK(!Wait_Ready(&wait));
    Wait_VSync();
    CHECK(!Wait_Ready(&wait));
    CHECK(!Wait_HostTick());
    CHECK(Wait_Ready(&wait));
    Wait_Ticks(&wait, 1);
    CHECK(Wait_HostTick());
    CHECK(Wait_Ready(&wait));
}

TEST(word_counter_wrap_is_a_change_for_next_wait)
{
    WAIT wait;
    Wait_BeginApplication();
    Wait_BeginProgram();
    for (uint32_t i = 0; i < UINT16_MAX; i++) {
        Wait_VSync();
    }
    CHECK_EQ_INT(g_WaitVSync->count1, UINT16_MAX);
    Wait_Edge(&wait);
    CHECK(!Wait_Ready(&wait));
    Wait_VSync();
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_WaitVSync->count2, 0);
    CHECK(Wait_Ready(&wait));
}
