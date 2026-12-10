#pragma once

#include "th05/assets/loaders/all_cast.h"
#include "th05/assets/loaders/cutscene.h"
#include "th05/assets/loaders/dialogue.h"
#include "th05/assets/loaders/game_over.h"
#include "th05/assets/loaders/gameplay.h"
#include "th05/assets/loaders/high_scores.h"
#include "th05/assets/loaders/music_room.h"
#include "th05/assets/loaders/name_entry.h"
#include "th05/assets/loaders/opening.h"
#include "th05/assets/loaders/pause.h"
#include "th05/assets/loaders/select.h"
#include "th05/assets/loaders/staff_roll.h"
#include "th05/assets/loaders/verdict.h"

typedef struct {
    TEXT_FONT font;
    OPENING_ASSETS opening;
    SELECT_ASSETS selection;
    MUSIC_ROOM_ASSETS music;
    HIGH_SCORES_ASSETS scores;
    GAMEPLAY_ASSETS gameplay;
    DIALOGUE_ASSETS dialogue;
    PAUSE_ASSETS pause;
    GAME_OVER_ASSETS game_over;
    NAME_ENTRY_ASSETS name_entry;
    CUTSCENE_ASSETS cutscene;
    ALL_CAST_ASSETS all_cast;
    VERDICT_ASSETS verdict;
    STAFF_ROLL_ASSETS staff_roll;
} PROGRAM_ASSETS;

// The assets every scene reads, loaded once at program init.
extern const PROGRAM_ASSETS *const g_Assets;
