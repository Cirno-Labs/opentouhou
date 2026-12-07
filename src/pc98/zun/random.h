#pragma once

// The random generator of the games: master.lib's generator and a 256-byte
// ring of its bytes read through a cursor, refilled from a seed. A game may
// read only the generator. Reads keep the original's quirks at the end of the
// ring and in ranges.
//
// RandomState_* run on a state of the caller's own; a state that only
// seeds and reads the generator never touches its ring, so it needs no
// Init. Random_* run the same functions on the game's shared state.

#include "core/base/types.h"

#define RANDOM_RING_SIZE 256

// The byte that the original keeps right after the ring, which the ring's
// last word takes as its high byte.
typedef enum {
    // Zero.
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

// The calls, each declared as RandomState_<name>, which takes the state
// first, and as Random_<name> on the game's shared state.
//
// Init sets the ring end, which Reset keeps; RANDOM_RING_END_ZERO in a
// zeroed state. Reset clears the ring and cursor and restores seed 1. Seed
// keeps the ring and cursor. U15 advances master.lib's generator and returns
// the upper 15 bits of the new seed; seed 1 is the original's start. Fill
// fills the ring with low generator bytes in order, from the first byte to
// the last or back, without resetting its cursor. Rewind moves the cursor
// back to the ring's first byte. RingU16 returns the ring word at the cursor
// and advances one byte; as in retail, the last word's high byte is the ring
// end instead of wrapping. The ranges return a ring value in
// minimum..maximum; as in retail, equal bounds give the raw value and
// descending ones wrap.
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
