#include "tests/test.h"
#include "th03/wait.h"

TEST(host_phase_and_edge_serial_survive_program_handoffs)
{
    WAIT_CLOCK clock;
    Wait_BeginApplication(&clock);
    for (size_t tick = 0; tick < 60; tick++) {
        if (Wait_HostTick(&clock)) {
            Wait_VSync(&clock);
        }
    }
    CHECK_EQ_INT(clock.edges, 56);
    const uint32_t phase = clock.phase.phase;
    Wait_BeginProgram(&clock);
    CHECK_EQ_INT(clock.edges, 56);
    CHECK_EQ_INT(clock.phase.phase, phase);
    CHECK_EQ_INT(clock.count1, 0);
    clock.count1 = clock.count2 = UINT16_MAX;
    Wait_VSync(&clock);
    CHECK_EQ_INT(clock.count1, 0);
    CHECK_EQ_INT(clock.count2, 0);
}

TEST(delay_and_music_waits_use_only_supplied_observations)
{
    WAIT_CLOCK clock = {};
    WAIT wait = {};
    CHECK(Wait_Ready(&wait, &clock, false, 0));
    Wait_Delay(&wait, &clock, 2);
    CHECK(!Wait_Ready(&wait, &clock, false, 0));
    Wait_VSync(&clock);
    CHECK(!Wait_Ready(&wait, &clock, false, 0));
    Wait_VSync(&clock);
    CHECK(Wait_Ready(&wait, &clock, false, 0));
    Wait_Measure(&wait, &clock, 12, true, 100);
    CHECK_EQ_INT(clock.count1, 2);
    CHECK(!Wait_Ready(&wait, &clock, false, 11));
    CHECK(Wait_Ready(&wait, &clock, false, 12));
    Wait_Measure(&wait, &clock, 12, false, 2);
    CHECK_EQ_INT(clock.count1, 0);
    CHECK(!Wait_Ready(&wait, &clock, false, 999));
    Wait_VSync(&clock);
    Wait_VSync(&clock);
    CHECK(Wait_Ready(&wait, &clock, false, 0));
}

TEST(key_wait_requires_release_then_a_new_press_on_a_later_edge)
{
    WAIT_CLOCK clock = {};
    WAIT wait;
    Wait_Key(&wait, &clock);
    CHECK(!Wait_Ready(&wait, &clock, true, 0));
    Wait_VSync(&clock);
    CHECK(!Wait_Ready(&wait, &clock, true, 0));
    Wait_VSync(&clock);
    CHECK(!Wait_Ready(&wait, &clock, false, 0));
    CHECK(!Wait_Ready(&wait, &clock, true, 0));
    Wait_VSync(&clock);
    CHECK(Wait_Ready(&wait, &clock, true, 0));
    CHECK(Wait_Ready(&wait, &clock, false, 0));
}
