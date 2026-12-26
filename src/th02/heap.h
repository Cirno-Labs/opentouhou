#pragma once

// The original's DOS heap during gameplay, by size only: every allocation
// retail makes, so that a page copy fails where retail's would.

#include "th02/assets/loaders/gameplay.h"

#include "core/base/result.h"

// Lays out the run's allocations; Heap_End ends it.
void Heap_Begin(
    const GAMEPLAY_ASSETS *assets, const BOMB_ASSETS *bomb, bool demo);

// Replaces the previous stage's allocations; a no-op outside a run.
void Heap_LoadStage(const STAGE_ASSETS *stage, const PATTERN_BANK *patterns);

void Heap_End(void);

// Frees and reallocates slots 128 and up for patterns; a no-op outside a run.
void Heap_SelectPatterns(const PATTERN_BANK *patterns);

// Copies the other page via 32000 scratch bytes; fails unchanged without them.
RESULT Heap_CopyPage(uint8_t destination);
