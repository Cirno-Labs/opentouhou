#pragma once

#include "th03/assets/loaders/gameplay.h"
#include "th03/audio.h"
#include "th03/cutscene.h"
#include "th03/scenes/ending.h"
#include "th03/scenes/game_over.h"
#include "th03/scenes/music_room.h"
#include "th03/scenes/scores.h"
#include "th03/scenes/selection.h"
#include "th03/scenes/stage_intro.h"
#include "th03/scenes/title.h"
#include "th03/scenes/winner.h"

typedef struct {
    MUSIC_ASSETS music;
    TITLE_ASSETS title;
    MUSIC_ROOM_ASSETS music_room;
    SELECTION_ASSETS selection;
    STAGE_INTRO_ASSETS stage_intro;
    GAMEPLAY_ASSETS battle;
    SCORES_ASSETS scores;
    WINNER_ASSETS winner;
    GAME_OVER_ASSETS game_over;
    CUTSCENE_ASSETS cutscenes;
    ENDING_ASSETS ending;
} PROGRAM_ASSETS;

// The assets every scene reads, loaded once at program init.
extern const PROGRAM_ASSETS *const g_Assets;
