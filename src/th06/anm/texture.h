#pragma once

#include "core/gfx.h"
#include "core/image.h"
#include "core/io/reader.h"

#define ANM_TEXTURE_COUNT 0x108
#define ANM_SURFACE_COUNT 0x20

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
RESULT Anm_LoadTextureAlpha(
    int32_t slot, const char *path, ANM_TEXTURE_FORMAT format,
    uint32_t color_key);
RESULT Anm_CreateTexture(
    int32_t slot, int32_t width, int32_t height, ANM_TEXTURE_FORMAT format);
void Anm_FreeTexture(int32_t slot);

// Loads the texture that the ANM file in reader names into slot: an
// image file, or an empty texture for a name starting with @.
RESULT Anm_ReadTexture(READER *reader, int32_t slot);

// Returns the texture without transferring ownership.
GFX_TEXTURE *Anm_GetTexture(int32_t slot);

// Returns the loaded texture's channel depth.
IMAGE_DEPTH Anm_GetTextureDepth(int32_t slot);

// Replaces a texture rectangle with pixels quantized to its loaded format.
RESULT Anm_UpdateTexture(int32_t slot, GFX_RECT rectangle, const IMAGE *image);

RESULT Anm_LoadSurface(int32_t surface, const char *path);
void Anm_FreeSurface(int32_t surface);

// Draw the surface, or rectangle of it, at x, y of the screen, unblended,
// as the original's CopyRects does.
void Anm_CopySurfaceToBackBuffer(
    int32_t surface, int32_t left, int32_t top, int32_t x, int32_t y);
void Anm_CopySurfaceRectToBackBuffer(
    int32_t surface, int32_t x, int32_t y, GFX_RECT rectangle);

// Requests a copy of rectangle of the screen into the texture of slot, after
// the current draw and update chains finish. th06 copies at the same
// size, where th07 scales the copy, as the originals do.
void Anm_RequestScreenCopy(int32_t slot, GFX_RECT rectangle);

// Makes the copy that Anm_RequestScreenCopy requested, if any.
RESULT Anm_MakeScreenCopy(void);

// Tells whether a screen copy waits for Anm_MakeScreenCopy.
bool Anm_HasScreenCopy(void);
