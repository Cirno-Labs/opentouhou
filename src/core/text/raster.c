#include "core/text/raster.h"

#include "core/text/font.h"

#include <SDL3_ttf/SDL_ttf.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H

#include <limits.h>
#include <math.h>

// GDI's antialiased text draws outlines, never a font's embedded bitmaps.
#define M_LOAD_FLAGS (FT_LOAD_NO_BITMAP | FT_LOAD_TARGET_NORMAL)

static uint8_t M_Coverage(
    const FT_Bitmap *const bitmap, const int32_t x, const int32_t y)
{
    if (x < 0 || x >= (int32_t)bitmap->width) {
        return 0;
    }
    const uint8_t *const row = bitmap->buffer + (ptrdiff_t)y * bitmap->pitch;
    if (bitmap->pixel_mode == FT_PIXEL_MODE_MONO) {
        return (row[x / 8] & (0x80 >> (x % 8))) != 0 ? 255 : 0;
    }
    return bitmap->num_grays > 1
        ? (uint8_t)((uint32_t)row[x] * 255 / (bitmap->num_grays - 1))
        : 0;
}

RESULT TextRaster_Glyph(
    const FONT *const font, const uint32_t index, SDL_Surface **const out,
    int32_t *const offset_x, int32_t *const offset_y)
{
    *out = nullptr;
    FT_Face const face = Font_GetRasterFace(font);
    FAIL_IF(
        FT_Load_Glyph(face, index, M_LOAD_FLAGS) != 0, "Cannot load GDI glyph");
    const int32_t left =
        (int32_t)floorf((float)face->glyph->metrics.horiBearingX / 64.0f);
    const int32_t top =
        (int32_t)ceilf((float)face->glyph->metrics.horiBearingY / 64.0f);
    const uint32_t style = TTF_GetFontStyle(Font_GetTtf(font));
    const bool bold = (style & TTF_STYLE_BOLD) != 0
        && (face->style_flags & FT_STYLE_FLAG_BOLD) == 0;
    const bool outline = face->glyph->format == FT_GLYPH_FORMAT_OUTLINE;
    if (outline) {
        if (bold) {
            const FT_Pos strength =
                ((FT_Pos)face->size->metrics.y_ppem * 64 + 12) / 24;
            FAIL_IF(
                FT_Outline_Embolden(&face->glyph->outline, strength) != 0,
                "Cannot embolden GDI glyph");
        }
        if ((style & TTF_STYLE_ITALIC) != 0
            && (face->style_flags & FT_STYLE_FLAG_ITALIC) == 0) {
            const FT_Matrix italic = { 65536, 16384, 0, 65536 };
            FT_Outline_Transform(&face->glyph->outline, &italic);
        }
    }
    FAIL_IF(
        FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL) != 0,
        "Cannot rasterize GDI glyph");
    const FT_Bitmap *const bitmap = &face->glyph->bitmap;
    if (bitmap->width == 0 || bitmap->rows == 0) {
        return OK;
    }
    FAIL_IF(
        bitmap->pixel_mode != FT_PIXEL_MODE_MONO
            && bitmap->pixel_mode != FT_PIXEL_MODE_GRAY,
        "Unsupported GDI glyph bitmap");
    const bool extend = bold && !outline;
    SDL_Surface *const surface = SDL_CreateSurface(
        (int32_t)bitmap->width + extend, (int32_t)bitmap->rows,
        SDL_PIXELFORMAT_RGBA32);
    FAIL_IF(
        surface == nullptr, "Cannot create GDI glyph pixels: %s",
        SDL_GetError());
    for (int32_t y = 0; y < surface->h; y++) {
        for (int32_t x = 0; x < surface->w; x++) {
            int32_t coverage = M_Coverage(bitmap, x, y);
            if (extend) {
                const int32_t previous = M_Coverage(bitmap, x - 1, y);
                coverage = previous > coverage ? previous : coverage;
            }
            const int32_t level = coverage * 17 / 256;
            uint8_t *const pixel = (uint8_t *)surface->pixels
                + (size_t)y * (size_t)surface->pitch + (size_t)x * 4;
            pixel[0] = pixel[1] = pixel[2] = 255;
            pixel[3] = (uint8_t)((level * 255 + 8) / 16);
        }
    }
    *offset_x = face->glyph->bitmap_left - left;
    *offset_y = top - face->glyph->bitmap_top;
    *out = surface;
    return OK;
}

