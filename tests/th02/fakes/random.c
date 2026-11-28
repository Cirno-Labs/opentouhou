#include "tests/th02/fakes/random.h"

#include "pc98/zun/master_rng.h"

#include <string.h>

RANDOM_STATE fake_Rng;
const RANDOM_STATE *const g_Random = &fake_Rng;

void Random_Reset(void)
{
    memset(&fake_Rng, 0, sizeof(fake_Rng));
    fake_Rng.seed = 1;
}

void Random_Seed(const uint32_t seed)
{
    fake_Rng.seed = seed;
}

uint16_t Random_U15(void)
{
    return MasterRng_Next(&fake_Rng.seed);
}

void Random_Fill(void)
{
    for (size_t i = 0; i < RANDOM_RING_SIZE; i++) {
        fake_Rng.ring[i] = (uint8_t)Random_U15();
    }
}

uint8_t Random_RingU8(void)
{
    const uint8_t cursor = fake_Rng.cursor++;
    return fake_Rng.ring[cursor];
}

uint8_t Random_RingU8And(const uint8_t mask)
{
    return Random_RingU8() & mask;
}

uint16_t Random_RingU16(void)
{
    const uint8_t cursor = fake_Rng.cursor++;
    const uint16_t high = cursor == 255 ? 0 : fake_Rng.ring[cursor + 1];
    return (uint16_t)(fake_Rng.ring[cursor] | (high << 8));
}

uint8_t Random_RingU8Range(const uint8_t minimum, const uint8_t maximum)
{
    const int32_t width = (int32_t)maximum - minimum;
    const uint8_t next = Random_RingU8();
    return (uint8_t)(minimum + (width != 0 ? next % width : next));
}

uint16_t Random_RingU16Range(const uint16_t minimum, const uint16_t maximum)
{
    const uint16_t width = (uint16_t)(maximum - minimum);
    const uint16_t next = Random_RingU16();
    return (uint16_t)(minimum + (width != 0 ? next % width : next));
}
