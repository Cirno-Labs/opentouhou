#pragma once

#include "th04/session.h"

#include "core/base/result.h"

// Stores little-endian decimal bytes. Digit zero counts continues; digit
// one counts tens of points. The highest byte retains unnormalized carries.
typedef struct {
    uint8_t digits[8];
    uint8_t high_score[8];
} SCORE;

typedef enum {
    SCORE_EXTEND_NONE,
    SCORE_EXTEND_REACHED,
} SCORE_EXTEND_RESULT;

extern const SCORE *const g_Score;

// Starts fresh MAIN score state and loads the high score for rank 0..4.
// Requires the MAIN save-store process. Retains save/RNG side effects on
// failure and permits End; updates require a successful Begin.
RESULT Score_Begin(CHARACTER character, uint8_t rank);

// Discards pending points without draining them. Stage changes retain
// score state; only process replacement ends it.
void Score_End(void);

// Increments the continues digit and clears points, pending deltas and
// extend/record flags. Preserves the high score and scratch digits.
void Score_Continue(void);

// Disables further score extends at the all-clear award point.
void Score_DisableExtends(void);

// Queues ten-point units with DWORD wrap.
void Score_Add(uint32_t points);

// Queues the selected rank's graze reward.
void Score_AddGraze(void);

// Drains one frame's pending points and draws both scores. Returns REACHED
// after raising performance and consuming one extend threshold, even at
// the life cap. For lives at most 99, gameplay must immediately increment
// lives, raise bullet-clear time to at least 20 frames, draw lives, show
// Extend, then queue effect 7. Delta zero returns NONE before drawing or
// checking thresholds. Never flushes stage residue.
SCORE_EXTEND_RESULT Score_UpdateAndDraw(void);
