#pragma once

// The high-score screens: the name entry of a qualifying run, and the
// score view of every difficulty, paged through from the main menu.

#include "th02/assets/saves.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/text.h"
#include "th02/input.h"
#include "th02/settings.h"

#include "core/vfs.h"

typedef struct {
    int32_t score;
    uint8_t stage;
    uint8_t shot_type;
    int16_t year;
    uint8_t day;
    uint8_t month;
} SCORES_RUN;

typedef enum {
    SCORES_ENTRY_INPUT,
    SCORES_ENTRY_FRAME,
    SCORES_ENTRY_WAIT_KEY,
    SCORES_ENTRY_COMPLETE,
} SCORES_ENTRY_RESULT;

typedef struct {
    SCORES_ENTRY_RESULT result;
    bool save_section;
} SCORES_ENTRY_EVENTS;

typedef struct {
    PATTERN logo[2];
    GFX_COLOR palette[16];
    TEXT_STRING header;
    TEXT_STRING shot_types[3];
} SCORES_VIEW_ASSETS;

typedef struct {
    uint16_t wait_frames;
    bool done;
} SCORES_VIEW_EVENTS;

// Returns internal_score * 10 + continues with 32-bit wrap; ending scores
// are already in these units.
int32_t Scores_GetMainScore(int32_t internal_score, uint16_t continues);

void Scores_InitEntry(void);

// Starts the name entry for a run's score and date; a score that does not
// qualify only waits for release and press.
void Scores_BeginEntry(
    HIGH_SCORE_SECTION *section, const SCORES_RUN *run, bool ending,
    const INPUT_SAMPLE *input);

// Runs one frame; a completed entry requests save_section once.
SCORES_ENTRY_EVENTS Scores_UpdateEntry(const INPUT_SAMPLE *input);

// Loads the score view's header sprites, op_h.rgb palette and text.
RESULT Scores_LoadView(
    VFS *files, const ALLOCATOR *allocator, SCORES_VIEW_ASSETS *assets);

void Scores_InitView(void);

// Shows the scores for duration+1 frames and a 20-frame hold; null assets
// run it without drawing.
void Scores_BeginView(
    const HIGH_SCORES *scores, const SETTINGS *settings,
    const SCORES_VIEW_ASSETS *assets, uint16_t duration);

// Runs one frame; after a clear poll, the next nonzero mask exits.
SCORES_VIEW_EVENTS Scores_UpdateView(uint16_t keys);
