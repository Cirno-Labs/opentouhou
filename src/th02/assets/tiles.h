#pragma once

// MPN tile sheets and the MAP files of the stage backgrounds. A sheet
// holds opaque 16x16 tiles with a palette of their own; the stages lay
// their background out of them and the dialogue cuts its faces from them.

#include "core/gfx/types.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#define MPN_TILE_WIDTH 16
#define MPN_TILE_HEIGHT 16

#define MAP_SECTION_COUNT 16
#define MAP_SECTION_ROWS 8
#define MAP_COLUMNS 24

// A stage map: the tile numbers of its sections, each eight rows of 24
// tiles, which the stage chains into its scrolling background.
typedef struct {
    uint8_t tiles[MAP_SECTION_ROWS][MAP_COLUMNS];
} MAP_SECTION;

typedef struct {
    const MAP_SECTION *sections;
} MAP;

typedef struct {
    uint16_t count;
    GFX_COLOR palette[16];
    uint8_t *pixels;
} MPN;

typedef struct {
    MAP map;
    MPN tiles;
    ALLOCATOR allocator;
} BACKGROUND_ASSETS;

// Loads an MPN's indexed tiles and palette.
RESULT Tiles_LoadSheet(READER *reader, const ALLOCATOR *allocator, MPN *out);

// Loads a map, skipping its unchecked ten-byte header.
RESULT Tiles_LoadMap(READER *reader, const ALLOCATOR *allocator, MAP *out);

// Loads stage N's map and tiles; the allocator must free individually.
RESULT Tiles_Load(
    VFS *files, uint8_t stage, const ALLOCATOR *allocator,
    BACKGROUND_ASSETS *out);

// Frees the assets once nothing borrows them.
void Tiles_Free(BACKGROUND_ASSETS *assets);
