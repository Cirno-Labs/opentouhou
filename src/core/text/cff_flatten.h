#pragma once

#include "core/base/types.h"

// Flattens cubic curves into lines as the Adobe rasterizer behind GDI's
// antialiased text does, in 1/65536 device units of a quarter pixel.

// A point in 1/65536 device units.
typedef struct {
    int32_t x;
    int32_t y;
} TEXT_CFF_FLATTEN_POINT;

// Receives the end of the next line.
typedef void TEXT_CFF_FLATTEN_LINE_TO(void *user, TEXT_CFF_FLATTEN_POINT to);

// Gives the flatness that the rasterizer flattens curves with at ppem
// pixels per em.
int32_t TextCffFlatten_GetFlatness(int32_t ppem);

// Draws the cubic from x[0], y[0] through two control points to x[3],
// y[3] as lines, passing the end of each to line_to with user, the last
// one x[3], y[3] itself.
void TextCffFlatten_Cubic(
    const int32_t x[4], const int32_t y[4], int32_t flatness,
    TEXT_CFF_FLATTEN_LINE_TO *line_to, void *user);
