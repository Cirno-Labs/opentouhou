#pragma once

// Drives th02/stage.c's frame counters to a given value through its own
// public calls, for tests that start mid-stage.

#include "th02/stage.h"

static inline void TestStage_SetFrame(const uint32_t frame)
{
    Stage_RestartFrames();
    for (uint32_t i = 0; i < frame; i++) {
        Stage_AdvanceFrame();
    }
}

static inline void TestStage_CountExtraBossFrames(const uint32_t frames)
{
    for (uint32_t i = 0; i < frames; i++) {
        Stage_CountExtraBossFrame();
    }
}
