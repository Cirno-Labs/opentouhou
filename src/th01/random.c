#include "th01/random.h"

#include "pc98/zun/master_rng.h"

static RANDOM_STATE m_Random;

const RANDOM_STATE *const g_Random = &m_Random;

void Random_Seed(const uint32_t seed)
{
    m_Random.seed = seed;
}

uint16_t Random_U15(void)
{
    return MasterRng_Next(&m_Random.seed);
}
