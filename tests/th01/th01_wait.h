#pragma once

#include "th01/wait.h"

// Counts VSyncs until the counters read count1 and count2, as the original
// reaches them; the edge count grows with them.
static inline void Th01Test_SetVSync(
    const uint16_t count1, const uint16_t count2)
{
    for (uint32_t i = 0; i < (uint16_t)(count2 - count1); i++) {
        Wait_VSync();
    }
    Wait_ResetFrame();
    for (uint32_t i = 0; i < count1; i++) {
        Wait_VSync();
    }
}
