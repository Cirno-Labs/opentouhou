#pragma once

// Generates the process-local LCG and overlapping words from its byte ring.
// A refill clears the cursor. The word at index 255 has high byte 0xff.

#include "core/base/types.h"

#define RANDOM_RING_SIZE 256

typedef struct {
    uint32_t seed;
    uint8_t ring[RANDOM_RING_SIZE];
    uint8_t cursor;
} RANDOM_STATE;

extern const RANDOM_STATE *const g_Random;

void Random_Reset(void);

// Changes the process seed without changing the existing ring.
void Random_Seed(uint32_t seed);
uint16_t Random_Next(void);
void Random_Fill(void);
uint16_t Random_NextRing(void);
