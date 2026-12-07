#pragma once

// Moves th04/wait.c's clock for tests, through its own verbs.

#include "tests/test.h"
#include "th04/wait.h"

// Counts counted IRQs until count1 is count; the clock must be active with
// no cadence carry.
static inline void TestWait_SetCount1(const uint16_t count)
{
    CHECK(g_WaitVSync->active && g_WaitVSync->increment == 0);
    Wait_ResetFrame();
    while (g_WaitVSync->count1 != count) {
        Wait_VSync();
    }
}
