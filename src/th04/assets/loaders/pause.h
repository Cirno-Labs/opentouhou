#pragma once

#include "th04/assets/loaders/font_assets.h"
#include "th04/input.h"
#include "th04/wait.h"

typedef struct {
    FONTS_TEXT blank_row;
} PAUSE_ASSETS;

RESULT PauseAssets_Load(
    const TEXT_FONT *font, const ALLOCATOR *allocator, PAUSE_ASSETS *out);
