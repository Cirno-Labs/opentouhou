#include "th03/random.h"

#include "pc98/zun/master_rng.h"

#include <string.h>

static RANDOM_STATE m_Random;
const RANDOM_STATE *const g_Random = &m_Random;

void Random_Reset(void)
{
    memset(&m_Random, 0, sizeof(m_Random));
    m_Random.seed = 1;
}

void Random_Seed(const uint32_t seed)
{
    m_Random.seed = seed;
}

uint16_t Random_U15(void)
{
    return MasterRng_Next(&m_Random.seed);
}

void Random_Fill(void)
{
    for (int32_t i = RANDOM_RING_SIZE - 1; i >= 0; i--) {
        m_Random.ring[i] = (uint8_t)Random_U15();
    }
}

uint16_t Random_RingU16(void)
{
    const uint8_t at = m_Random.cursor;
    m_Random.cursor = (uint8_t)(at + 1u);
    const uint8_t high = at == 255 ? m_Random.cursor : m_Random.ring[at + 1];
    return (uint16_t)(m_Random.ring[at] | (uint16_t)high << 8);
}
