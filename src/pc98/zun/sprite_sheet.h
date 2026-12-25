#pragma once

#include "core/vfs.h"

// Loads one-bit BMP sprite sheets as packed cels, the layout of upstream's
// bmp2arr.

// Loads BMP name as cels of cel_width by cel_height, left to right, then
// top to bottom. Rows are packed MSB first, with white as a set bit.
// cel_width must be a multiple of 8. *out holds *size bytes from
// allocator.
RESULT SpriteSheet_Load(
    VFS *vfs, const char *name, int32_t cel_width, int32_t cel_height,
    const ALLOCATOR *allocator, uint8_t **out, size_t *size);
