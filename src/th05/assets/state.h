#pragma once

#include "th05/assets/loaders/opening.h"

typedef struct {
    TEXT_FONT font;
    OPENING_ASSETS opening;
} PROGRAM_ASSETS;

// The assets every scene reads, loaded once at program init.
extern const PROGRAM_ASSETS *const g_Assets;
