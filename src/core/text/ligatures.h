#pragma once

#include "core/base/result.h"
#include "core/base/types.h"

// Forms the ligatures that GDI's text drawing forms under Wine when it
// shapes Latin text, with a font's GSUB features locl, ccmp, rlig, liga
// and clig.

typedef struct TEXT_LIGATURES TEXT_LIGATURES;

// Reads and copies the ligature lookups of gsub, the bytes of a GSUB table,
// for the script latn or DFLT in its default language system. A cut or
// garbage table forms nothing where it is cut or garbled.
RESULT TextLigatures_Load(
    const uint8_t *gsub, size_t size, TEXT_LIGATURES **out);

// Replaces the components of each ligature in glyphs, count glyph
// indices, with the ligature, lookup by lookup in the order of the
// features, and returns the count left.
int32_t TextLigatures_Apply(
    const TEXT_LIGATURES *ligatures, uint32_t *glyphs, int32_t count);

void TextLigatures_Free(TEXT_LIGATURES *ligatures);
