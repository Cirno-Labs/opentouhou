#pragma once

#include "core/base/result.h"
#include "core/text/font.h"

// Opens the font that the games draw their text with, linked to the fonts that
// fill in its missing glyphs, as the originals' GDI links them.

// Opens family linked with Segoe UI Symbol, MS UI Gothic and ＭＳ ゴシック, or
// free stand-ins. Falls back to ＭＳ ゴシック with a warning; fails when no
// font opens.
RESULT TextFont_Open(const char *family, float pixel_height, FONT **out);
