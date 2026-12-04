#pragma once

// The options pushed over the title's main menu, with the music test as
// their second page.

#include "th01/scene.h"
#include "th01/text.h"

typedef struct {
    GAME_TEXT_FONT font;
} OPTIONS_ASSETS;

// Caches the glyphs of both pages from rom into allocator.
RESULT Options_LoadAssets(
    const FONT_ROM *rom, const ALLOCATOR *allocator, OPTIONS_ASSETS *out);

// Runs over the main menu, sharing its state, and pops itself once the
// wait back to the main menu ends.
extern const SCENE_STRATEGY g_SceneOptions;
