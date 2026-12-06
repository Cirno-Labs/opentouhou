#pragma once

// Full-screen pictures from the data folder: the PI title, ending and stage
// backgrounds, and the HGRZ flash images of Konngara's fight.

#include "core/gfx/types.h"
#include "core/io/reader.h"
#include "core/vfs.h"
#include "pc98/zun/pi.h"

#define GRX_WIDTH 640
#define GRX_HEIGHT 400
#define GRX_MAX_STREAMS 16
#define GRZ_MAX_IMAGES 16

typedef struct {
    int32_t stream_count;
    GFX_COLOR palette[16];
    uint8_t *coverage;
    uint8_t *pixels;
} GRX;

typedef struct {
    int32_t count;
    GRX images[GRZ_MAX_IMAGES];
} GRZ;

// Opens path and decodes one PI image. Fails with path in its message.
RESULT Pictures_Load(
    VFS *files, const char *path, VFS_MODE mode, const ALLOCATOR *allocator,
    PI_IMAGE *out);

// Loads HGRX data as stream_count (1..16) 640 by 400 index images sharing
// one coverage; the palette expands to opaque eight-bit colors.
RESULT Pictures_LoadGrx(READER *reader, const ALLOCATOR *allocator, GRX *out);

// Loads all 1..16 HGRX images of an HGRZ container as Pictures_LoadGrx does.
RESULT Pictures_LoadGrz(READER *reader, const ALLOCATOR *allocator, GRZ *out);
