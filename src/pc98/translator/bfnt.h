#pragma once

#include "core/gfx/types.h"
#include "core/image.h"
#include "pc98/zun/bfnt.h"

// Redraws BFNT images from an RGBA image. The paste sees the font as one sheet
// of its images left to right, width * count wide.

// Pastes source onto the sheet of font at x, y, clipped. The alpha of
// source replaces that of the font. palette holds the game's 16 colors for
// font, or is nullptr for a one-bit font.
void TranslatorBfnt_Image(
    BFNT *font, const GFX_COLOR *palette, const IMAGE *source, int32_t x,
    int32_t y);

// Calls TranslatorImage_Load for a font that a loader has just decoded from
// path.
void TranslatorBfnt_Edits(
    const char *path, BFNT *font, const GFX_COLOR *palette);
