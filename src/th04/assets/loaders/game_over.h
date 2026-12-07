#pragma once

#include "th04/assets/loaders/font_assets.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

typedef struct {
    FONTS_TEXT erase;
} GAME_OVER_ASSETS;

RESULT GameOverAssets_Load(
    const TEXT_FONT *font, const ALLOCATOR *allocator, GAME_OVER_ASSETS *out);
