#pragma once

#include "core/image.h"
#include "pc98/zun/pi.h"

// Redraws part of a PI picture from an RGBA image, such as a translated
// title drawn in PNG.

// Pastes source onto image at x, y, clipped. Transparent source pixels
// keep the pixels of image.
void TranslatorPi_Image(
    PI_IMAGE *image, const IMAGE *source, int32_t x, int32_t y);

// Calls TranslatorImage_Load for a picture that a loader has just decoded
// from path.
void TranslatorPi_Edits(const char *path, PI_IMAGE *image);
