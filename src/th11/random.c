#include "th11/random.h"

static RANDOM_STATE m_Random;
static RANDOM_STATE m_EffectRandom;

const RANDOM_STATE *const g_Random = &m_Random;
const RANDOM_STATE *const g_EffectRandom = &m_EffectRandom;

static uint16_t M_Advance(RANDOM_STATE *const state)
{
    const uint16_t value = (uint16_t)((state->seed ^ 0x9630) - 0x6553);
    state->seed = (uint16_t)((value >> 14) + (value << 2));
    return value;
}

void RandomState_Seed(RANDOM_STATE *const state, const uint16_t seed)
{
    state->seed = seed;
    state->generated = 0;
}

void RandomState_RestoreSeed(RANDOM_STATE *const state, const uint16_t seed)
{
    state->seed = seed;
}

void RandomState_ResetGenerated(RANDOM_STATE *const state)
{
    state->generated = 0;
}

uint16_t RandomState_U16(RANDOM_STATE *const state)
{
    state->generated++;
    M_Advance(state);
    return state->seed;
}

uint32_t RandomState_U32(RANDOM_STATE *const state)
{
    state->generated += 2;
    const uint32_t high = M_Advance(state);
    const uint32_t low = M_Advance(state);
    return (high << 16) | low;
}

float RandomState_F32(RANDOM_STATE *const state)
{
    return (float)((float)RandomState_U32(state) * (1.0 / 4294967296.0));
}

float RandomState_F32InRange(RANDOM_STATE *const state, const float range)
{
    return range * RandomState_F32(state);
}

float RandomState_F32Signed(RANDOM_STATE *const state)
{
    return (float)((float)RandomState_U32(state) * (1.0 / 2147483648.0) - 1.0);
}

float RandomState_F32SignedInRange(RANDOM_STATE *const state, const float range)
{
    return range * RandomState_F32Signed(state);
}

void Random_Seed(const uint16_t seed)
{
    RandomState_Seed(&m_Random, seed);
}

void Random_RestoreSeed(const uint16_t seed)
{
    RandomState_RestoreSeed(&m_Random, seed);
}

void Random_ResetGenerated(void)
{
    RandomState_ResetGenerated(&m_Random);
}

uint16_t Random_U16(void)
{
    return RandomState_U16(&m_Random);
}

uint32_t Random_U32(void)
{
    return RandomState_U32(&m_Random);
}

float Random_F32(void)
{
    return RandomState_F32(&m_Random);
}

float Random_F32InRange(const float range)
{
    return RandomState_F32InRange(&m_Random, range);
}

float Random_F32Signed(void)
{
    return RandomState_F32Signed(&m_Random);
}

float Random_F32SignedInRange(const float range)
{
    return RandomState_F32SignedInRange(&m_Random, range);
}

void Random_SeedEffects(const uint16_t seed)
{
    RandomState_Seed(&m_EffectRandom, seed);
}

void Random_RestoreSeedEffects(const uint16_t seed)
{
    RandomState_RestoreSeed(&m_EffectRandom, seed);
}

uint32_t Random_EffectU32(void)
{
    return RandomState_U32(&m_EffectRandom);
}

float Random_EffectF32(void)
{
    return RandomState_F32(&m_EffectRandom);
}

float Random_EffectF32Signed(void)
{
    return RandomState_F32Signed(&m_EffectRandom);
}
