#pragma once

// Generates TH03's LCG values and backward-filled byte ring. Refills keep
// the cursor; a word at index 255 reads the incremented cursor as its high
// byte.

#include "core/base/types.h"

typedef struct {
    uint32_t seed;
    uint8_t bytes[256];
    uint8_t cursor;
} RANDOM;

void Random_Init(RANDOM *random, uint32_t seed);
void Random_Seed(RANDOM *random, uint32_t seed);
uint16_t Random_U15(RANDOM *random);
void Random_Fill(RANDOM *random);
uint16_t Random_RingU16(RANDOM *random);
