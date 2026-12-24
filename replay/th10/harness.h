#pragma once

#include "replay/harness/game.h"
#include "replay/th10/fields.h"

#include "core/base/result.h"

// Describes th10 to the harness: its button word and the state columns
// of fields.h.

#define TH10_COLUMN_ENUM(name, kind) TH10_COLUMN_##name,
enum { TH10_COLUMNS(TH10_COLUMN_ENUM) TH10_COLUMN_COUNT };
#undef TH10_COLUMN_ENUM

#define TH10_START_ENUM(name, kind) TH10_START_##name,
enum { TH10_START_FIELDS(TH10_START_ENUM) TH10_START_COUNT };
#undef TH10_START_ENUM

// Counts the replay slots that stage_states can name.
#define TH10_STAGE_STATES_SLOTS 25

// The seeds that a case's [start] gives the RNGs at the title's start, and
// the replay slot whose stage records a live run takes, or 0.
typedef struct {
    uint16_t rng_seed;
    uint16_t effect_rng_seed;
    uint32_t stage_states;
} TH10_START;

// Gives id "th10", version "1.00a", 60 frames per second and the 640 by
// 480 screen.
extern const HARNESS_GAME g_Th10Harness;

// Returns the seeds that starts set, as Driver_Starts gives them, with 0
// for each that they leave out.
TH10_START Th10_Start(const START_VALUE *starts, size_t count);

// Writes to name, of size bytes, the file name of start's stage_states
// slot in the replay folder, such as th10_01.rpy. Fails without a slot or
// with one past TH10_STAGE_STATES_SLOTS.
RESULT Th10_StageStatesName(const TH10_START *start, char *name, size_t size);
