#pragma once

#include "th01/display/colors.h"
#include "th01/display/interleave.h"

// Steps the saved palette toward target as the diagonal sweeps. Requires
// target, page 1 and assets through completion, allowing synchronous
// completion for zero delay.
bool Transition_BeginDiagonal(
    const COLORS *target, const INTERLEAVE_ASSETS *assets, uint16_t step_ms,
    uint64_t host_tick);

// Advances the sweep by monotonic 60 Hz host serials, so that 130 delays of
// 40 ms take 312 ticks. A repeated serial does nothing.
bool Transition_Advance(
    const COLORS *target, const INTERLEAVE_ASSETS *assets, uint64_t host_tick);

void Transition_Init(void);
