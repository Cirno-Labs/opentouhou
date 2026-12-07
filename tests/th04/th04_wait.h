#pragma once

// Moves th04/wait.c's clock for tests, through its own verbs.

#include "tests/test.h"
#include "th04/wait.h"

// Counts counted IRQs until count1 is count; the clock must be active with
// no cadence carry.
static inline void TestWait_SetCount1(const uint16_t count)
{
    CHECK(g_WaitClock->active && g_WaitClock->increment == 0);
    Wait_ResetCount();
    while (g_WaitClock->count1 != count) {
        Wait_VSync();
    }
}
