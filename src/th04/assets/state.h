#pragma once

#include "th04/assets/loaders/congratulations.h"
#include "th04/assets/loaders/cutscene.h"
#include "th04/assets/loaders/dialogue.h"
#include "th04/assets/loaders/game_over.h"
#include "th04/assets/loaders/gameplay.h"
#include "th04/assets/loaders/music_room.h"
#include "th04/assets/loaders/opening.h"
#include "th04/assets/loaders/pause.h"
#include "th04/assets/loaders/registration.h"
#include "th04/assets/loaders/scores.h"
#include "th04/assets/loaders/selection.h"
#include "th04/assets/loaders/staff_roll.h"
#include "th04/assets/loaders/verdict.h"

typedef struct {
    TEXT_FONT font;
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

// The assets every scene reads, loaded once at program init.
extern const PROGRAM_ASSETS *const g_Assets;
