#include "stg/random.h"

static RANDOM_STATE m_Random;
const RANDOM_STATE *const g_Random = &m_Random;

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
    const uint16_t a = (uint16_t)((state->seed ^ 0x9630) - 0x6553);
    state->seed = (uint16_t)(((a & 0xc000) >> 14) + (uint16_t)(a * 4));
    state->generated++;
    return state->seed;
}

uint32_t RandomState_U32(RANDOM_STATE *const state)
{
    const uint32_t hi = RandomState_U16(state);
    const uint32_t lo = RandomState_U16(state);
    return (hi << 16) | lo;
}

float RandomState_F32(RANDOM_STATE *const state)
{
    return (float)RandomState_U32(state) / 4294967296.0f;
}

float RandomState_F32InRange(RANDOM_STATE *const state, const float range)
{
    return RandomState_F32(state) * range;
}

float RandomState_F32Signed(RANDOM_STATE *const state)
{
    return (float)RandomState_U32(state) / 2147483648.0f - 1.0f;
}

float RandomState_F32SignedInRange(RANDOM_STATE *const state, const float range)
{
    return RandomState_F32Signed(state) * range;
}

uint16_t RandomState_U16InRange(RANDOM_STATE *const state, const uint16_t range)
{
    return range != 0 ? RandomState_U16(state) % range : 0;
}

uint32_t RandomState_U32InRange(RANDOM_STATE *const state, const uint32_t range)
{
    return range != 0 ? RandomState_U32(state) % range : 0;
}

#define RANDOM_ON_SHARED(...) (&m_Random __VA_OPT__(, ) __VA_ARGS__)
#define RANDOM_DEFINE_VOID(ret, name, params, args)                            \
    ret Random_##name params                                                   \
    {                                                                          \
        RandomState_##name RANDOM_ON_SHARED args;                              \
    }
#define RANDOM_DEFINE(ret, name, params, args)                                 \
    ret Random_##name params                                                   \
    {                                                                          \
        return RandomState_##name RANDOM_ON_SHARED args;                       \
    }

RANDOM_VOID_CALLS(RANDOM_DEFINE_VOID)
RANDOM_CALLS(RANDOM_DEFINE)
