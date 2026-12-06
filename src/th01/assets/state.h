#pragma once

#include "th01/assets/loaders/ending.h"
#include "th01/assets/loaders/gameplay.h"
#include "th01/assets/loaders/options.h"
#include "th01/assets/loaders/title.h"
#include "th01/high_scores.h"

#include "pc98/zun/bfnt.h"

typedef struct {
    BFNT logo;
    TITLE_ASSETS title;
    OPTIONS_ASSETS options;
    HIGH_SCORES_ASSETS scores;
    ENDING_ASSETS ending;
    GAMEPLAY_ASSETS gameplay;
} PROGRAM_ASSETS;

// The assets every scene reads, loaded once at program init.
extern const PROGRAM_ASSETS *const g_Assets;
