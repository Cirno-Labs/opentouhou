#pragma once

// The shot type selection pushed over the title, which begins the new
// game's session from the options and then starts the game.

#include "th02/assets/fonts.h"
#include "th02/assets/pictures.h"
#include "th02/scene.h"

typedef struct {
    PICTURE background;
    PICTURE_VIEW portraits[3];
    FONTS_TEXT descriptions[3][3];
    FONTS_TEXT choose;
    FONTS_TEXT extra_note[2];
    FONTS_TEXT cleared;
} SELECT_ASSETS;

// Loads tselect.pi, the three portraits and the texts.
RESULT Select_Load(
    VFS *files, const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    SELECT_ASSETS *assets);

// Runs after the title's start sound and wait, and switches the title to
// gameplay, or to the ending for a session at STAGE_ENDING.
extern const SCENE_STRATEGY g_SceneSelect;
