#pragma once

#include "th01/assets/loaders/ending.h"
#include "th01/assets/loaders/gameplay.h"
#include "th01/assets/loaders/name_entry.h"
#include "th01/assets/loaders/options.h"
#include "th01/assets/loaders/title.h"

#include "pc98/zun/bfnt.h"

typedef struct {
    BFNT logo;
    TITLE_ASSETS title;
    OPTIONS_ASSETS options;
    NAME_ENTRY_ASSETS name_entry;
    ENDING_ASSETS ending;
    GAMEPLAY_ASSETS gameplay;
} PROGRAM_ASSETS;

// The assets every scene reads, loaded once at program init.
extern const PROGRAM_ASSETS *const g_Assets;
