#pragma once

// The original's DOS heap during gameplay, by size only: every allocation
// retail makes, so that a page copy fails where retail's would.

#include "th02/assets/sprites.h"

#include "core/base/result.h"

// Lays out the run's allocations; Heap_Shutdown ends it.
void Heap_Begin(
    const GAMEPLAY_ASSETS *assets, const BOMB_ASSETS *bomb, bool demo);

// Replaces the previous stage's allocations; a no-op outside a run.
void Heap_LoadStage(const STAGE_ASSETS *stage, const PATTERN_BANK *patterns);

void Heap_Shutdown(void);

// Frees slots 128 and up and reallocates them for patterns, as retail's
// stage-local pattern bank does; a no-op outside a run.
void Heap_SelectPatterns(const PATTERN_BANK *patterns);

// Copies the other page through 32000 scratch bytes; fails, changing
// nothing, when they are not free.
RESULT Heap_CopyPage(uint8_t destination);
