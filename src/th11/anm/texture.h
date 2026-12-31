#pragma once

#include "th11/anm/file.h"

#include "core/gfx.h"
#include "core/io/reader.h"

// Loads the textures of ANM files from their pixels or from image files,
// creates empty ones, and copies the screen into them.

// Returns the texture slot of the nth texture of the file in slot. The
// files' slots interleave, so a file may hold any number of textures.
#define ANM_SLOT_TEXTURE(slot, n) ((n) * ANM_FILE_COUNT + (slot))

// Picks the pixel format of a texture.
typedef enum {
    ANM_TEXTURE_DEFAULT,
    ANM_TEXTURE_RGBA8,
    ANM_TEXTURE_A1R5G5B5,
    ANM_TEXTURE_R5G6B5,
    ANM_TEXTURE_RGB8,
    ANM_TEXTURE_A4R4G4B4,
} ANM_TEXTURE_FORMAT;

// Loads the texture described by the version-7 ANM chunk in reader.
RESULT Anm_ReadTexture(READER *reader, int32_t slot);

// Releases the texture in slot, if loaded.
void Anm_FreeTexture(int32_t slot);

// Returns the loaded texture in slot, or nullptr when it is empty.
GFX_TEXTURE *Anm_GetTexture(int32_t slot);

// Loads the image at path into slot in format. Pixels of color_key become
// transparent.
RESULT Anm_LoadTexture(
    int32_t slot, const char *path, ANM_TEXTURE_FORMAT format,
    uint32_t color_key);

// Creates an empty texture in slot in format.
RESULT Anm_CreateTexture(
    int32_t slot, int32_t width, int32_t height, ANM_TEXTURE_FORMAT format);

// Returns the channel depth of the texture in slot.
IMAGE_DEPTH Anm_GetTextureDepth(int32_t slot);

// Replaces rectangle of the texture in slot with image, converted to the
// texture's channel depth.
RESULT Anm_UpdateTexture(int32_t slot, GFX_RECT rectangle, const IMAGE *image);

// Copies source of the texture in source_slot to dest of the texture in
// dest_slot, resized with a triangle filter when the sizes differ.
RESULT Anm_CopyTextureRect(
    int32_t dest_slot, GFX_RECT dest, int32_t source_slot, GFX_RECT source);

// Queues a copy of source of the screen to destination of the texture in
// slot, made after this frame's draw chain. Returns false when four copies
// are queued already.
bool Anm_RequestScreenCopy(int32_t slot, GFX_RECT source, GFX_RECT destination);

// Returns whether a screen copy is queued.
bool Anm_HasScreenCopy(void);

// Makes every queued screen copy from this frame, unfiltered, and clears
// the queue, also when a copy fails.
RESULT Anm_FlushScreenCopies(void);
