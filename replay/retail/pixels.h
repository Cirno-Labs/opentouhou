#pragma once

#include "core/base/result.h"
#include "core/image.h"

#include <stdint.h>

// The back buffer formats that screenshots read, with the D3DFORMAT values
// that Direct3D 8 and 9 share.
typedef enum {
    PIXELS_A8R8G8B8 = 21,
    PIXELS_X8R8G8B8 = 22,
    PIXELS_R5G6B5 = 23,
} PIXELS_FORMAT;

// Fails unless format is one of PIXELS_FORMAT's and out, when it has
// pixels, is width by height.
RESULT Pixels_Check(
    uint32_t format, int32_t width, int32_t height, const IMAGE *out);

// Copies the rows of a width by height surface in format, pitch bytes
// apart from bits on, as RGBA8 with full alpha: into out's pixels when it
// has some, else into a new image. Takes what Pixels_Check accepts.
void Pixels_ToImage(
    const void *bits, int32_t pitch, PIXELS_FORMAT format, int32_t width,
    int32_t height, IMAGE *out);
