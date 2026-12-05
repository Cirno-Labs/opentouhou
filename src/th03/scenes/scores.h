#pragma once

// Shows the selected rank's scores and qualifying name entry with fades.
// The program keeps the assets and saves the scores on a save event.

#include "th03/assets/loaders/fonts.h"
#include "th03/assets/loaders/saves.h"
#include "th03/assets/loaders/sprites.h"
#include "th03/input.h"
#include "th03/scene.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE background;
    SPRITE_BANK ranks[4];
    BFNT alphabet[2];
    FONTS_TEXT characters[10];
    GFX_COLOR palette[16];
} SCORES_ASSETS;

// Loads the score-table background, rank pictures and bitmap alphabet.
// Character labels are resolved from authored Unicode while loading.
RESULT Scores_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    SCORES_ASSETS *out);

// Shows the scores from the title, or enters a name after a story, then
// moves on to the bonus, the continue prompt or the opening.
extern const SCENE_STRATEGY g_SceneScores;
