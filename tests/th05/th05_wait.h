#pragma once

// Moves th05/wait.c's clock for tests, through its own verbs.

#include "tests/test.h"
#include "th05/wait.h"

// Counts IRQs until count1 is count; a handler must be installed.
static inline void TestWait_SetCount1(const uint16_t count)
{
    CHECK(Wait_HandlerInstalled());
    Wait_ResetFrame();
    while (g_WaitVSync->count1 != count) {
        Wait_VSync();
    }
}
