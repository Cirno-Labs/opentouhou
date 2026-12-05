#include "tests/test.h"
#include "th04/wait.h"

TEST(pinned_epoch_first_edge_is_on_host_tick_two)
{
    WAIT_CLOCK clock;
    Wait_Init(&clock);
    Wait_Begin(&clock, 0);
    CHECK(!Wait_HostTick(&clock));
    CHECK(Wait_HostTick(&clock));
    CHECK_EQ_INT(clock.edges, 0);
    CHECK(Wait_VSync(&clock));
    CHECK_EQ_INT(clock.edges, 1);
    CHECK_EQ_INT(clock.count1, 1);
    CHECK_EQ_INT(clock.count2, 1);
    const uint32_t phase = clock.phase.phase;
    Wait_Begin(&clock, 0);
    CHECK_EQ_INT(clock.phase.phase, phase);
    CHECK_EQ_INT(clock.edges, 1);
    CHECK_EQ_INT(clock.count1, 0);
    CHECK_EQ_INT(clock.count2, 0);
}

TEST(carry_skips_counted_irqs_but_preserves_physical_edges_and_restart_phase)
{
    WAIT_CLOCK clock;
    Wait_Init(&clock);
    Wait_Begin(&clock, UINT16_MAX);
    CHECK(Wait_VSync(&clock));
    CHECK(!Wait_VSync(&clock));
    CHECK_EQ_INT(clock.edges, 2);
    CHECK_EQ_INT(clock.count1, 1);
    CHECK_EQ_INT(clock.count2, 1);
    CHECK_EQ_INT(clock.accumulator, 65534);
    Wait_Begin(&clock, 13311);
    CHECK_EQ_INT(clock.accumulator, 65534);
    CHECK(!Wait_VSync(&clock));
    CHECK_EQ_INT(clock.accumulator, 13309);
    CHECK_EQ_INT(clock.count1, 0);
    CHECK_EQ_INT(clock.count2, 0);
    Wait_End(&clock);
    CHECK(!Wait_VSync(&clock));
    CHECK_EQ_INT(clock.edges, 4);
    CHECK_EQ_INT(clock.accumulator, 13309);
}

TEST(delay_uses_live_unsigned_count1_and_clears_only_that_counter)
{
    WAIT_CLOCK clock;
    WAIT wait;
    Wait_Init(&clock);
    Wait_Begin(&clock, 0);
    Wait_VSync(&clock);
    Wait_Delay(&wait, &clock, 2);
    CHECK_EQ_INT(clock.count1, 0);
    CHECK_EQ_INT(clock.count2, 1);
    CHECK(!Wait_IsReady(&wait, &clock));
    Wait_VSync(&clock);
    Wait_ResetCount(&clock);
    Wait_VSync(&clock);
    CHECK(!Wait_IsReady(&wait, &clock));
    Wait_VSync(&clock);
    CHECK(Wait_IsReady(&wait, &clock));
    CHECK_EQ_INT(clock.count2, 4);
    Wait_Delay(&wait, &clock, 0);
    CHECK(Wait_IsReady(&wait, &clock));
    CHECK_EQ_INT(clock.count1, 0);
    CHECK_EQ_INT(clock.count2, 4);
}

TEST(next_wait_snapshots_irq_or_gdc_ownership_at_entry)
{
    WAIT_CLOCK clock;
    WAIT irq;
    WAIT gdc;
    Wait_Init(&clock);
    Wait_Next(&gdc, &clock);
    Wait_Begin(&clock, 0);
    Wait_Next(&irq, &clock);
    Wait_End(&clock);
    Wait_VSync(&clock);
    CHECK(Wait_IsReady(&gdc, &clock));
    CHECK(!Wait_IsReady(&irq, &clock));
    Wait_Begin(&clock, 0);
    Wait_VSync(&clock);
    CHECK(Wait_IsReady(&irq, &clock));
}

TEST(poll_wait_takes_every_host_tick_with_or_without_an_edge)
{
    WAIT_CLOCK clock;
    WAIT wait;
    Wait_Init(&clock);
    Wait_Begin(&clock, 0);
    Wait_Poll(&wait, &clock);
    CHECK(!Wait_IsReady(&wait, &clock));
    Wait_VSync(&clock);
    CHECK(!Wait_IsReady(&wait, &clock));
    CHECK(!Wait_HostTick(&clock));
    CHECK(Wait_IsReady(&wait, &clock));
    Wait_Poll(&wait, &clock);
    CHECK(Wait_HostTick(&clock));
    CHECK(Wait_IsReady(&wait, &clock));
}

TEST(word_counter_wrap_is_a_change_for_next_wait)
{
    WAIT_CLOCK clock;
    WAIT wait;
    Wait_Init(&clock);
    Wait_Begin(&clock, 0);
    for (uint32_t i = 0; i < UINT16_MAX; i++) {
        Wait_VSync(&clock);
    }
    CHECK_EQ_INT(clock.count1, UINT16_MAX);
    Wait_Next(&wait, &clock);
    CHECK(!Wait_IsReady(&wait, &clock));
    Wait_VSync(&clock);
    CHECK_EQ_INT(clock.count1, 0);
    CHECK_EQ_INT(clock.count2, 0);
    CHECK(Wait_IsReady(&wait, &clock));
}
