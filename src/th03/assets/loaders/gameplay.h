#pragma once

// Loads the banks that a battle draws with and the enemy formations of
// ENEDAT.DAT with their enemy scripts.

#include "th03/assets/loaders/font_assets.h"
#include "th03/assets/loaders/pictures.h"
#include "th03/assets/loaders/sprite_assets.h"

#include "core/vfs.h"

// One enemy's bytecode, a span of FORMATIONS.storage.
typedef struct {
    const uint8_t *data;
    uint8_t size;
} ENEMY_SCRIPT;

typedef struct {
    ENEMY_SCRIPT scripts[16];
    uint8_t count;
} FORMATION;

typedef struct {
    FORMATION items[24];
    uint8_t count;
    const uint8_t *storage;
    uint16_t storage_size;
} FORMATIONS;

typedef struct {
    PI_IMAGE frame;
    PI_IMAGE shots[18][2];
    BFNT players[18];
    SPRITE_BANK bombs[18];
    SPRITE_BANK portraits[18];
    BFNT loss;
    BFNT round;
    BFNT rings;
    TEXT_GLYPH gaiji[256];
    FORMATIONS formations;
    FONTS_TEXT results[9];
} GAMEPLAY_ASSETS;

// Loads the battle banks for all eighteen palette selections. The
// allocator keeps all storage, including partial loads.
RESULT GameplayAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    GAMEPLAY_ASSETS *out);
