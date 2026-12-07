#include "tests/test.h"
#include "th03/wait.h"

TEST(host_phase_and_edge_serial_survive_program_handoffs)
{
    Wait_BeginApplication();
    for (size_t tick = 0; tick < 60; tick++) {
        if (Wait_HostTick()) {
            Wait_VSync();
        }
    }
    CHECK_EQ_INT(g_WaitVSync->edges, 56);
    Wait_BeginProgram();
    CHECK_EQ_INT(g_WaitVSync->edges, 56);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    // The host phase carries on: the next ticks fall as without a handoff.
    bool handed[20];
    for (size_t tick = 0; tick < 20; tick++) {
        handed[tick] = Wait_HostTick();
    }
    Wait_BeginApplication();
    for (size_t tick = 0; tick < 60; tick++) {
        Wait_HostTick();
    }
    for (size_t tick = 0; tick < 20; tick++) {
        CHECK_EQ_INT(Wait_HostTick(), handed[tick]);
    }
    Wait_BeginProgram();
    for (uint32_t edge = 0; edge < UINT16_MAX; edge++) {
        Wait_VSync();
    }
    CHECK_EQ_INT(g_WaitVSync->count1, UINT16_MAX);
    CHECK_EQ_INT(g_WaitVSync->count2, UINT16_MAX);
    Wait_VSync();
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_WaitVSync->count2, 0);
}

TEST(delay_and_music_waits_use_only_supplied_observations)
{
    WAIT wait = {};
    Wait_BeginApplication();
    CHECK(Wait_Ready(&wait));
    Wait_Delay(&wait, 2);
    CHECK(!Wait_Ready(&wait));
    Wait_VSync();
    CHECK(!Wait_Ready(&wait));
    Wait_VSync();
    CHECK(Wait_Ready(&wait));
    Wait_Measure(&wait, 12, true, 100);
    CHECK_EQ_INT(g_WaitVSync->count1, 2);
    CHECK(!Wait_MeasureReady(&wait, 11));
    CHECK(Wait_MeasureReady(&wait, 12));
    Wait_Measure(&wait, 12, false, 2);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK(!Wait_MeasureReady(&wait, 999));
    Wait_VSync();
    Wait_VSync();
    CHECK(Wait_Ready(&wait));
}
