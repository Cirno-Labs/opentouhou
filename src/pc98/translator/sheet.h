#pragma once

#include "core/image.h"

// Redraws a one-bit sprite sheet from a translation's RGBA image, before
// the sheet is cut into cels.

// Pastes source, which has the size of sheet, onto sheet. A CLEAR pixel of
// source clears the pixel, and a colored one takes source's color.
void TranslatorSheet_Image(IMAGE *sheet, const IMAGE *source);

// Applies the translation's image of the file at path to sheet, which a
// loader has just decoded from it.
void TranslatorSheet_Edits(const char *path, IMAGE *sheet);
