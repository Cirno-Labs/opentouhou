#pragma once

// Shows the selected difficulty's high score list and qualifying name entry
// with fades. The scene owns the high scores and saves them after a name entry.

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
    SPRITE_BANK difficulties[4];
    BFNT alphabet[2];
    FONTS_TEXT characters[10];
    GFX_COLOR palette[16];
} SCORES_ASSETS;

// Loads the high score list background, difficulty pictures and bitmap
// alphabet. Character labels are resolved from authored Unicode while loading.
RESULT Scores_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    SCORES_ASSETS *out);

// Writes the high scores to the user files when a name entry changed them
// since the last write.
RESULT Scores_FlushSaves(void);

// Shows the scores from the title, or enters a name after a story, then
// moves on to the bonus, the continue prompt or the opening.
extern const SCENE_STRATEGY g_SceneScores;

// The high scores, which the name entry changes.
extern const HIGH_SCORES *const g_Scores;
