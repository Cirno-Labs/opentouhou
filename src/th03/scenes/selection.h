#pragma once

// Runs character selection, serial confirmation fades and page flips.
// Input locks and the curve cycle persist until the opening process resets.

#include "th03/assets/loaders/fonts.h"
#include "th03/assets/loaders/sprites.h"
#include "th03/input.h"
#include "th03/scene.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"

typedef struct {
    GFX_COLOR palette[16];
    SPRITE_BANK portraits[9];
    SPRITE_BANK question;
    SPRITE_BANK stats;
    SPRITE_BANK extra;
    SPRITE_BANK extras;
    BFNT names;
} SELECTION_ASSETS;

// Loads both portrait palettes and the selection panels before simulation.
// The allocator keeps partial loads.
RESULT Selection_Load(
    VFS *files, const ALLOCATOR *allocator, SELECTION_ASSETS *out);

// Resets the selection when the opening starts again, including input
// locks and curves.
void Selection_Init(void);

// Runs the story or versus selection the title's session chose, then
// begins the stage intro; a versus cancel returns to the title.
extern const SCENE_STRATEGY g_SceneSelection;
