#pragma once

// Reaches a VSync counter state through the real calls: a fresh clock,
// before VSyncs, a program start, then count2 and count1 counted up.

#include "th02/wait.h"

static inline void TestVSync_Set(
    const uint16_t count1, const uint16_t count2, const uint64_t before)
{
    VSYNC_CLOCK clock;
    Wait_BeginApplication(&clock);
    for (uint64_t i = 0; i < before; i++) {
        Wait_VSync();
    }
    Wait_BeginProgram();
    const uint32_t since = count2 + (count2 < count1 ? 65536u : 0u);
    for (uint32_t i = count1; i < since; i++) {
        Wait_VSync();
    }
    Wait_ResetFrame();
    for (uint32_t i = 0; i < count1; i++) {
        Wait_VSync();
    }
}

// Restarts count1 and counts it up to count, as frames of VSyncs do.
static inline void TestVSync_SetFrame(const uint16_t count)
{
    Wait_ResetFrame();
    for (uint32_t i = 0; i < count; i++) {
        Wait_VSync();
    }
}
