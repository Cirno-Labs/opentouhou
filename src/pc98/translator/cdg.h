#pragma once

#include "core/gfx/types.h"
#include "core/image.h"

// Redraws CDG/CD2 images from an RGBA image through a CDG_SHEET over the game's
// sprite bank. The sheet lays the images left to right, width * count wide.

// The color that CDG_SHEET.put takes for a pixel that becomes transparent.
#define TRANSLATOR_CDG_CLEAR (-1)

// Sets pixel x, y to a palette index, or clears it for TRANSLATOR_CDG_CLEAR.
typedef void TRANSLATOR_CDG_PUT(
    void *context, int32_t image, int32_t x, int32_t y, int32_t color);

typedef struct {
    int32_t width; // of one image
    int32_t height;
    int32_t count;
    bool transparent; // whether the file has an alpha plane
    const GFX_COLOR *palette; // the 16 colors that the game draws it with
    TRANSLATOR_CDG_PUT *put;
    void *context;
} CDG_SHEET;

// Pastes source onto sheet at x, y, clipped. The alpha of source replaces
// an alpha plane. Without one, transparent source pixels keep the pixels
// of the sheet.
void TranslatorCdg_Image(
    const CDG_SHEET *sheet, const IMAGE *source, int32_t x, int32_t y);

// Calls TranslatorImage_Load for a sheet that a loader has just decoded
// from path.
void TranslatorCdg_Edits(const char *path, const CDG_SHEET *sheet);
