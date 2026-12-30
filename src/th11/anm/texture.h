#pragma once

#include "th11/anm/file.h"

#include "core/gfx.h"
#include "core/io/reader.h"

// Owns the textures loaded by ANM chunk chains. Reads embedded pixels,
// image files and empty or screen-sized render targets.

// Interleaves file slots so a chunk chain has no fixed texture count.
#define ANM_SLOT_TEXTURE(slot, n) ((n) * ANM_FILE_COUNT + (slot))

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

// Loads a file image and converts it to the selected texture format.
RESULT Anm_LoadTexture(
    int32_t slot, const char *path, ANM_TEXTURE_FORMAT format,
    uint32_t color_key);

// Creates an empty managed texture in the selected format.
RESULT Anm_CreateTexture(
    int32_t slot, int32_t width, int32_t height, ANM_TEXTURE_FORMAT format);

// Returns the loaded texture's channel depth.
IMAGE_DEPTH Anm_GetTextureDepth(int32_t slot);

// Replaces a rectangle after conversion to the texture's channel depth.
RESULT Anm_UpdateTexture(int32_t slot, GFX_RECT rectangle, const IMAGE *image);

// Copies a rectangle between textures with the default surface filter.
RESULT Anm_CopyTextureRect(
    int32_t dest_slot, GFX_RECT dest, int32_t source_slot, GFX_RECT source);

// Queues a backbuffer-to-texture copy. Returns false when all four slots
// are occupied; accepted copies run after this frame's draw chain.
bool Anm_RequestScreenCopy(int32_t slot, GFX_RECT source, GFX_RECT destination);

// Returns whether any backbuffer copy is queued.
bool Anm_HasScreenCopy(void);

// Runs every queued copy from this frame's backbuffer with point filtering.
// Clears the queue after failures as well as successes.
RESULT Anm_FlushScreenCopies(void);
