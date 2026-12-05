#pragma once

// Shows the played winner and caption, then waits for any held input.

#include "th03/assets/loaders/fonts.h"
#include "th03/assets/loaders/sprites.h"
#include "th03/input.h"
#include "th03/scene.h"
#include "th03/scenes/selection.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "core/vfs.h"

typedef struct {
    SPRITE_BANK logo;
    SPRITE_BANK final_logo;
    GFX_COLOR palette[2][16];
    FONTS_TEXT messages[9][11][3];
} WINNER_ASSETS;

// Loads winner logos, palettes and fixed-width message blocks.
// Decodes external CP932 text into native text masks.
RESULT Winner_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    WINNER_ASSETS *out);

// Shows the played winner after a battle, then routes the story or ends
// the match.
extern const SCENE_STRATEGY g_SceneWinner;
