#pragma once

#include "core/base/types.h"

// Times the PC-98's 24 kHz-mode VSync against the host's 60 Hz tick
// rate, since the two never line up evenly.

typedef struct {
    uint32_t phase;
} VSYNC_CLOCK;

// Holds the edge serial at which a wait for the next VSync began.
typedef struct {
    uint64_t edge;
} VSYNC_WAIT;

// Captures edges, the game's count of VSync edges so far.
void VSyncWait_Begin(VSYNC_WAIT *wait, uint64_t edges);

// Reports whether edges has moved since VSyncWait_Begin.
bool VSyncWait_IsReady(const VSYNC_WAIT *wait, uint64_t edges);

// Advances by one 60 Hz host tick. Returns true when a VSync of the 24 kHz
// mode (56.42 Hz) falls due. A zeroed clock first fires on tick two. Keep
// the clock across scenes.
bool VSync_Advance(VSYNC_CLOCK *clock);
