#pragma once

#include "core/base/result.h"
#include "core/base/types.h"

// Rasterizes glyphs as GDI does, with FreeType: GDI's 17 levels of coverage
// and its synthetic bold. A font's raster face comes from TextRaster_Open.

typedef struct FONT FONT;
typedef struct SDL_Surface SDL_Surface;

RESULT TextRaster_Init(void);
void TextRaster_Shutdown(void);
RESULT TextRaster_Open(
    const uint8_t *data, size_t size, int32_t face_index, float em, void **out);
void TextRaster_Close(void *face);
RESULT TextRaster_SetSize(void *face, float em);
RESULT TextRaster_Glyph(
    const FONT *font, uint32_t index, SDL_Surface **out, int32_t *offset_x,
    int32_t *offset_y);

bool TextRaster_IsSimple(const FONT *font, const char *text, size_t size);
RESULT TextRaster_MeasureSimple(
    const FONT *font, const char *text, size_t size, int32_t *width,
    int32_t *height);
RESULT TextRaster_RenderSimple(
    const FONT *font, const char *text, size_t size, SDL_Surface **out);
