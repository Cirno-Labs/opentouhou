#pragma once

// The gameplay random generator: master.lib's LCG. The world reset seeds
// it from the session's frame_rand.

#include "core/base/types.h"

typedef struct {
    uint32_t seed;
} RANDOM_STATE;

extern const RANDOM_STATE *const g_Random;

void Random_Seed(uint32_t seed);

// Advances the generator and returns its upper 15 bits.
uint16_t Random_U15(void);
