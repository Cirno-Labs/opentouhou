#include "th03/random.h"

#include "pc98/zun/master_rng.h"

#include <string.h>

void Random_Init(RANDOM *const random, const uint32_t seed)
{
    memset(random, 0, sizeof(*random));
    random->seed = seed;
}

void Random_Seed(RANDOM *const random, const uint32_t seed)
{
    random->seed = seed;
}

uint16_t Random_U15(RANDOM *const random)
{
    return MasterRng_Next(&random->seed);
}

void Random_Fill(RANDOM *const random)
{
    for (int32_t i = 255; i >= 0; i--) {
        random->bytes[i] = (uint8_t)Random_U15(random);
    }
}

uint16_t Random_RingU16(RANDOM *const random)
{
    const uint8_t at = random->cursor;
    random->cursor = (uint8_t)(at + 1u);
    const uint8_t high = at == 255 ? random->cursor : random->bytes[at + 1];
    return (uint16_t)(random->bytes[at] | (uint16_t)high << 8);
}
