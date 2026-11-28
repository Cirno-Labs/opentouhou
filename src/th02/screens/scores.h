#pragma once

// The high-score screens: the name entry of a qualifying run, and the
// score view of every difficulty, paged through from the main menu.

#include "th02/assets/saves.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/text.h"
#include "th02/input.h"
#include "th02/settings.h"

typedef struct {
    int32_t score;
    uint8_t stage;
    uint8_t shot_type;
    int16_t year;
    uint8_t day;
    uint8_t month;
} SCORE_RUN;

typedef enum {
    HIGH_SCORE_ENTRY_INPUT,
    HIGH_SCORE_ENTRY_FRAME,
    HIGH_SCORE_ENTRY_WAIT_KEY,
    HIGH_SCORE_ENTRY_COMPLETE,
} HIGH_SCORE_ENTRY_RESULT;

typedef struct {
    HIGH_SCORE_ENTRY_RESULT result;
    bool save_section;
} HIGH_SCORE_ENTRY_EVENTS;

typedef struct {
    PATTERN logo[2];
    GFX_COLOR palette[16];
    TRAM_TEXT header;
    TRAM_TEXT shot_types[3];
} HIGH_SCORE_VIEW_ASSETS;

typedef struct {
    uint16_t wait_frames;
    bool done;
} HIGH_SCORE_VIEW_EVENTS;

// Returns internal_score * 10 + continues with 32-bit wrap; ending scores
// are already in these units.
int32_t Scores_MainScore(int32_t internal_score, uint16_t continues);

// Returns the gaiji at alphabet column 0..16, row 0..2.
uint8_t Scores_Alphabet(uint8_t col, uint8_t row);

void Scores_InitEntry(void);

// Starts the name entry for a run's score and date; a score that does not
// qualify only waits for release and press.
void Scores_BeginEntry(
    HIGH_SCORE_SECTION *section, const SCORE_RUN *run, bool ending,
    const TH02_INPUT *input);

// Runs one frame; a completed entry requests save_section once.
HIGH_SCORE_ENTRY_EVENTS Scores_UpdateEntry(const TH02_INPUT *input);

void Scores_InitView(void);

// Shows the scores for duration+1 frames and a 20-frame hold; null assets
// run it without drawing.
void Scores_BeginView(
    const HIGH_SCORES *scores, const TH02_SETTINGS *settings,
    const HIGH_SCORE_VIEW_ASSETS *assets, uint16_t duration);

// Runs one frame; after a clear poll, the next nonzero mask exits.
HIGH_SCORE_VIEW_EVENTS Scores_UpdateView(uint16_t keys);
