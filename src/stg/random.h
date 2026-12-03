#pragma once

#include <stdint.h>

// Owns the generator that draws all of the gameplay randomness, so
// replays repeat every draw from the seed they store.

typedef struct {
    uint16_t seed;
    // Counts the values generated since the seed was set.
    int32_t generated;
} RANDOM;

// Shows the game's one gameplay generator.
extern const RANDOM *const g_Random;

// Sets the seed and restarts the count of generated values.
void Random_SetSeed(uint16_t seed);

// Sets the seed and keeps counting generated values.
void Random_RestoreSeed(uint16_t seed);

// Restarts the count of generated values and keeps the seed.
void Random_ResetGenerated(void);

// Advances the generator and returns 16 random bits.
uint16_t Random_U16(void);

// Returns 32 random bits: the first Random_U16 gives the high half.
uint32_t Random_U32(void);

// Returns a float from 0 up to 1, made from one Random_U32.
float Random_F32(void);
float Random_F32InRange(float range);

// Returns a value below range. A range of 0 returns 0 and does not
// advance the generator.
uint16_t Random_U16InRange(uint16_t range);
uint32_t Random_U32InRange(uint32_t range);
