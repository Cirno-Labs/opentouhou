#include "tests/pc98/fakes/zun/random.h"

#include "pc98/zun/master_rng.h"

#include <string.h>

static RANDOM_RING_END m_RingEnd;

RANDOM_STATE fake_Random;
const RANDOM_STATE *const g_Random = &fake_Random;

void Random_Init(const RANDOM_RING_END end)
{
    m_RingEnd = end;
}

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
    for (size_t i = 0; i < RANDOM_RING_SIZE; i++) {
        fake_Random.ring[i] = (uint8_t)Random_U15();
    }
}

void Random_FillBackward(void)
{
    for (size_t i = RANDOM_RING_SIZE; i-- > 0;) {
        fake_Random.ring[i] = (uint8_t)Random_U15();
    }
}

void Random_Rewind(void)
{
    fake_Random.cursor = 0;
}

uint8_t Random_RingU8(void)
{
    const uint8_t cursor = fake_Random.cursor++;
    return fake_Random.ring[cursor];
}

uint8_t Random_RingU8And(const uint8_t mask)
{
    return Random_RingU8() & mask;
}

uint16_t Random_RingU16(void)
{
    const uint8_t cursor = fake_Random.cursor++;
    uint16_t high = 0;
    if (cursor != 255) {
        high = fake_Random.ring[cursor + 1];
    } else if (m_RingEnd == RANDOM_RING_END_CURSOR) {
        high = cursor;
    }
    return (uint16_t)(fake_Random.ring[cursor] | (high << 8));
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
