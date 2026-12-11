#pragma once

#include "core/base/types.h"

// MAINE's verdict: rates the run's skill from the session and draws it as
// bold text, with the two comment lines of _UDE.TXT and the page of stage
// scores, at a layout: the verdict scene's over UDE.PI or the staff roll's.

typedef struct {
    int16_t left;
    int16_t top;
    uint8_t color;
    uint8_t comment_color;
} VERDICT_LAYOUT;

// Draws the labels, the run's figures and the skill on the accessed page,
// completes the session's stage time when the run reached an ending and
// seeds the generator with the session's seed. Keeps the comment lines for
// Verdict_DrawComments. ZUN quirk: the second line is never record 34, which
// the original picks for a good or Extra ending without six misses when
// resident byte 12 is 15 or more; ZUN.COM clears it and no EXE writes it.
void Verdict_Draw(const VERDICT_LAYOUT *layout);

// Draws the comment lines the last Verdict_Draw chose, at its layout;
// nothing when slowdown kept the run from being rated.
void Verdict_DrawComments(void);

// Draws the score of each of the six stages and the final score.
void Verdict_DrawStageScores(const VERDICT_LAYOUT *layout);
