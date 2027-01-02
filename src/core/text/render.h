#pragma once

#include "core/gfx/types.h"
#include "core/image.h"
#include "core/text/font.h"

// Measures and renders lines of text, plain or with layout markup,
// into RGBA8 images.

// Selects the faces of a TEXT_STYLE, combined with '|'. Bold on a font
// that is not bold emboldens its glyphs and widens each advance, as GDI
// does. It widens a TrueType advance by a pixel, and a CFF advance by a
// share of the em. Bold on a bold font changes nothing. Italic on a font
// that is not italic slants its glyphs.
typedef enum {
    TEXT_FACE_BOLD = 1 << 0,
    TEXT_FACE_ITALIC = 1 << 1,
    TEXT_FACE_UNDERLINE = 1 << 2,
} TEXT_FACE;

// Caps the tab stops of a TEXT_TABS.
#define TEXT_TAB_STOP_COUNT 8

// Tab stops that t commands set; a caller keeps one, zeroed, for all lines.
typedef struct {
    int32_t stops[TEXT_TAB_STOP_COUNT];
    int32_t count;
} TEXT_TABS;

typedef struct {
    float width_scale;

    // The TEXT_FACE flags; 0 for the font as it is.
    uint32_t face;
    GFX_COLOR color;
    GFX_COLOR shadow;
    int32_t shadow_x;
    int32_t shadow_y;

    // Draws as GDI does, with its outlines, grayscale coverage, rounded
    // font sizing and cell height.
    bool gdi_raster;
    // Ends an empty markup column this far from the start of the line, at
    // the edge of the surface that the line is drawn on; 0 makes an empty
    // column as wide as its text.
    int32_t line_width;
    // Blank columns that rendering puts before the start of the line, to
    // keep the ink that GDI draws left of the pen; measuring leaves them
    // out. 0 clips that ink at the image's edge.
    int32_t lead;
} TEXT_STYLE;

// Returns opaque white text at its natural width, without a shadow.
TEXT_STYLE Text_GetDefaultStyle(void);

// Measures one UTF-8 line, including the shadow. An empty line has no pixels.
RESULT Text_Measure(
    const FONT *font, const char *text, const TEXT_STYLE *style, int32_t *width,
    int32_t *height);

// Renders one UTF-8 line to straight-alpha RGBA8. Owns the returned image
// through allocator. Leaves out empty on failure or for an empty line.
RESULT Text_Render(
    const FONT *font, const char *text, const TEXT_STYLE *style,
    const ALLOCATOR *allocator, IMAGE *out);

// Measures one UTF-8 line of layout markup, including the shadow,
// as Text_RenderMarkup draws it, and sets the line's tab stops in tabs as
// rendering does. A line without markup measures as Text_Measure
// measures it.
RESULT Text_MeasureMarkup(
    const FONT *font, const char *text, const TEXT_STYLE *style,
    TEXT_TABS *tabs, int32_t *width, int32_t *height);

// Renders one UTF-8 line of layout markup to straight-alpha RGBA8. A
// command is "<flags$text$column...>":
// - b, i and u select bold, italic and underlined faces.
// - l, c and r align the text in its column.
// - t sets the next tab stop at the widest of its text and columns.
// - s draws nothing and takes no width.
// A column ends:
// - at the width of the column text, which is measured but never drawn;
// - at the style's line_width, when the column text is empty;
// - at the next tab stop, without a column;
// - at line_width, without a column, past the last tab stop, for the last
//   command of the line;
// - at the end of the text, without a column or tab stops.
// Each l, c, r, t or s command moves on to the next tab stop. Measuring
// and rendering a line both set its stops in tabs, which may be nullptr
// for none. A '<' without a complete command is text, and text from
// U+0014 on is left out. Owns the returned image through allocator.
// Leaves out empty on failure or for an empty line.
RESULT Text_RenderMarkup(
    const FONT *font, const char *text, const TEXT_STYLE *style,
    TEXT_TABS *tabs, const ALLOCATOR *allocator, IMAGE *out);

// Converts normalized glyph coverage to GDI's white-on-black intensity
// on a surface with eight bits per color channel.
uint8_t Text_GdiIntensity(uint8_t coverage);

// Paints normalized GDI coverage into a 16-bit GDI-style surface, with
// GDI's 16-bit blend weights. bits is the surface's bits per color channel.
void Text_StampGdi(
    IMAGE *surface, const IMAGE *glyphs, int32_t x, int32_t y, GFX_COLOR color,
    int32_t bits);
