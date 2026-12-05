#pragma once

// The options menu pushed over the title's main menu: difficulty, music,
// lives, bombs and the effects toggle.

#include "th02/assets/loaders/fonts.h"
#include "th02/scene.h"

#include "core/vfs.h"

typedef struct {
    // The effects label, then its two values.
    FONTS_TEXT reduction[3];
} OPTIONS_ASSETS;

// Loads the three reduce-effects labels.
RESULT Options_LoadAssets(
    const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    OPTIONS_ASSETS *out);

// Runs the options page of the menu over the title, and pops itself on
// Quit.
extern const SCENE_STRATEGY g_SceneOptions;
