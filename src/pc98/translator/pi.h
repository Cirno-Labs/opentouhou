#pragma once

#include "core/image.h"
#include "pc98/zun/pi.h"

// Redraws part of a PI picture from an RGBA image, such as a translated
// title drawn in PNG.

// Pastes source onto image with its top left pixel at x, y. A PI picture
// has no transparency: pixels of source with alpha below 128 keep image's
// pixel; each other pixel takes the color of image->palette nearest to it,
// the lowest index on a tie. The parts of source outside image are dropped.
void TranslatorPi_Image(
    PI_IMAGE *image, const IMAGE *source, int32_t x, int32_t y);

// Pastes the image edits of the section named path onto image, the picture
// that a loader has just decoded from path, as TranslatorImage_Load does.
void TranslatorPi_Edits(const char *path, PI_IMAGE *image);
