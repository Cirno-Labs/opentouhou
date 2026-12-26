#pragma once

#include "core/text/cff_hints.h"

// Samples a fitted CFF outline as GDI's antialiased text does: 4 x 4
// subpixel centres per pixel, nonzero winding, and dropout control for a
// run of the outline that passes between the centres of a row or column.

// The pixels to sample: width x height of them below and right of the
// corner left, top, in whole pixels, y upward.
typedef struct {
    int32_t left;
    int32_t top;
    int32_t width;
    int32_t height;
} TEXT_CFF_SCAN_BOX;

// Writes to counts[y * box.width + x] how many of the 16 subpixel
// centres of each pixel of box the outline covers, its x shifted by slant
// times its y. Dropout control may turn on a centre in the pixels around
// the outline's bounds, so box should reach a pixel past them.
void TextCffScan_Count(
    const TEXT_CFF_HINTS_OUTLINE *outline, double slant, TEXT_CFF_SCAN_BOX box,
    uint8_t *counts);
