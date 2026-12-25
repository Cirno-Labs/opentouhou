#pragma once

#include "core/gfx/types.h"
#include "core/image.h"

// Redraws CDG/CD2 images from an RGBA image, through a CDG_SHEET that
// reaches each game's sprite bank. The sheet holds the images side by
// side, left to right in file order, width * count wide and height high.

// The color that CDG_SHEET.put takes for a pixel that becomes transparent.
#define TRANSLATOR_CDG_CLEAR (-1)

// Sets the pixel at x, y of image to color, an index of the sheet's
// palette, or makes it transparent when color is TRANSLATOR_CDG_CLEAR.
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

// Pastes source onto sheet with its top left pixel at x, y. On a sheet
// with an alpha plane, source's alpha replaces the sheet's: a pixel with
// alpha below 128 becomes transparent. Without one, such a pixel keeps the
// sheet's pixel. Each other pixel takes the color of sheet->palette
// nearest to it, the lowest index on a tie. The parts of source outside
// the sheet are dropped.
void TranslatorCdg_Image(
    const CDG_SHEET *sheet, const IMAGE *source, int32_t x, int32_t y);

// Pastes the image edits of the section named path onto sheet, which a
// loader has just decoded from path, as TranslatorImage_Load does.
void TranslatorCdg_Edits(const char *path, const CDG_SHEET *sheet);
