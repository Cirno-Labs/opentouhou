#pragma once

// The sprite sheets in th01's own formats: HPTN 32 by 32 sheets, BOS
// sprites with alpha, GRCG monochrome GRC sprites, the HGRF HUD mask, and
// the pellet and cloud masks from the built-in sprite sheets.

#include "core/gfx/types.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#define PTN_WIDTH 32
#define PTN_HEIGHT 32
#define PTN_MAX_IMAGES 64
#define PTN_TRANSPARENT 15

typedef struct {
    int32_t count;
    GFX_COLOR palette[16];
    uint8_t *pixels;
} PTN;

typedef struct {
    int32_t width;
    int32_t height;
    int32_t count;
    const uint8_t *pixels;
    const uint8_t *coverage;
} BOS;

#define GRC_MAX_IMAGES 8

typedef struct {
    int32_t width;
    int32_t height;
    int32_t count;
    uint8_t *coverage;
} GRC;

#define GRF_WIDTH 640
#define GRF_HEIGHT 66

typedef struct {
    uint8_t *coverage;
} GRF;

typedef struct {
    uint8_t pellets[3][8][8][2];
    uint8_t clouds[2][16][2];
} PELLET_ASSETS;

// Loads 1..64 HPTN sprites as 32 by 32 index images, keeping index 15 for
// drawing to treat as transparent.
RESULT SpriteAssets_LoadPtn(
    READER *reader, const ALLOCATOR *allocator, PTN *out);

// Loads 1..255 BOS sprites as raw B,R,G,E index images, with coverage where
// the file alpha bit is zero. Keeps the color outside coverage.
RESULT SpriteAssets_LoadBos(
    READER *reader, const ALLOCATOR *allocator, BOS *out);

// Loads 1..8 GRCG monochrome sprites as coverage images; drawing picks the
// color. Discards the file palette.
RESULT SpriteAssets_LoadGrc(
    READER *reader, const ALLOCATOR *allocator, GRC *out);

// Loads the blue plane of the HGRF HUD mask as 640 by 66 coverage values.
RESULT SpriteAssets_LoadGrf(
    READER *reader, const ALLOCATOR *allocator, GRF *out);

// Loads pellet.bmp in eight pre-shifted copies and the clouds of pellet_c.bmp
// from the caller's grouped allocator; leaves out null on failure.
RESULT SpriteAssets_LoadPellets(
    VFS *files, const ALLOCATOR *allocator, PELLET_ASSETS **out);
