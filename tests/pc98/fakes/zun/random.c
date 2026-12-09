#include "tests/pc98/fakes/zun/random.h"

#include "pc98/zun/random.h"

static RANDOM_STATE m_Random;
const RANDOM_STATE *const g_Random = &m_Random;

void FakeRandom_Set(const RANDOM_STATE *const state)
{
    m_Random = *state;
}

void RandomState_Init(RANDOM_STATE *const state, const RANDOM_RING_END end)
{
    state->ring_end = end;
}

void RandomState_Reset(RANDOM_STATE *const state)
{
    const RANDOM_RING_END end = state->ring_end;
    *state = (RANDOM_STATE) { .seed = 1, .ring_end = end };
}

void RandomState_Seed(RANDOM_STATE *const state, const uint32_t seed)
{
    state->seed = seed;
}

uint16_t RandomState_U15(RANDOM_STATE *const state)
{
    state->seed = state->seed * UINT32_C(0x015a4e35) + 1;
    return (uint16_t)((state->seed >> 16) & 0x7fff);
}

void RandomState_Fill(RANDOM_STATE *const state, const RANDOM_FILL_ORDER order)
{
    for (size_t i = 0; i < RANDOM_RING_SIZE; i++) {
        const size_t at =
            order == RANDOM_FILL_FORWARD ? i : RANDOM_RING_SIZE - 1 - i;
        state->ring[at] = (uint8_t)RandomState_U15(state);
    }
}

void RandomState_Rewind(RANDOM_STATE *const state)
{
    state->cursor = 0;
}

uint8_t RandomState_RingU8(RANDOM_STATE *const state)
{
    const uint8_t cursor = state->cursor++;
    return state->ring[cursor];
}

uint8_t RandomState_RingU8And(RANDOM_STATE *const state, const uint8_t mask)
{
    return RandomState_RingU8(state) & mask;
}

uint16_t RandomState_RingU16(RANDOM_STATE *const state)
{
    const uint8_t cursor = state->cursor++;
    uint16_t high = 0;
    if (cursor != 255) {
        high = state->ring[cursor + 1];
    } else if (state->ring_end == RANDOM_RING_END_CURSOR) {
        high = cursor;
    }
    return (uint16_t)(state->ring[cursor] | (high << 8));
}

uint8_t RandomState_RingU8Range(
    RANDOM_STATE *const state, const uint8_t minimum, const uint8_t maximum)
{
    const int32_t width = (int32_t)maximum - minimum;
    const uint8_t next = RandomState_RingU8(state);
    return (uint8_t)(minimum + (width != 0 ? next % width : next));
}

uint16_t RandomState_RingU16Range(
    RANDOM_STATE *const state, const uint16_t minimum, const uint16_t maximum)
{
    const uint16_t width = (uint16_t)(maximum - minimum);
    const uint16_t next = RandomState_RingU16(state);
    return (uint16_t)(minimum + (width != 0 ? next % width : next));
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
