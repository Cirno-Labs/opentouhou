#pragma once

#include "core/base/types.h"

// Scan converts TrueType splines as GDI's rasterizer does at 4 x 4
// subpixels. It hands each piece to a callback, where cff_scan writes
// counts, as raster.c samples the pieces among the outline's lines.

// Coordinates are in 1/64 subpixels, y upward; the centre of subpixel row k
// is at 64 * k + 32.

// Receives one piece of a spline, points as x0, y0, x1, y1, x2, y2. A
// curved piece crosses row_count rows strictly between its ends, starting
// at first_row, at xs[i] for row first_row + i; a straight piece has none
// and is sampled as a line from its ends.
typedef void TEXT_TT_SCAN_PIECE(
    void *user, const int32_t points[6], int32_t first_row, int32_t row_count,
    const int32_t *xs);

// Splits a quadratic spline into GDI's pieces and hands each to piece:
// monotone pieces walked through the subpixel centres on their implicit
// function in integers, coarser for long, bent pieces.
void TextTtScan_Spline(
    const int32_t points[6], TEXT_TT_SCAN_PIECE *piece, void *user);
