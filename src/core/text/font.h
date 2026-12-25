#pragma once

#include "core/base/result.h"
#include "core/base/types.h"

// Rasterizes text with a loaded font. A font opens through
// FontRegistry_Open; use fonts from the main thread.

typedef struct FONT FONT;
typedef struct TTF_Font TTF_Font;
typedef struct TEXT_LIGATURES TEXT_LIGATURES;
typedef struct TEXT_CFF_HINTS TEXT_CFF_HINTS;

// Initializes font rasterization. Free every font before shutdown.
RESULT Font_Init(void);
void Font_Shutdown(void);

// Font sizes are cell heights, as GDI takes a positive font height: the
// Windows ascent and descent of the OS/2 table together fill pixel_height.
// A font without these metrics takes pixel_height as its em size.

// Opens face face_index of the font in data at the cell height
// pixel_height. The font reads data, which must outlive it. Leaves out
// empty on failure.
RESULT Font_Open(
    const void *data, size_t size, int32_t face_index, float pixel_height,
    FONT **out);

// Changes the size from loaded font data without reading files.
RESULT Font_SetSize(FONT *font, float pixel_height);

// Rounds each face's em size to whole pixels for the given cell height.
// Gives the image's vertical offset for a baseline rounded from the font's
// Windows ascent, as GDI places the glyphs. Leaves fractional sizing to
// Font_SetSize.
RESULT Font_SetSizeRounded(FONT *font, float pixel_height, int32_t *offset_y);

// Draws the code points that font lacks with fallback, which font then owns,
// at font's em size, as GDI's font linking does. Replaces and frees the
// fallback that font had.
void Font_SetFallback(FONT *font, FONT *fallback);

// Links fallback to font as Font_SetFallback does, as one of the fonts
// that GDI links by default to a font with no link list of its own.
void Font_SetDefaultFallback(FONT *font, FONT *fallback);

// Links fallback to font as Font_SetFallback does, but draws its glyphs at
// fallback's own cell size, as GDI draws a symbol font it falls back to
// (Segoe UI Symbol under a DEFAULT_CHARSET font).
void Font_SetCellFallback(FONT *font, FONT *fallback);

// Returns the rows by which GDI draws glyph_font's glyphs below font's
// baseline when text is placed by the top of its cell. A default link
// gives -1, 0 or 1; a cell link uses its own cell's baseline. An em link
// keeps its parent's baseline. Returns 0 for font itself or a font outside
// its fallback chain.
int32_t Font_GetFallbackDrop(const FONT *font, const FONT *glyph_font);

// Returns how many rows below the top of font's line GDI's cell ends: GDI
// puts the baseline at the Windows ascent, which Font_SetSizeRounded
// rounds, and makes the cell the cell height tall. 0 when font has no
// Windows ascent.
int32_t Font_GetCellBottom(const FONT *font);

// Returns the em size of font in pixels.
float Font_GetEmSize(const FONT *font);

// Sizes the em of font and its fallbacks to their cell height from now on,
// keeping the size of font, as fonts whose Windows ascent and descent add
// up to their em are sized.
RESULT Font_SetEmToCell(FONT *font);

// Frees font and its fallback.
void Font_Close(FONT *font);

// Give the other parts of core/text what they draw with: the SDL_ttf font
// that shapes the text, the FreeType face that rasterizes it as GDI does,
// the ligatures that GDI's drawing forms with it, or nullptr, the stem
// hints of a font with a CFF table, or nullptr, the pixels a
// synthetic bold widens each advance by, and the font that gives the code
// points font lacks, or nullptr.
TTF_Font *Font_GetTtf(const FONT *font);
void *Font_GetRasterFace(const FONT *font);
const TEXT_LIGATURES *Font_GetLigatures(const FONT *font);
const TEXT_CFF_HINTS *Font_GetCffHints(const FONT *font);
int32_t Font_GetBoldAdvanceAdjust(const FONT *font);
const FONT *Font_GetFallback(const FONT *font);

// Returns the unrounded em for a font's linear GDI advances. Returns 0
// when instructions or the head table's advance-width flag require fitted
// glyph advances instead.
float Font_GetAdvanceEm(const FONT *font);
