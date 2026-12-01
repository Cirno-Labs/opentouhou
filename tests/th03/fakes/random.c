#include "tests/th03/fakes/random.h"

#include "pc98/zun/master_rng.h"

#include <string.h>

RANDOM_STATE fake_Random;
const RANDOM_STATE *const g_Random = &fake_Random;

void Random_Reset(void)
{
    memset(&fake_Random, 0, sizeof(fake_Random));
    fake_Random.seed = 1;
}

void Random_Seed(const uint32_t seed)
{
    fake_Random.seed = seed;
}

uint16_t Random_U15(void)
{
    return MasterRng_Next(&fake_Random.seed);
}

void Random_Fill(void)
{
    for (int32_t i = RANDOM_RING_SIZE - 1; i >= 0; i--) {
        fake_Random.ring[i] = (uint8_t)Random_U15();
    }
}

uint16_t Random_RingU16(void)
{
    const uint8_t at = fake_Random.cursor;
    fake_Random.cursor = (uint8_t)(at + 1u);
    const uint8_t high =
        at == 255 ? fake_Random.cursor : fake_Random.ring[at + 1];
    return (uint16_t)(fake_Random.ring[at] | (uint16_t)high << 8);
}
