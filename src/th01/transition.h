#pragma once

#include "th01/display/colors.h"
#include "th01/display/video.h"

#include "core/vfs.h"

#define TRANSITION_MASK_COUNT 10

typedef struct {
    uint8_t masks[TRANSITION_MASK_COUNT][8];
} TRANSITION_ASSETS;

// Loads the ten transition masks from ileave_m.bmp.
RESULT Transition_LoadAssets(
    VFS *files, const ALLOCATOR *allocator, TRANSITION_ASSETS **out);

// Steps the saved palette toward target as the diagonal sweeps. Requires
// target, page 1 and assets through completion, allowing synchronous
// completion for zero delay.
bool Transition_BeginDiagonal(
    const COLORS *target, const TRANSITION_ASSETS *assets, uint16_t step_ms,
    uint64_t host_tick);

// Advances the sweep by monotonic 60 Hz host serials, so that 130 delays of
// 40 ms take 312 ticks. A repeated serial does nothing.
bool Transition_Advance(
    const COLORS *target, const TRANSITION_ASSETS *assets, uint64_t host_tick);

void Transition_Init(void);
