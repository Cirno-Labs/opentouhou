#pragma once

#include "th05/session.h"

#include "core/base/result.h"

// Runs MAIN's score: the pending points that drain into it each frame, the
// high score it raises, the best score of the session across continues and
// the extends earned by point items.

// Stores little-endian decimal bytes. Digit zero counts continues; digit
// one counts tens of points. The highest byte retains unnormalized carries.
// best is the highest score of the session, which a continue or the end of
// MAIN raises.
typedef struct {
    uint8_t digits[8];
    uint8_t high_score[8];
    uint8_t best[8];
} SCORE;

// Reports whether a check earned an extend.
typedef enum {
    SCORE_EXTEND_NONE,
    SCORE_EXTEND_REACHED,
} SCORE_EXTEND_RESULT;

extern const SCORE *const g_Score;

// Starts fresh MAIN score state with the session's best score and loads
// the high score for rank 0..4. Requires the MAIN save-store process.
RESULT Score_Begin(CHARACTER character, uint8_t rank, const uint8_t best[8]);

// Discards pending points without draining them. Stage changes retain
// score state; only process replacement ends it.
void Score_End(void);

// Raises best to the score when the score beats it, comparing digits seven
// to one, then clears those digits, the pending points and the high score
// popup flag. Keeps the continues digit and the high score. MAIN runs it
// before it hands over to another program.
void Score_Reset(void);

// Increments the continues digit, then resets the score.
void Score_Continue(void);

// Sets the extend count to ten at the all-clear award, so that the next
// extend needs 1100 extend point items.
void Score_DisableExtends(void);

// Queues ten-point units with DWORD wrap.
void Score_Add(uint32_t points);

// Queues the selected rank's graze reward.
void Score_AddGraze(void);

// Drains one frame's pending points and draws both scores. Shows the high
// score popup the first time the score beats the high score. Delta zero
// returns before drawing.
void Score_UpdateAndDraw(void);

// Earns an extend for every 100 extend point items. Returns REACHED after
// raising performance and consuming one extend, even at the life cap. For
// lives below 99, gameplay must then increment lives, raise bullet-clear
// time to at least 20 frames, draw lives, show Extend and play effect 7.
SCORE_EXTEND_RESULT Score_CheckExtend(uint16_t extend_point_items);
