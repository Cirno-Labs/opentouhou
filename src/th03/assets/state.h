#pragma once

#include "th03/assets/loaders/cutscene.h"
#include "th03/assets/loaders/ending.h"
#include "th03/assets/loaders/game_over.h"
#include "th03/assets/loaders/gameplay.h"
#include "th03/assets/loaders/high_scores.h"
#include "th03/assets/loaders/music_room.h"
#include "th03/assets/loaders/select.h"
#include "th03/assets/loaders/stage_intro.h"
#include "th03/assets/loaders/title.h"
#include "th03/assets/loaders/winner.h"
#include "th03/audio.h"

#include "pc98/zun/bfnt.h"

typedef struct {
    TEXT_FONT font;
    MUSIC_ASSETS music;
    BFNT logo;
    TITLE_ASSETS title;
    MUSIC_ROOM_ASSETS music_room;
    SELECT_ASSETS select;
    STAGE_INTRO_ASSETS stage_intro;
    GAMEPLAY_ASSETS battle;
    HIGH_SCORES_ASSETS scores;
    WINNER_ASSETS winner;
    GAME_OVER_ASSETS game_over;
    CUTSCENE_ASSETS cutscenes;
    ENDING_ASSETS ending;
} PROGRAM_ASSETS;

// The assets every scene reads, loaded once at program init.
extern const PROGRAM_ASSETS *const g_Assets;
