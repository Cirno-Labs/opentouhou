#pragma once

#include <stdint.h>

// Owns the generator that draws all of the gameplay randomness, so
// replays repeat every draw from the seed they store.

typedef struct {
    uint16_t seed;

    // Counts the values generated since the seed was set.
    int32_t generated;
} RANDOM_STATE;

// The calls, each declared as RandomState_<name>, which takes the state
// first, and as Random_<name> on the game's shared state.
//
// Seed sets the seed and restarts the count of generated values;
// RestoreSeed sets it and keeps counting. ResetGenerated restarts the count
// and keeps the seed. U16 advances the generator and returns 16 random bits.
// U32 returns 32 random bits: the first U16 gives the high half. F32 returns
// a float from 0 up to 1, made from one U32, and F32Signed one from -1 up
// to 1. The InRange calls return a value below range, and F32SignedInRange
// one from -range up to range. The integer InRange calls return 0 for a
// range of 0, without advancing the generator.
// clang-format off
#define RANDOM_VOID_CALLS(X)                                              \
    X(void, Seed,           (uint16_t seed), (seed))                      \
    X(void, RestoreSeed,    (uint16_t seed), (seed))                      \
    X(void, ResetGenerated, (),              ())

#define RANDOM_CALLS(X)                                                   \
    X(uint16_t, U16,              (),               ())                   \
    X(uint32_t, U32,              (),               ())                   \
    X(float,    F32,              (),               ())                   \
    X(float,    F32InRange,       (float range),    (range))              \
    X(float,    F32Signed,        (),               ())                   \
    X(float,    F32SignedInRange, (float range),    (range))              \
    X(uint16_t, U16InRange,       (uint16_t range), (range))              \
    X(uint32_t, U32InRange,       (uint32_t range), (range))
// clang-format on

#define RANDOM_WITH_STATE(...) (RANDOM_STATE * state __VA_OPT__(, ) __VA_ARGS__)
#define RANDOM_DECLARE(ret, name, params, args)                                \
    ret RandomState_##name RANDOM_WITH_STATE params;                           \
    ret Random_##name params;

RANDOM_VOID_CALLS(RANDOM_DECLARE)
RANDOM_CALLS(RANDOM_DECLARE)

// The game's shared state, read-only outside this module.
extern const RANDOM_STATE *const g_Random;
