#pragma once

// Reads CDG sprite banks and headerless MRS portraits as five bottom-up
// planes: one clear mask and four color bits, with the left pixel in bit 7.

#include "core/io/reader.h"

typedef struct {
    uint16_t width;
    uint16_t height;
    uint16_t count;
    uint16_t plane_size;
    bool grouped_mask;
    const uint8_t *planes;
} SPRITE_BANK;

typedef struct {
    uint8_t color;
    bool clear;
    bool active;
} SPRITE_PIXEL;

// Gives the allocator ownership of the planes; malformed headers allocate
// nothing. MRS alpha drawing skips an entire 32-pixel group with no mask bits.
RESULT Sprites_LoadCdg(
    READER *reader, const ALLOCATOR *allocator, SPRITE_BANK *out);

RESULT Sprites_LoadMrs(
    READER *reader, const ALLOCATOR *allocator, SPRITE_BANK *out);

void Sprites_Free(SPRITE_BANK *bank, const ALLOCATOR *allocator);

// Returns a pixel in top-down physical rows, before clipping or flipping.
RESULT Sprites_Pixel(
    const SPRITE_BANK *bank, uint16_t image, int32_t x, int32_t y,
    SPRITE_PIXEL *out);
