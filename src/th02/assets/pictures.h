#pragma once

// PI pictures and RGB palettes from the data folder: the stage backdrop
// eye.pi, the ending's images and short color overlays, and the 4-bit
// palettes that recolor the screen.

#include "core/gfx/types.h"
#include "core/vfs.h"
#include "pc98/zun/pi.h"

// Borrows 8-bit pixels of a loaded picture.
typedef struct {
    const uint8_t *pixels;
    int16_t width;
    int16_t height;
} PICTURE_VIEW;

typedef struct {
    PICTURE_VIEW view;
    GFX_COLOR palette[16];
} PICTURE;

typedef struct {
    PI_IMAGE image;
    ALLOCATOR allocator;
} STAGE_BACKDROP;

typedef enum {
    ENDING_IMAGE_STORY_1,
    ENDING_IMAGE_STORY_2,
    ENDING_IMAGE_STORY_3,
    ENDING_IMAGE_STORY_4,
    ENDING_IMAGE_STORY_5,
    ENDING_IMAGE_CREDITS_1,
    ENDING_IMAGE_CREDITS_2,
    ENDING_IMAGE_CREDITS_3,
    ENDING_IMAGE_VERDICT,
    ENDING_IMAGE_ALL_CLEAR,
    ENDING_IMAGE_EXTRA_UNLOCK,
    ENDING_IMAGE_EXTRA_CLEAR,
    ENDING_IMAGE_COUNT,
} ENDING_IMAGE;

typedef enum {
    ENDING_COLOR_CREDITS_1_B,
    ENDING_COLOR_CREDITS_1_C,
    ENDING_COLOR_CREDITS_2_A,
    ENDING_COLOR_CREDITS_2_B,
    ENDING_COLOR_CREDITS_3_A,
    ENDING_COLOR_CREDITS_3_B,
    ENDING_COLOR_CREDITS_3_C,
    ENDING_COLOR_STORY_3,
    ENDING_COLOR_COUNT,
} ENDING_COLOR;

typedef struct {
    uint8_t bytes[48];
    uint8_t size;
} ENDING_COLOR_DATA;

typedef struct {
    PI_IMAGE images[ENDING_IMAGE_COUNT];
    ENDING_COLOR_DATA colors[ENDING_COLOR_COUNT];
    ALLOCATOR allocator;
} ENDING_IMAGES;

// Reads 4-bit RGB as value | (value << 4); as in retail, a short read keeps
// the unread channels and expands them too.
RESULT Pictures_ReadPalette(READER *reader, uint8_t colors[16][3]);

// Opens path and decodes one PI image; the allocator must free
// individually. Fails with path in its message.
RESULT Pictures_LoadPi(
    VFS *files, const char *path, VFS_MODE mode, const ALLOCATOR *allocator,
    PI_IMAGE *out);

// Loads the backdrop; the allocator must free individually.
RESULT Pictures_LoadBackdrop(
    VFS *files, const ALLOCATOR *allocator, STAGE_BACKDROP *out);

// Frees the pixels once nothing borrows them; accepts zeroed storage.
void Pictures_FreeBackdrop(STAGE_BACKDROP *backdrop);

// Loads the ending images with up to 48 palette bytes, short files
// included.
RESULT Pictures_LoadEnding(
    VFS *files, const ALLOCATOR *allocator, ENDING_IMAGES *out);

// Loads a PI picture of at most 640 by 400 pixels and even width.
RESULT Pictures_LoadPicture(
    VFS *files, const char *path, const ALLOCATOR *allocator, PICTURE *out);
