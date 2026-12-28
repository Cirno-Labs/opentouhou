#pragma once

#include "core/image.h"
#include "pc98/zun/pi.h"

// Redraws a PI picture from a translation's RGBA image of the same size,
// pixel by pixel.

// Pastes source, which has the size of image, onto image. A PI picture has
// no transparency, so KEEP and CLEAR pixels of source both keep the pixels
// of image.
void TranslatorPi_Image(PI_IMAGE *image, const IMAGE *source);

// Applies the translation's image of the file at path to image, which a
// loader has just decoded from it.
void TranslatorPi_Edits(const char *path, PI_IMAGE *image);
