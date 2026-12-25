#pragma once

#include "core/gfx/types.h"
#include "core/image.h"
#include "pc98/zun/bfnt.h"

// Redraws BFNT images from an RGBA image. The paste sees the font as one
// sheet: its images side by side, left to right in file order, as wide as
// width * count and as high as height.

// Pastes source onto font's sheet with its top left pixel at x, y. Index 0
// of a BFNT is transparent, so source's alpha replaces the font's: a pixel
// with alpha below 128 becomes 0, and each other pixel becomes 1 in a
// one-bit font, or the color of palette nearest to it from index 1, the
// lowest on a tie, in a four-bit one. palette holds the 16 colors that the
// game draws font with; a one-bit font takes nullptr. The parts of source
// outside the sheet are dropped.
void TranslatorBfnt_Image(
    BFNT *font, const GFX_COLOR *palette, const IMAGE *source, int32_t x,
    int32_t y);

// Pastes the image edits of the section named path onto font, which a
// loader has just decoded from path, as TranslatorImage_Load does.
void TranslatorBfnt_Edits(
    const char *path, BFNT *font, const GFX_COLOR *palette);
