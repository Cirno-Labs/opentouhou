#pragma once

// The running score of a run and the card combo that feeds it.

#include "core/base/types.h"

typedef struct {
    uint32_t value;
    int16_t combo;
    int16_t maximum_combo;
} SCORE;

extern const SCORE *const g_Score;

// Clears the score and the combo.
void Score_Init(void);

// Sets value for a run's start, keeping the combo.
void Score_Set(uint32_t value);

// Adds points to value, wrapping in unsigned 32 bits.
void Score_AddPoints(uint32_t points);

// Counts one more flipped card, wrapping at 16 bits, and raises the
// maximum combo.
void Score_AddCombo(void);

// Breaks the card combo.
void Score_BreakCombo(void);

// Zeroes the combo and the maximum combo when play is ready.
void Score_ResetCombo(void);

// Redraws the changed digits of the score and combo on the HUD.
void Score_Put(void);
