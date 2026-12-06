#pragma once

// Runs the character ending, Staff Roll and verdict before registration.

#include "th03/assets/loaders/fonts.h"
#include "th03/assets/loaders/sprites.h"
#include "th03/cutscene.h"
#include "th03/input.h"
#include "th03/scene.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "core/vfs.h"

typedef struct {
    SPRITE_BANK pictures[12];
    GFX_COLOR palette[16];
    FONTS_TEXT names[9];
    FONTS_TEXT difficulties[4];
    TEXT_GLYPH digits[10];
    TEXT_GLYPH unit;
} ENDING_ASSETS;

// Loads Staff Roll pictures, its palette and resolved verdict labels.
RESULT Ending_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    ENDING_ASSETS *out);

// Runs the cleared story's ending, then the name entry.
extern const SCENE_STRATEGY g_SceneEnding;
