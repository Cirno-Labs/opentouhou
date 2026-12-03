#include "stg/random.h"

static RANDOM m_Random;
const RANDOM *const g_Random = &m_Random;

void Random_SetSeed(const uint16_t seed)
{
    m_Random.seed = seed;
    m_Random.generated = 0;
}

void Random_RestoreSeed(const uint16_t seed)
{
    m_Random.seed = seed;
}

void Random_ResetGenerated(void)
{
    m_Random.generated = 0;
}

uint16_t Random_U16(void)
{
    const uint16_t a = (uint16_t)((m_Random.seed ^ 0x9630) - 0x6553);
    m_Random.seed = (uint16_t)(((a & 0xc000) >> 14) + (uint16_t)(a * 4));
    m_Random.generated++;
    return m_Random.seed;
}

uint32_t Random_U32(void)
{
    const uint32_t hi = Random_U16();
    const uint32_t lo = Random_U16();
    return (hi << 16) | lo;
}

float Random_F32(void)
{
    return (float)Random_U32() / 4294967296.0f;
}

float Random_F32InRange(const float range)
{
    return Random_F32() * range;
}

uint16_t Random_U16InRange(const uint16_t range)
{
    return range != 0 ? Random_U16() % range : 0;
}

uint32_t Random_U32InRange(const uint32_t range)
{
    return range != 0 ? Random_U32() % range : 0;
}
