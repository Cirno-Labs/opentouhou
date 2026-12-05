#pragma once

#include "th01/assets/loaders/gameplay.h"

// Creates complete, synthetic assets for public construction and lifecycle
// tests, with the boss assets loaded from files that it writes into the
// test directory "bosses". All bytes belong to allocator.
GAMEPLAY_ASSETS *Th01TestAssets_Create(const ALLOCATOR *allocator);
