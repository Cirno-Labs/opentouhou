#pragma once

// Shows the round introduction and prepares the hidden battle page.
// Session routing supplies both selected characters before Begin.

#include "th03/assets/data.h"
#include "th03/assets/selection.h"
#include "th03/assets/stage_intro.h"
#include "th03/input.h"
#include "th03/session.h"
#include "th03/wait.h"

typedef enum {
    STAGE_INTRO_BLACK_IN,
    STAGE_INTRO_HOLD,
    STAGE_INTRO_WHITE_OUT,
    STAGE_INTRO_WHITE_IN,
    STAGE_INTRO_COMPLETE,
} STAGE_INTRO_PHASE;

typedef struct {
    STAGE_INTRO_PHASE phase;
    uint8_t background;
    uint8_t enemy;
    bool number;
} STAGE_INTRO_VIEW;

typedef struct {
    MUSIC_ID music;
    bool load_music;
    bool sensed;
    bool complete;
} STAGE_INTRO_EVENTS;

// Draws the upcoming backdrop on hidden page 1 and keeps page 0 shown.
// Leaves the palette, clock and introduction state unchanged.
void StageIntro_DrawBackground(
    const STAGE_INTRO_ASSETS *assets, const SESSION *session);

void StageIntro_Begin(
    const STAGE_INTRO_ASSETS *assets, const SELECTION_ASSETS *portraits,
    const SESSION *session, WAIT_CLOCK *clock);
STAGE_INTRO_VIEW StageIntro_GetView(void);
STAGE_INTRO_EVENTS StageIntro_Update(const INPUT_FRAME *input);
