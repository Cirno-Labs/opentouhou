#pragma once

#include "replay/harness/game.h"
#include "replay/th11/fields.h"

// Describes TH11's physical button word and implemented foundation state.
// Seed starts retain the original generators' sixteen-bit width.

// Identifies sampled frame time in case clock metadata.
#define TH11_CLOCK_FRAME 1

#define M_COLUMN(name, kind) TH11_COLUMN_##name,
enum { TH11_COLUMNS(M_COLUMN) TH11_COLUMN_COUNT };
#undef M_COLUMN
#define M_START(name, kind) TH11_START_##name,
enum { TH11_START_FIELDS(M_START) TH11_START_COUNT };
#undef M_START

typedef struct {
    uint16_t rng_seed;
    uint16_t effect_rng_seed;
} TH11_START;

extern const HARNESS_GAME g_Th11Harness;

// Returns the requested seeds, with zero for each omitted seed.
TH11_START Th11_Start(const START_VALUE *starts, size_t count);

// Returns neutral input until ready. Reads buttons once after readiness.
uint32_t Th11_ReadButtons(bool ready, uint32_t (*read)(void));
