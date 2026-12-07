#pragma once

// The random generator of the games: master.lib's generator and a 256-byte
// ring of its bytes read through a cursor, refilled from a seed. A game may
// read only the generator. Reads keep the original's quirks at the end of the
// ring and in ranges.

#include "core/base/types.h"

#define RANDOM_RING_SIZE 256

typedef struct {
    uint32_t seed;
    uint8_t ring[RANDOM_RING_SIZE];
    uint8_t cursor;
} RANDOM_STATE;

extern const RANDOM_STATE *const g_Random;

// The byte that the original keeps right after the ring, which the ring's
// last word takes as its high byte.
typedef enum {
    // Zero.
    RANDOM_RING_END_ZERO,
    // The cursor, so 255.
    RANDOM_RING_END_CURSOR,
} RANDOM_RING_END;

// The order in which Random_Fill writes the ring.
typedef enum {
    RANDOM_FILL_FORWARD,
    RANDOM_FILL_BACKWARD,
} RANDOM_FILL_ORDER;

// Sets the game's ring end, which Random_Reset keeps; RANDOM_RING_END_ZERO
// until it is called.
void Random_Init(RANDOM_RING_END end);

// Clears the ring and cursor and restores seed 1.
void Random_Reset(void);

// Keeps the ring and cursor when reseeding.
void Random_Seed(uint32_t seed);
uint16_t Random_U15(void);

// Fills the ring with low generator bytes in order, from the first byte to
// the last or back, without resetting its cursor.
void Random_Fill(RANDOM_FILL_ORDER order);

// Moves the cursor back to the ring's first byte.
void Random_Rewind(void);
uint8_t Random_RingU8(void);
uint8_t Random_RingU8And(uint8_t mask);

// Returns the ring word at the cursor and advances one byte; as in retail,
// the last word's high byte is the ring end instead of wrapping.
uint16_t Random_RingU16(void);

// Returns a ring value in minimum..maximum; as in retail, equal bounds give
// the raw value and descending ones wrap.
uint8_t Random_RingU8Range(uint8_t minimum, uint8_t maximum);
uint16_t Random_RingU16Range(uint16_t minimum, uint16_t maximum);
