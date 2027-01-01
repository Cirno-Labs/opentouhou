#pragma once

#include "replay/harness/game.h"
#include "replay/th11/fields.h"

#include "core/base/result.h"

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

// Counts the replay slots that stage_states can name.
#define TH11_STAGE_STATES_SLOTS 25

// The start fields of a case, as fields.h describes them.
typedef struct {
    // The seeds that the RNGs take at the title's start. Each is 16-bit;
    // higher bits are dropped.
    uint16_t rng_seed;
    uint16_t effect_rng_seed;
    // The replay slot whose stage records a live run takes, or 0.
    uint32_t stage_states;
    // The continues that a live run holds from each stage's first calc
    // on, or 0 to leave its own.
    uint32_t continues;
} TH11_START;

extern const HARNESS_GAME g_Th11Harness;

// Returns the fields that starts set, with 0 for each that they leave out.
TH11_START Th11_Start(const START_VALUE *starts, size_t count);

// Writes to name, of size bytes, the file name of start's stage_states
// slot in the replay folder, such as th11_01.rpy. Fails without a slot or
// with one past TH11_STAGE_STATES_SLOTS.
RESULT Th11_StageStatesName(const TH11_START *start, char *name, size_t size);

// Returns 0 until ready; after that, calls read once and returns its word.
uint32_t Th11_ReadButtons(bool ready, uint32_t (*read)(void));
