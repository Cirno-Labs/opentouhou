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
