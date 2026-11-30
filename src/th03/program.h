#pragma once

// Owns scene dispatch and the resident session. GetView copies the
// current program, input and scene observations.

#include "th03/input.h"
#include "th03/screens/opening.h"
#include "th03/screens/selection.h"
#include "th03/screens/stage_intro.h"
#include "th03/session.h"

#include "shell/game.h"

typedef enum {
    PROGRAM_STARTUP,
    PROGRAM_OPENING,
    PROGRAM_MAINL,
} PROGRAM_KIND;

typedef enum {
    PROGRAM_TITLE_MENU,
    PROGRAM_SELECTION,
    PROGRAM_STAGE_INTRO,
} PROGRAM_SCENE;

typedef struct {
    PROGRAM_KIND program;
    PROGRAM_SCENE scene;
    SESSION session;
    INPUT_FRAME input;
    OPENING_VIEW opening;
    SELECTION_VIEW selection;
    STAGE_INTRO_VIEW stage_intro;
    OPENING_ACTION action;
    uint16_t count1;
    uint16_t count2;
    uint64_t ticks;
    uint64_t refreshes;
    bool initialized;
} PROGRAM_VIEW;

extern const GAME_DESC g_GameDesc;

void Program_GetView(PROGRAM_VIEW *out);
