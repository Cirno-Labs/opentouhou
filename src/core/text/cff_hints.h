#pragma once

#include "core/base/result.h"
#include "core/base/types.h"

// Fits the outlines of an OpenType CFF font to the pixel grid as GDI's
// antialiased text does, from the stem hints and blue zones of the font's
// Type 2 charstrings, which FreeType reads but does not expose.

typedef struct TEXT_CFF_HINTS TEXT_CFF_HINTS;

// A point in pixels, y upward.
typedef struct {
    double x;
    double y;
} TEXT_CFF_HINTS_POINT;

// A glyph's outline as closed contours of lines: contour i runs through
// points from ends[i - 1], or 0 for the first, up to ends[i], and back to
// its first point.
typedef struct {
    TEXT_CFF_HINTS_POINT *points;
    int32_t point_count;
    int32_t *ends;
    int32_t contour_count;
} TEXT_CFF_HINTS_OUTLINE;

// Reads the charstrings, subroutines and Private DICTs of cff, the bytes
// of a CFF table of major version 1, name-keyed or CID-keyed, and keeps a
// copy of the table. Reports failure for a table that is cut or garbled
// where these lie.
RESULT TextCffHints_Load(const uint8_t *cff, size_t size, TEXT_CFF_HINTS **out);

// Draws glyph at ppem pixels per em of units_per_em font units into out,
// fitted to its stem hints and flattened into lines as GDI draws it.
// Leaves out empty for a glyph whose charstring composes an accent (seac)
// or uses arithmetic operators. Reports failure for a charstring that is
// cut or garbled.
RESULT TextCffHints_Fit(
    const TEXT_CFF_HINTS *hints, uint32_t glyph, int32_t ppem,
    int32_t units_per_em, TEXT_CFF_HINTS_OUTLINE *out);

void TextCffHints_FreeOutline(TEXT_CFF_HINTS_OUTLINE *outline);

void TextCffHints_Free(TEXT_CFF_HINTS *hints);
