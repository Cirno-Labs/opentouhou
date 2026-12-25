#pragma once

#include "core/gfx/types.h"
#include "core/io/reader.h"
#include "core/vfs.h"

// Decodes ZUN's PI picture format: one indexed image with an optional
// position and transparent index.

typedef struct {
    int32_t width;
    int32_t height;
    int32_t x;
    int32_t y;
    int32_t transparent;
    bool has_position;
    bool has_palette;
    GFX_COLOR palette[16];
    uint8_t *pixels;
    const ALLOCATOR *allocator; // holds pixels
} PI_IMAGE;

// Loads a 16-color Pi, or the ZN variant with a four-bit palette, as
// row-major indices. transparent is the color key or -1. Without a palette,
// the default palette of the producer applies.
RESULT Pi_Load(READER *reader, const ALLOCATOR *allocator, PI_IMAGE *out);

// Runs Pi_Load on a file, which it closes. On failure, out is empty.
RESULT Pi_LoadFile(
    VFS *files, const char *path, const ALLOCATOR *allocator, PI_IMAGE *out);

// Releases what Pi_Load or Pi_LoadFile allocated. It accepts a zeroed
// image.
void Pi_Free(PI_IMAGE *image);
