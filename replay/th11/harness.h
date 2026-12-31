#pragma once

#include "replay/harness/game.h"
#include "replay/th11/fields.h"

// Describes th11 to the harness: its button word and the state columns
// of fields.h.

// Names the frame clock, whose readings a case records.
#define TH11_CLOCK_FRAME 1

#define M_COLUMN(name, kind) TH11_COLUMN_##name,
enum { TH11_COLUMNS(M_COLUMN) TH11_COLUMN_COUNT };
#undef M_COLUMN
#define M_START(name, kind) TH11_START_##name,
enum { TH11_START_FIELDS(M_START) TH11_START_COUNT };
#undef M_START

// The seeds that a case's [start] gives the RNGs at the title's start.
// Each is 16-bit; higher bits are dropped.
typedef struct {
    uint16_t rng_seed;
    uint16_t effect_rng_seed;
} TH11_START;

extern const HARNESS_GAME g_Th11Harness;

// Returns the seeds that starts set, with 0 for each that they leave out.
TH11_START Th11_Start(const START_VALUE *starts, size_t count);

// Returns 0 until ready; after that, calls read once and returns its word.
uint32_t Th11_ReadButtons(bool ready, uint32_t (*read)(void));
