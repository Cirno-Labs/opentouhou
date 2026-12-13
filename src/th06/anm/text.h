#pragma once

#include "th06/anm/vm.h"

#include "core/base/result.h"

// Draws text into ANM texture rows with the games' text font, as the
// original draws its GDI text.

// Opens the text font for family outside game ticks, bold as the original's
// GDI font is (TextFont_Open). Without a font, logs a warning and
// draws no text but still updates shown, so headless play needs no font
// setup; reports failure only when font rasterization does not initialize.
RESULT Anm_InitText(const char *family);
void Anm_ShutdownText(void);

// Replaces a 16-pixel texture row with text in layout markup, as
// Text_RenderMarkup draws it. Uses UTF-8 and COLORREF colors
// with red in the low byte. Disables the shadow for 0xffffffff. Defaults
// font_height to 15 when it is not positive. Draws the glyphs at double
// size and scales them to the row, as the game does. The game scales a
// 16-bit GDI surface with opaque glyph coverage and a color gradient,
// including the RGB of transparent pixels. Its source is a
// region 2 pixels narrower and lower than the doubled row, which stretches
// the text vertically. The "text_layout" keys surface_width, source_trim,
// source_height and shade_surface_width change the surface, the region and
// the gradient, so that a wider surface keeps the text's proportions. Shows
// the translator note of text, as Note_Show does.
RESULT Anm_RenderTextToTextureIndex(
    int32_t texture, int32_t x, int32_t y, int32_t width, int32_t font_height,
    uint32_t color, uint32_t shadow, const char *text);

// Measures original CP932 text on the original byte grid, and translated
// text and markup by their drawn width. Gives 0 while text is uninitialized.
RESULT Anm_MeasureText(const char *text, int32_t font_height, float *width);

// Formats text into the row of the VM's sprite, as wide as the sprite, and
// sets shown. Right and centered CP932 text align on the original grid of
// h + 1 pixels per byte for font height h. Translations and markup align by
// their measured glyph widths.
PRINTF_FORMAT(4, 5)
RESULT Anm_RenderText(
    ANM_VM *vm, uint32_t color, uint32_t shadow, const char *format, ...);
PRINTF_FORMAT(4, 5)
RESULT Anm_RenderTextRightAligned(
    ANM_VM *vm, uint32_t color, uint32_t shadow, const char *format, ...);
PRINTF_FORMAT(4, 5)
RESULT Anm_RenderTextCentered(
    ANM_VM *vm, uint32_t color, uint32_t shadow, const char *format, ...);
