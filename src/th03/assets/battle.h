#pragma once

// Loads immutable battle banks for all eighteen palette selections before
// ticks. StageIntro owns the shared pictures used by both scenes.

#include "th03/assets/fonts.h"
#include "th03/assets/scripts.h"
#include "th03/assets/sprites.h"

#include "core/vfs.h"

typedef struct {
    BFNT players[18];
    SPRITE_BANK bombs[18];
    SPRITE_BANK portraits[18];
    BFNT loss;
    BFNT round;
    BFNT rings;
    TEXT_GLYPH gaiji[256];
    FORMATIONS formations;
    FONTS_TEXT results[9];
} BATTLE_ASSETS;

// Gives the allocator ownership of all storage, including partial loads.
RESULT Battle_LoadAssets(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    BATTLE_ASSETS *out);
