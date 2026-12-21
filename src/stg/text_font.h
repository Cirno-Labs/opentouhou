#pragma once

#include "core/base/result.h"
#include "core/text/font.h"

// Opens the font that the games draw their text with, linked to the fonts
// that fill in the glyphs it lacks, as the originals' GDI links them.

// Opens the text font at pixel_height: family linked with Segoe UI Symbol
// at its own cell size, then MS UI Gothic and ＭＳ ゴシック at GDI's default
// link size. A missing symbol font is omitted. Uses the default font when
// family is nullptr or does not open, which is logged as a warning. The
// default font is ＭＳ ゴシック linked with MS UI Gothic. The free IPAGothic
// and IPAPGothic stand in for them, sized em to cell, so that lines keep MS
// Gothic's widths. Reports failure when no font opens.
RESULT TextFont_Open(const char *family, float pixel_height, FONT **out);
