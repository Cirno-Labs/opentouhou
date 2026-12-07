#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

typedef struct {
    FONTS_TEXT erase;
} GAME_OVER_ASSETS;

RESULT GameOverAssets_Load(
    const TEXT_FONT *font, const ALLOCATOR *allocator, GAME_OVER_ASSETS *out);

void GameOverAssets_Free(GAME_OVER_ASSETS *assets, const ALLOCATOR *allocator);
