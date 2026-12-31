#pragma once

#include <stdint.h>

// Holds the gameplay and effect random generators. Gameplay draws from
// the first and replays record its seed; effects draw from the second.

typedef struct {
    uint16_t seed;
    // Counts the values drawn since the last seed.
    uint32_t generated;
} RANDOM_STATE;

extern const RANDOM_STATE *const g_Random;
extern const RANDOM_STATE *const g_EffectRandom;

// Seeds state and clears its draw count.
void RandomState_Seed(RANDOM_STATE *state, uint16_t seed);

// Changes the seed without clearing its draw count.
void RandomState_RestoreSeed(RANDOM_STATE *state, uint16_t seed);

void RandomState_ResetGenerated(RANDOM_STATE *state);

// Advances once and returns the new seed.
uint16_t RandomState_U16(RANDOM_STATE *state);

// Advances twice and returns the two values each step computes before it
// rotates the seed, the first in the high half.
uint32_t RandomState_U32(RANDOM_STATE *state);

// Returns a value from 0 up to 1.
float RandomState_F32(RANDOM_STATE *state);
float RandomState_F32InRange(RANDOM_STATE *state, float range);

// Returns a value from -1 up to 1.
float RandomState_F32Signed(RANDOM_STATE *state);
float RandomState_F32SignedInRange(RANDOM_STATE *state, float range);

void Random_Seed(uint16_t seed);
void Random_RestoreSeed(uint16_t seed);
void Random_ResetGenerated(void);
uint16_t Random_U16(void);
uint32_t Random_U32(void);
float Random_F32(void);
float Random_F32InRange(float range);
float Random_F32Signed(void);
float Random_F32SignedInRange(float range);
void Random_SeedEffects(uint16_t seed);

// Changes the effect seed without clearing its draw count.
void Random_RestoreSeedEffects(uint16_t seed);

// Returns the next 32-bit value of the effect generator.
uint32_t Random_EffectU32(void);

// Returns a value from 0 up to 1 from the effect generator.
float Random_EffectF32(void);

// Returns a value from -1 up to 1 from the effect generator.
float Random_EffectF32Signed(void);
