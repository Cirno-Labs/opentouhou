#pragma once

#include "core/base/result.h"
#include "core/base/types.h"

// Reads the charstrings, subroutines and Private DICTs of an OpenType CFF
// table, which FreeType reads but does not expose.

typedef struct TEXT_CFF_TABLE TEXT_CFF_TABLE;

// The most zones that BlueValues and OtherBlues hold, 7 pairs and 5, and
// the most widths of a StemSnapH or StemSnapV.
#define TEXT_CFF_TABLE_MAX_ZONES 12
#define TEXT_CFF_TABLE_MAX_SNAPS 12

// A blue zone from bottom to top in font units. The flat edge of a bottom
// zone is its top, that of a top zone its bottom.
typedef struct {
    double bottom;
    double top;
    bool lower;
} TEXT_CFF_TABLE_ZONE;

// The standard stem width of an axis and its snap widths, in font units.
typedef struct {
    double standard;
    double snaps[TEXT_CFF_TABLE_MAX_SNAPS];
    int32_t snap_count;
} TEXT_CFF_TABLE_WIDTHS;

// The hinting values of a Private DICT. The zones keep their order: those
// of BlueValues, whose first is a bottom zone and the others top zones,
// then the bottom zones of OtherBlues.
typedef struct {
    TEXT_CFF_TABLE_ZONE zones[TEXT_CFF_TABLE_MAX_ZONES];
    int32_t zone_count;
    double blue_scale;
    double blue_shift;
    double blue_fuzz;
    // Those of the horizontal stems, then those of the vertical ones.
    TEXT_CFF_TABLE_WIDTHS widths[2];
} TEXT_CFF_TABLE_PRIVATE;

// Reads cff, the bytes of a CFF table of major version 1, name-keyed or
// CID-keyed, and keeps a copy of it. Reports failure for a table that is
// cut or garbled where the charstrings, subroutines or Private DICTs lie.
RESULT TextCffTable_Load(const uint8_t *cff, size_t size, TEXT_CFF_TABLE **out);

// Gives the charstring of glyph. Reports failure for a missing glyph.
RESULT TextCffTable_GetCharstring(
    const TEXT_CFF_TABLE *table, uint32_t glyph, const uint8_t **code,
    size_t *size);

// Gives the Private DICT of glyph: that of its Font DICT in a CID-keyed
// font.
RESULT TextCffTable_GetPrivate(
    const TEXT_CFF_TABLE *table, uint32_t glyph,
    const TEXT_CFF_TABLE_PRIVATE **out);

// Gives the code of subroutine number, unbiased as a charstring calls it:
// a global one when global is set, else one of glyph's Private DICT.
RESULT TextCffTable_GetSubr(
    const TEXT_CFF_TABLE *table, uint32_t glyph, bool global, int32_t number,
    const uint8_t **code, size_t *size);

void TextCffTable_Free(TEXT_CFF_TABLE *table);
