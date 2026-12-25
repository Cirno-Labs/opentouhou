#pragma once

// The random generator of the games: master.lib's generator and a 256-byte
// ring of its bytes read through a cursor, refilled from a seed. A game may
// read only the generator.

#include "core/base/types.h"

#define RANDOM_RING_SIZE 256

// The byte after the ring, which the last ring word reads as its high byte.
typedef enum {
    RANDOM_RING_END_ZERO,
    // The cursor, so 255.
    RANDOM_RING_END_CURSOR,
} RANDOM_RING_END;

// The order in which RandomState_Fill writes the ring.
typedef enum {
    RANDOM_FILL_FORWARD,
    RANDOM_FILL_BACKWARD,
} RANDOM_FILL_ORDER;

typedef struct {
    uint32_t seed;
    uint8_t ring[RANDOM_RING_SIZE];
    uint8_t cursor;
    RANDOM_RING_END ring_end;
} RANDOM_STATE;

// Each call exists as RandomState_<name>, taking the state first, and as
// Random_<name> on g_Random. A zeroed state has RANDOM_RING_END_ZERO. Reset
// keeps the ring end and restores seed 1. U15 returns the upper 15 bits of
// the new seed. RingU16 reads the word at the cursor and advances one byte.
// As in retail, the range calls return the raw value for equal bounds and
// wrap descending ones.
// clang-format off
#define RANDOM_VOID_CALLS(X)                                              \
    X(void, Init,   (RANDOM_RING_END end),         (end))                 \
    X(void, Reset,  (),                            ())                    \
    X(void, Seed,   (uint32_t seed),               (seed))                \
    X(void, Fill,   (RANDOM_FILL_ORDER order),     (order))               \
    X(void, Rewind, (),                            ())

#define RANDOM_CALLS(X)                                                   \
    X(uint16_t, U15,          (),                               ())       \
    X(uint8_t,  RingU8,       (),                               ())       \
    X(uint8_t,  RingU8And,    (uint8_t mask),                   (mask))   \
    X(uint16_t, RingU16,      (),                               ())       \
    X(uint8_t,  RingU8Range,  (uint8_t minimum, uint8_t maximum),         \
        (minimum, maximum))                                               \
    X(uint16_t, RingU16Range, (uint16_t minimum, uint16_t maximum),       \
        (minimum, maximum))
// clang-format on

#define RANDOM_WITH_STATE(...) (RANDOM_STATE * state __VA_OPT__(, ) __VA_ARGS__)
#define RANDOM_DECLARE(ret, name, params, args)                                \
    ret RandomState_##name RANDOM_WITH_STATE params;                           \
    ret Random_##name params;

RANDOM_VOID_CALLS(RANDOM_DECLARE)
RANDOM_CALLS(RANDOM_DECLARE)

// The game's shared state, read-only outside this module.
extern const RANDOM_STATE *const g_Random;
