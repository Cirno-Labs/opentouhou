#pragma once

#include "th01/display/interleave.h"
#include "th01/display/palette.h"

// Steps the saved palette toward target as the diagonal sweeps. Requires
// target, page 1 and assets through completion, allowing synchronous
// completion for zero delay.
bool Transition_BeginDiagonal(
    const PALETTE *target, const INTERLEAVE_ASSETS *assets, uint16_t step_ms,
    uint64_t host_tick);

// Uses monotonic 60 Hz host serials and fractional credit so 130 delays of
// 40 ms finish after 312 ticks, with repeated serials inert.
bool Transition_Advance(
    const PALETTE *target, const INTERLEAVE_ASSETS *assets, uint64_t host_tick);

void Transition_Init(void);
