#pragma once

#include "th01/assets/loaders/ending.h"
#include "th01/assets/loaders/gameplay.h"
#include "th01/assets/loaders/options.h"
#include "th01/assets/loaders/title.h"
#include "th01/score.h"

#include "pc98/zun/bfnt.h"

typedef struct {
    BFNT logo;
    TITLE_ASSETS title;
    OPTIONS_ASSETS options;
    SCORE_ASSETS scores;
    ENDING_ASSETS ending;
    GAMEPLAY_ASSETS gameplay;
} PROGRAM_ASSETS;

// The assets every scene reads, loaded once at program init.
extern const PROGRAM_ASSETS *const g_Assets;
