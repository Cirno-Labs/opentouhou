#pragma once

#include "th01/ending.h"
#include "th01/gameplay_assets.h"
#include "th01/opening.h"
#include "th01/score.h"

#include "pc98/zun/bfnt.h"

typedef struct {
    BFNT logo;
    OPENING_ASSETS opening;
    SCORE_ASSETS scores;
    ENDING_ASSETS ending;
    GAMEPLAY_ASSETS gameplay;
} PROGRAM_ASSETS;

// The assets every scene reads, loaded once at program init.
extern const PROGRAM_ASSETS *const g_Assets;