bool TextRaster_IsSimple(
    const FONT *const font, const char *const text, const size_t size)
{
    const uint32_t style = TTF_GetFontStyle(Font_GetTtf(font));
    if ((style & (TTF_STYLE_ITALIC | TTF_STYLE_UNDERLINE)) != 0) {
        return false;
    }
    const char *cursor = text;
    size_t remaining = size;
    while (remaining != 0) {
        const uint32_t c = SDL_StepUTF8(&cursor, &remaining);
        const bool latin = (c >= 32 && c <= 126) || (c >= 0xa0 && c <= 0x24f);
        const bool punctuation =
            (c >= 0x2000 && c <= 0x200a) || (c >= 0x2010 && c <= 0x2027);
        const bool kana = (c >= 0x3000 && c <= 0x3029)
            || (c >= 0x3030 && c <= 0x3098) || (c >= 0x309b && c <= 0x30ff);
        const bool kanji = c >= 0x3400 && c <= 0x9fff;
        if (!latin && !punctuation && !kana && !kanji) {
            return false;
        }
    }
    return true;
}

static const FONT *M_CodePointFont(
    const FONT *const font, const uint32_t code_point)
{
    for (const FONT *f = font; f != nullptr; f = Font_GetFallback(f)) {
        if (FT_Get_Char_Index(Font_GetRasterFace(f), code_point) != 0) {
            return f;
        }
    }
    return font;
}

static RESULT M_Advance(
    const FONT *const font, const uint32_t index, int32_t *const advance)
{
    FT_Face const face = Font_GetRasterFace(font);
    FAIL_IF(
        FT_Load_Glyph(face, index, M_LOAD_FLAGS) != 0,
        "Cannot measure GDI glyph");
    const bool bold =
        (TTF_GetFontStyle(Font_GetTtf(font)) & TTF_STYLE_BOLD) != 0
        && (face->style_flags & FT_STYLE_FLAG_BOLD) == 0;
    *advance = (int32_t)((face->glyph->advance.x + 32) / 64) + bold;
    return OK;
}

RESULT TextRaster_MeasureSimple(
    const FONT *const font, const char *const text, const size_t size,
    int32_t *const width, int32_t *const height)
{
    int64_t pen = 0;
    const char *cursor = text;
    size_t remaining = size;
    while (remaining != 0) {
        const uint32_t code_point = SDL_StepUTF8(&cursor, &remaining);
        const FONT *const f = M_CodePointFont(font, code_point);
        int32_t advance = 0;
        MUST(M_Advance(
            f, FT_Get_Char_Index(Font_GetRasterFace(f), code_point), &advance));
        pen += advance;
        FAIL_IF(pen > INT32_MAX, "GDI text exceeds the image limit");
    }
    *width = (int32_t)pen;
    *height = TTF_GetFontHeight(Font_GetTtf(font));
    return OK;
}

RESULT TextRaster_RenderSimple(
    const FONT *const font, const char *const text, const size_t size,
    SDL_Surface **const out)
{
    *out = nullptr;
    int32_t width;
    int32_t height;
    MUST(TextRaster_MeasureSimple(font, text, size, &width, &height));
    SDL_Surface *const surface =
        SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
    FAIL_IF(
        surface == nullptr, "Cannot create GDI text pixels: %s",
        SDL_GetError());
    int32_t pen = 0;
    RESULT result = OK;
    const char *cursor = text;
    size_t remaining = size;
    while (remaining != 0) {
        const uint32_t code_point = SDL_StepUTF8(&cursor, &remaining);
        const FONT *const f = M_CodePointFont(font, code_point);
        const uint32_t index =
            FT_Get_Char_Index(Font_GetRasterFace(f), code_point);
        int32_t advance = 0;
        result = M_Advance(f, index, &advance);
        if (!IS_OK(result)) {
            break;
        }
        SDL_Surface *glyph;
        int32_t offset_x;
        int32_t offset_y;
        result = TextRaster_Glyph(f, index, &glyph, &offset_x, &offset_y);
        if (!IS_OK(result)) {
            break;
        }
        if (glyph != nullptr) {
            FT_Face const face = Font_GetRasterFace(f);
            const int32_t left = pen + face->glyph->bitmap_left;
            const int32_t top =
                TTF_GetFontAscent(Font_GetTtf(font)) - face->glyph->bitmap_top;
            for (int32_t y = 0; y < glyph->h; y++) {
                const int32_t yy = top + y;
                if (yy < 0 || yy >= height) {
                    continue;
                }
                for (int32_t x = 0; x < glyph->w; x++) {
                    const int32_t xx = left + x;
                    if (xx < 0 || xx >= width) {
                        continue;
                    }
                    const uint8_t alpha = ((uint8_t *)glyph->pixels)
                        [(size_t)y * glyph->pitch + (size_t)x * 4 + 3];
                    uint8_t *const pixel = (uint8_t *)surface->pixels
                        + (size_t)yy * surface->pitch + (size_t)xx * 4;
                    pixel[0] = pixel[1] = pixel[2] = 255;
                    pixel[3] = alpha > pixel[3] ? alpha : pixel[3];
                }
            }
            SDL_DestroySurface(glyph);
        }
        pen += advance;
    }
    if (!IS_OK(result)) {
        SDL_DestroySurface(surface);
        return result;
    }
    *out = surface;
    return OK;
}
