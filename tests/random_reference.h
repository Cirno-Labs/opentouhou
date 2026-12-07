#pragma once

#include "stg/random.h"

#include <stdint.h>

// Repeats the stg/random arithmetic on a copy of the generator, so a test
// can predict the gameplay draws without making them.

static inline void RandomReference_SetSeed(
    RANDOM_STATE *const random, const uint16_t seed)
{
    random->seed = seed;
    random->generated = 0;
}

static inline uint16_t RandomReference_U16(RANDOM_STATE *const random)
{
    const uint16_t a = (uint16_t)((random->seed ^ 0x9630) - 0x6553);
    random->seed = (uint16_t)(((a & 0xc000) >> 14) + (uint16_t)(a * 4));
    random->generated++;
    return random->seed;
}

static inline uint32_t RandomReference_U32(RANDOM_STATE *const random)
{
    const uint32_t hi = RandomReference_U16(random);
    const uint32_t lo = RandomReference_U16(random);
    return (hi << 16) | lo;
}

static inline float RandomReference_F32(RANDOM_STATE *const random)
{
    return (float)RandomReference_U32(random) / 4294967296.0f;
}

static inline float RandomReference_F32InRange(
    RANDOM_STATE *const random, const float range)
{
    return RandomReference_F32(random) * range;
}

static inline uint16_t RandomReference_U16InRange(
    RANDOM_STATE *const random, const uint16_t range)
{
    return range != 0 ? RandomReference_U16(random) % range : 0;
}

static inline uint32_t RandomReference_U32InRange(
    RANDOM_STATE *const random, const uint32_t range)
{
    return range != 0 ? RandomReference_U32(random) % range : 0;
}
