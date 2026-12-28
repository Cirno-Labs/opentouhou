#pragma once

#include "core/gfx/types.h"
#include "core/image.h"
#include "pc98/zun/bfnt.h"

// Redraws BFNT images from an RGBA image. The image sees the font as one
// sheet of its images left to right, width * count wide.

// Pastes source, which has the size of the sheet of font, onto it. A CLEAR
// pixel of source becomes transparent. palette holds the game's 16 colors
// for font, or is nullptr for a one-bit font.
void TranslatorBfnt_Image(
    BFNT *font, const GFX_COLOR *palette, const IMAGE *source);

// Applies the translation's image of the file at path to font, which a
// loader has just decoded from it.
void TranslatorBfnt_Edits(
    const char *path, BFNT *font, const GFX_COLOR *palette);
