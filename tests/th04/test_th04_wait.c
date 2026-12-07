#include "tests/test.h"
#include "th04/wait.h"

TEST(pinned_epoch_first_edge_is_on_host_tick_two)
{
    Wait_Init();
    Wait_Begin(0);
    CHECK(!Wait_HostTick());
    CHECK(Wait_HostTick());
    CHECK_EQ_INT(g_WaitClock->edges, 0);
    CHECK(Wait_VSync());
    CHECK_EQ_INT(g_WaitClock->edges, 1);
    CHECK_EQ_INT(g_WaitClock->count1, 1);
    CHECK_EQ_INT(g_WaitClock->count2, 1);
    const uint32_t phase = g_WaitClock->phase.phase;
    Wait_Begin(0);
    CHECK_EQ_INT(g_WaitClock->phase.phase, phase);
    CHECK_EQ_INT(g_WaitClock->edges, 1);
    CHECK_EQ_INT(g_WaitClock->count1, 0);
    CHECK_EQ_INT(g_WaitClock->count2, 0);
}

TEST(carry_skips_counted_irqs_but_preserves_physical_edges_and_restart_phase)
{
    Wait_Init();
    Wait_Begin(UINT16_MAX);
    CHECK(Wait_VSync());
    CHECK(!Wait_VSync());
    CHECK_EQ_INT(g_WaitClock->edges, 2);
    CHECK_EQ_INT(g_WaitClock->count1, 1);
    CHECK_EQ_INT(g_WaitClock->count2, 1);
    CHECK_EQ_INT(g_WaitClock->accumulator, 65534);
    Wait_Begin(13311);
    CHECK_EQ_INT(g_WaitClock->accumulator, 65534);
    CHECK(!Wait_VSync());
    CHECK_EQ_INT(g_WaitClock->accumulator, 13309);
    CHECK_EQ_INT(g_WaitClock->count1, 0);
    CHECK_EQ_INT(g_WaitClock->count2, 0);
    Wait_End();
    CHECK(!Wait_VSync());
    CHECK_EQ_INT(g_WaitClock->edges, 4);
    CHECK_EQ_INT(g_WaitClock->accumulator, 13309);
}

TEST(delay_uses_live_unsigned_count1_and_clears_only_that_counter)
{
    WAIT wait;
    Wait_Init();
    Wait_Begin(0);
    Wait_VSync();
    Wait_Delay(&wait, 2);
    CHECK_EQ_INT(g_WaitClock->count1, 0);
    CHECK_EQ_INT(g_WaitClock->count2, 1);
    CHECK(!Wait_IsReady(&wait));
    Wait_VSync();
    Wait_ResetCount();
    Wait_VSync();
    CHECK(!Wait_IsReady(&wait));
    Wait_VSync();
    CHECK(Wait_IsReady(&wait));
    CHECK_EQ_INT(g_WaitClock->count2, 4);
    Wait_Delay(&wait, 0);
    CHECK(Wait_IsReady(&wait));
    CHECK_EQ_INT(g_WaitClock->count1, 0);
    CHECK_EQ_INT(g_WaitClock->count2, 4);
}

TEST(next_wait_snapshots_irq_or_gdc_ownership_at_entry)
{
    WAIT irq;
    WAIT gdc;
    Wait_Init();
    Wait_Next(&gdc);
    Wait_Begin(0);
    Wait_Next(&irq);
    Wait_End();
    Wait_VSync();
    CHECK(Wait_IsReady(&gdc));
    CHECK(!Wait_IsReady(&irq));
    Wait_Begin(0);
    Wait_VSync();
    CHECK(Wait_IsReady(&irq));
}

TEST(poll_wait_takes_every_host_tick_with_or_without_an_edge)
{
    WAIT wait;
    Wait_Init();
    Wait_Begin(0);
    Wait_Poll(&wait);
    CHECK(!Wait_IsReady(&wait));
    Wait_VSync();
    CHECK(!Wait_IsReady(&wait));
    CHECK(!Wait_HostTick());
    CHECK(Wait_IsReady(&wait));
    Wait_Poll(&wait);
    CHECK(Wait_HostTick());
    CHECK(Wait_IsReady(&wait));
}

TEST(word_counter_wrap_is_a_change_for_next_wait)
{
    WAIT wait;
    Wait_Init();
    Wait_Begin(0);
    for (uint32_t i = 0; i < UINT16_MAX; i++) {
        Wait_VSync();
    }
    CHECK_EQ_INT(g_WaitClock->count1, UINT16_MAX);
    Wait_Next(&wait);
    CHECK(!Wait_IsReady(&wait));
    Wait_VSync();
    CHECK_EQ_INT(g_WaitClock->count1, 0);
    CHECK_EQ_INT(g_WaitClock->count2, 0);
    CHECK(Wait_IsReady(&wait));
}
