#pragma once

// Decodes CDG sprite banks and MRS portraits into top-down indexed pixels
// with separate clear and drawing coverage. Original planes stay in the loader.

#include "core/gfx/types.h"
#include "core/io/reader.h"

typedef struct {
    uint8_t color;
    bool clear;
    bool active;
} SPRITE_PIXEL;

typedef struct {
    uint16_t width;
    uint16_t height;
    uint16_t count;
    const SPRITE_PIXEL *pixels;
} SPRITE_BANK;

// Views a rectangle of a decoded indexed atlas, without owning its pixels.
typedef struct {
    const uint8_t *pixels;
    uint16_t width;
    uint16_t height;
    uint16_t stride;
} SPRITE_VIEW;

// Allocates the pixels from allocator; malformed headers allocate
// nothing. MRS alpha drawing skips an entire 32-pixel group with no mask bits.
RESULT SpriteAssets_LoadCdg(
    READER *reader, const ALLOCATOR *allocator, SPRITE_BANK *out);

// Pastes the image edits of the section named path onto bank, which a
// loader has just decoded from path and draws with palette, as
// TranslatorCdg_Edits does. An opaque pixel sets clear, the alpha bit, and
// takes the nearest color; a transparent pixel unsets clear and takes color 0.
void SpriteAssets_PasteCdg(
    const char *path, SPRITE_BANK *bank, const GFX_COLOR palette[16]);

RESULT SpriteAssets_LoadMrs(
    READER *reader, const ALLOCATOR *allocator, SPRITE_BANK *out);

void SpriteAssets_Free(SPRITE_BANK *bank, const ALLOCATOR *allocator);

// Returns a pixel in top-down physical rows, before clipping or flipping.
RESULT SpriteAssets_GetPixel(
    const SPRITE_BANK *bank, uint16_t image, int32_t x, int32_t y,
    SPRITE_PIXEL *out);
