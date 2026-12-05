#pragma once

// Owns application assets and resident sound/VSync service around the scenes.

#include "th04/display/palette.h"
#include "th04/gameplay.h"
#include "th04/random.h"
#include "th04/scene.h"
#include "th04/screens/congratulations.h"
#include "th04/screens/cutscene.h"
#include "th04/screens/dialogue.h"
#include "th04/screens/game_over.h"
#include "th04/screens/music_room.h"
#include "th04/screens/opening.h"
#include "th04/screens/pause.h"
#include "th04/screens/registration.h"
#include "th04/screens/scores.h"
#include "th04/screens/selection.h"
#include "th04/screens/staff_roll.h"
#include "th04/screens/verdict.h"

#include "core/base/arena.h"
#include "shell/game.h"

typedef struct {
    TEXT_FONT font;
    ARENA arena;
    OPENING_ASSETS opening;
    SELECTION_ASSETS selection;
    SCORES_ASSETS scores;
    MUSIC_ROOM_ASSETS music;
    GAMEPLAY_ASSETS gameplay;
    PAUSE_ASSETS pause;
    DIALOGUE_ASSETS dialogue;
    GAME_OVER_ASSETS game_over;
    REGISTRATION_ASSETS registration;
    CUTSCENE_ASSETS cutscene;
    STAFF_ROLL_ASSETS staff_roll;
    VERDICT_ASSETS verdict;
    CONGRATULATIONS_ASSETS congratulations;
} PROGRAM_ASSETS;

typedef struct {
    SESSION session;
    WAIT_CLOCK clock;
    INPUT_FRAME input;
    const INPUT_SAMPLE *sample;
    RUN_STATISTICS statistics;
    PALETTE_FADE main_fade;
    WAIT registration_wait;
    RESULT result;
    bool opening_started;
    bool music_process_started;
    bool gameplay_started;
    bool dialogue_started;
    bool game_over_started;
    bool ending_started;
} PROGRAM_RUN;

typedef struct {
    PROGRAM_ASSETS assets;
    PROGRAM_RUN run;
} PROGRAM_SHARED;

typedef struct {
    bool initialized;
    SESSION session;
    INPUT_FRAME input;
    uint16_t count1;
    uint16_t count2;
    RANDOM_STATE random;
    GAMEPLAY_VIEW gameplay;
} PROGRAM_VIEW;

extern PROGRAM_SHARED g_Program;
extern const GAME_DESC g_GameDesc;

// Copies resident session, clocks, input, RNG and current gameplay state.
void Program_GetView(PROGRAM_VIEW *out);
