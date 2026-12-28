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
    // The width of one image.
    int32_t width;
    int32_t height;
    int32_t count;
    // Whether the file has an alpha plane.
    bool transparent;
    // The 16 colors that the game draws the sheet with.
    const GFX_COLOR *palette;
    // Sets one pixel of the game's sprite bank.
    TRANSLATOR_CDG_PUT *put;
    // Passed to put.
    void *context;
} CDG_SHEET;

// Pastes source, which has the size of sheet, onto sheet. A CLEAR pixel of
// source clears the pixel of a sheet with an alpha plane, and keeps that of
// a sheet without one.
void TranslatorCdg_Image(const CDG_SHEET *sheet, const IMAGE *source);

// Applies the translation's image of the file at path to sheet, which a
// loader has just decoded from it.
void TranslatorCdg_Edits(const char *path, const CDG_SHEET *sheet);
