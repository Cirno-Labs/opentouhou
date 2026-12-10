#pragma once

#include "core/base/types.h"

// MAINE's verdict: rates the run's skill from the session and draws it as
// bold text, with the two comment lines of _UDE.TXT and the page of stage
// scores, at a layout. The verdict scene draws it over UDE.PI; the staff
// roll draws it at its own place and colors.
//
// ZUN quirk: The second comment line can never be record 34. The original
// picks it for a good or Extra ending without six misses when resident
// byte 12 is 15 or more, but ZUN.COM clears that byte and none of OP.EXE,
// MAIN.EXE and MAINE.EXE writes it.

typedef struct {
    int16_t left;
    int16_t top;
    uint8_t color;
    uint8_t comment_color;
} VERDICT_LAYOUT;

// Draws the labels, the run's figures and the skill on the accessed page,
// completes the session's stage time when the run reached an ending and
// seeds the generator with the session's seed. Keeps the comment lines for
// Verdict_DrawComments.
void Verdict_Draw(const VERDICT_LAYOUT *layout);

// Draws the comment lines the last Verdict_Draw chose, at its layout;
// nothing when slowdown kept the run from being rated.
void Verdict_DrawComments(void);

// Draws the score of each of the six stages and the final score.
void Verdict_DrawStageScores(const VERDICT_LAYOUT *layout);
