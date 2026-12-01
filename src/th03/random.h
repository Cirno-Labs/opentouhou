#pragma once

// Generates TH03's LCG values and backward-filled byte ring. Refills keep
// the cursor; a word at index 255 reads the incremented cursor as its high
// byte.

#include "core/base/types.h"

#define RANDOM_RING_SIZE 256

typedef struct {
    uint32_t seed;
    uint8_t ring[RANDOM_RING_SIZE];
    uint8_t cursor;
} RANDOM_STATE;

extern const RANDOM_STATE *const g_Random;

// Clears the ring and cursor and restores seed 1.
void Random_Reset(void);

// Keeps the ring and cursor when reseeding.
void Random_Seed(uint32_t seed);
uint16_t Random_U15(void);
void Random_Fill(void);
uint16_t Random_RingU16(void);
