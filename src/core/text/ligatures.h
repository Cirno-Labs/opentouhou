#pragma once

#include "core/base/result.h"
#include "core/base/types.h"

// Forms the ligatures that GDI's text drawing forms under Wine when it
// shapes Latin text, with a font's GSUB features locl, ccmp, rlig, liga
// and clig.

typedef struct TEXT_LIGATURES TEXT_LIGATURES;

// Reads the ligature lookups of gsub, the bytes of a GSUB table, and keeps
// a copy of them: those of type 4, also behind an extension (type 7), of
// the five features for the script latn, or DFLT without it, in its
// default language system. Other lookup types form nothing, so a lookup
// without a ligature subtable stays as an empty lookup, and lookup flags
// are not read: no glyph is skipped while matching. A cut or garbage
// table forms nothing where it is cut or garbled: its reads past the end
// give 0, which matches no glyph.
RESULT TextLigatures_Load(
    const uint8_t *gsub, size_t size, TEXT_LIGATURES **out);

// Replaces the components of each ligature in glyphs, count glyph
// indices, with the ligature, lookup by lookup in the order of the
// features, and returns the count left.
int32_t TextLigatures_Apply(
    const TEXT_LIGATURES *ligatures, uint32_t *glyphs, int32_t count);

void TextLigatures_Free(TEXT_LIGATURES *ligatures);
