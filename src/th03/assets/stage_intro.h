#pragma once

#include "th03/assets/fonts.h"
#include "th03/assets/pictures.h"
#include "th03/assets/sprites.h"

typedef struct {
    PI_IMAGE backgrounds[6];
    PI_IMAGE frame;
    PI_IMAGE enemies[5];
    PI_IMAGE shots[18][2];
    SPRITE_BANK numbers;
    FONTS_TEXT titles[9];
    FONTS_TEXT names[9];
} STAGE_INTRO_ASSETS;

// Loads all stage-intro pictures and resolves readable character text.
// Partial allocations remain owned by allocator on failure.
RESULT StageIntro_LoadAssets(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    STAGE_INTRO_ASSETS *out);
