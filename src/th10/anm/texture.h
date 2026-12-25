#pragma once

#include "th10/anm/file.h"

#include "core/gfx.h"
#include "core/image.h"
#include "core/io/reader.h"

// Bounds the ANMs of one file's chain.
#define ANM_SLOT_TEXTURE_COUNT 32
#define ANM_TEXTURE_COUNT (ANM_FILE_COUNT * ANM_SLOT_TEXTURE_COUNT)
#define ANM_SLOT_TEXTURE(slot, n) ((slot) * ANM_SLOT_TEXTURE_COUNT + (n))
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

// Replaces a texture rectangle with pixels quantized to its loaded format.
RESULT Anm_UpdateTexture(int32_t slot, GFX_RECT rectangle, const IMAGE *image);

// Copies source of a texture, scaled to dest of another, through their kept
// pixels. Does nothing while either is not loaded.
RESULT Anm_CopyTextureRect(
    int32_t dest_slot, GFX_RECT dest, int32_t source_slot, GFX_RECT source);

// Requests a copy of source of the screen, scaled to dest of the texture of
// slot. Returns false while a copy is pending.
bool Anm_RequestScreenCopy(int32_t slot, GFX_RECT source, GFX_RECT dest);

// Reads the source of the pending copy, if any, from the screen as the last
// tick left it. The original copies its back buffer after it presents a
// frame (0x004391F0), and a copy requested in a calc shows the frame drawn
// before that calc, already in the calc's own frame.
RESULT Anm_ReadScreenCopy(void);

// Makes the pending copy from what Anm_ReadScreenCopy read, if anything:
// scales it to dest with a point filter, as D3DX's does, rounds it to the
// texture's depth and updates the texture.
RESULT Anm_MakeScreenCopy(void);

// Tells whether a screen copy waits for Anm_MakeScreenCopy.
bool Anm_HasScreenCopy(void);

RESULT Anm_LoadSurface(int32_t surface, const char *path);
void Anm_FreeSurface(int32_t surface);

// Draws the surface from left, top at x, y of the screen, unblended, as
// the original's CopyRects does.
void Anm_CopySurfaceToBackBuffer(
    int32_t surface, int32_t left, int32_t top, int32_t x, int32_t y);
void Anm_CopySurfaceRectToBackBuffer(
    int32_t surface, int32_t x, int32_t y, GFX_RECT rectangle);
