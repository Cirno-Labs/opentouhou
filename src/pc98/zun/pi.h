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

// Loads a 16-color Pi image as row-major indices, including the ZN variant,
// whose palette holds four-bit components. transparent is the embedded color
// key or -1; x and y are zero without a position, and a file without a
// palette gets the producer's default palette. Stops at an unknown extension
// record.
RESULT Pi_Load(READER *reader, const ALLOCATOR *allocator, PI_IMAGE *out);

// Loads a Pi picture as Pi_Load does and closes the file. Leaves out empty
// on failure.
RESULT Pi_LoadFile(
    VFS *files, const char *path, const ALLOCATOR *allocator, PI_IMAGE *out);

// Releases what Pi_Load or Pi_LoadFile allocated and zeroes image. Accepts
// a zeroed image.
void Pi_Free(PI_IMAGE *image);
