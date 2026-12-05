#pragma once

// Clears both scores, offers remaining credits and shows Game Over on exit.
// A nonzero-credit choice restores lives and steps back the advanced stage.

#include "th03/assets/loaders/fonts.h"
#include "th03/assets/loaders/sprites.h"
#include "th03/input.h"
#include "th03/scene.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "core/vfs.h"
#include "pc98/zun/pi.h"

typedef struct {
    PI_IMAGE continuing;
    PI_IMAGE over;
    SPRITE_BANK choices;
    TEXT_GLYPH digits[4];
} GAME_OVER_ASSETS;

// Loads continue choices, full-screen backgrounds and readable credit digits.
RESULT GameOver_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    GAME_OVER_ASSETS *out);

// Offers a continue after a lost story: resumes the stage or returns to
// the opening.
extern const SCENE_STRATEGY g_SceneGameOver;
