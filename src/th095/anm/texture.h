#pragma once

#include "th095/anm/file.h"

#include "core/gfx.h"
#include "core/image.h"
#include "core/io/reader.h"

// Bounds the ANMs of one file's chain.
#define ANM_SLOT_TEXTURE_COUNT 32
#define ANM_TEXTURE_COUNT (ANM_FILE_COUNT * ANM_SLOT_TEXTURE_COUNT)
#define ANM_SLOT_TEXTURE(slot, n) ((slot) * ANM_SLOT_TEXTURE_COUNT + (n))

typedef enum {
    ANM_TEXTURE_DEFAULT,
    ANM_TEXTURE_RGBA8,
    ANM_TEXTURE_A1R5G5B5,
    ANM_TEXTURE_R5G6B5,
    ANM_TEXTURE_RGB8,
    ANM_TEXTURE_A4R4G4B4,
} ANM_TEXTURE_FORMAT;

RESULT Anm_LoadTexture(
    int32_t slot, const char *path, ANM_TEXTURE_FORMAT format,
    uint32_t color_key);

// Creates a texture of transparent black pixels, or opaque black ones in
// format ANM_TEXTURE_RGBA8.
RESULT Anm_CreateTexture(
    int32_t slot, int32_t width, int32_t height, ANM_TEXTURE_FORMAT format);
void Anm_FreeTexture(int32_t slot);

// Loads the texture of the ANM file in reader into slot: the image it
// holds, the image file it names, or an empty texture for a name starting
// with @.
RESULT Anm_ReadTexture(READER *reader, int32_t slot);

GFX_TEXTURE *Anm_GetTexture(int32_t slot);

// Returns the loaded texture's channel depth.
IMAGE_DEPTH Anm_GetTextureDepth(int32_t slot);

// Returns the pixels of the texture in slot as last uploaded, rounded to
// its depth, or nullptr when it is not loaded.
const IMAGE *Anm_GetTextureImage(int32_t slot);

// Replaces a texture rectangle with pixels quantized to its loaded format.
RESULT Anm_UpdateTexture(int32_t slot, GFX_RECT rectangle, const IMAGE *image);

// Sets every pixel of the texture in slot to 0, when it is loaded.
void Anm_ClearTexture(int32_t slot);

// Puts the image of the first ANM of the file in reader at the left of the
// texture in slot, top rows down, in the texture's format.
RESULT Anm_PasteImage(int32_t slot, READER *reader, int32_t top);

// Requests a copy of source of the screen, scaled to dest of the texture of
// slot. Returns false while a copy is pending.
bool Anm_RequestScreenCopy(int32_t slot, GFX_RECT source, GFX_RECT dest);

// Reads the source of the pending copy, if any, from the screen as the
// last tick left it.
RESULT Anm_ReadScreenCopy(void);

// Makes the pending copy from what Anm_ReadScreenCopy read, if anything:
// scales it to dest with a point filter, as D3DX's does, rounds it to the
// texture's depth and updates the texture.
RESULT Anm_MakeScreenCopy(void);

// Tells whether a screen copy waits for Anm_MakeScreenCopy.
bool Anm_HasScreenCopy(void);
