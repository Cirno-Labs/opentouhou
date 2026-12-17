#include "core/text/raster.h"

#include "core/base/memory.h"
#include "core/text/font.h"

#include <SDL3_ttf/SDL_ttf.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_ADVANCES_H
#include FT_OUTLINE_H

#include <limits.h>
#include <math.h>

// GDI's antialiased text draws outlines hinted by the font's own
// instructions, never auto-hinted ones, and never its embedded bitmaps.
#define M_LOAD_FLAGS                                                           \
    (FT_LOAD_NO_BITMAP | FT_LOAD_NO_AUTOHINT | FT_LOAD_TARGET_NORMAL)

// GDI samples each pixel of antialiased text at the centres of a 4 by 4
// grid, and the count of samples inside the outline is its level.
#define M_OVERSCALE 4

// The levels of a glyph's pixels, from 0 to 16, width by height.
typedef struct {
    uint8_t *levels;
    int32_t width;
    int32_t height;
    // The top left pixel from the origin, y upward.
    int32_t left;
    int32_t top;
} M_LEVELS;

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

static bool M_IsInside(
    const uint8_t *const row, const int32_t width, const int32_t x)
{
    return x >= 0 && x < width && (row[x / 8] & (0x80 >> (x % 8))) != 0;
}

// Adds to each level the level one pixel to its left, at most 16, as
// GDI emboldens antialiased text.
static void M_Embolden(M_LEVELS *const levels)
{
    for (int32_t y = 0; y < levels->height; y++) {
        uint8_t *const row = levels->levels + (size_t)y * (size_t)levels->width;
        for (int32_t x = levels->width - 1; x > 0; x--) {
            const int32_t sum = row[x] + row[x - 1];
            row[x] = (uint8_t)(sum < 16 ? sum : 16);
        }
    }
}

// Counts the samples inside the outline in each pixel. Bold adds a column
// on the right for M_Embolden.
static RESULT M_SampleOutline(
    FT_GlyphSlot const slot, const bool bold, M_LEVELS *const out)
{
    FT_Outline *const outline = &slot->outline;
    FT_BBox box;
    FT_Outline_Get_CBox(outline, &box);
    const FT_Pos x0 = box.xMin & -64;
    const FT_Pos y0 = box.yMin & -64;
    const FT_Pos x1 = (box.xMax + 63) & -64;
    const FT_Pos y1 = (box.yMax + 63) & -64;
    const int32_t width = (int32_t)((x1 - x0) / 64);
    const int32_t height = (int32_t)((y1 - y0) / 64);
    *out = (M_LEVELS) { .left = (int32_t)(x0 / 64), .top = (int32_t)(y1 / 64) };
    if (width == 0 || height == 0) {
        return OK;
    }
    const int32_t samples_width = width * M_OVERSCALE;
    const int32_t samples_height = height * M_OVERSCALE;
    const int32_t pitch = (samples_width + 7) / 8;
    uint8_t *const samples =
        Mem_AllocArrZ((size_t)pitch, (size_t)samples_height);
    FT_Outline_Translate(outline, -x0, -y0);
    const FT_Matrix scale = {
        M_OVERSCALE * 0x10000,
        0,
        0,
        M_OVERSCALE * 0x10000,
    };
    FT_Outline_Transform(outline, &scale);
    FT_Bitmap bitmap = {
        .rows = (unsigned int)samples_height,
        .width = (unsigned int)samples_width,
        .pitch = pitch,
        .buffer = samples,
        .num_grays = 2,
        .pixel_mode = FT_PIXEL_MODE_MONO,
    };
    if (FT_Outline_Get_Bitmap(slot->library, outline, &bitmap) != 0) {
        Mem_Free(samples);
        return FAIL("Cannot rasterize GDI glyph");
    }
    out->width = width + bold;
    out->height = height;
    out->levels = Mem_AllocArrZ((size_t)out->width, (size_t)height);
    for (int32_t y = 0; y < samples_height; y++) {
        const uint8_t *const row = samples + (size_t)y * (size_t)pitch;
        uint8_t *const levels =
            out->levels + (size_t)(y / M_OVERSCALE) * (size_t)out->width;
        for (int32_t x = 0; x < samples_width; x++) {
            levels[x / M_OVERSCALE] += M_IsInside(row, samples_width, x);
        }
    }
    Mem_Free(samples);
    return OK;
}

// Quantizes a glyph bitmap to the levels. Bold adds a column on the right
// for M_Embolden.
static RESULT M_QuantizeBitmap(
    FT_GlyphSlot const slot, const bool bold, M_LEVELS *const out)
{
    FAIL_IF(
        FT_Render_Glyph(slot, FT_RENDER_MODE_NORMAL) != 0,
        "Cannot rasterize GDI glyph");
    const FT_Bitmap *const bitmap = &slot->bitmap;
    *out = (M_LEVELS) { .left = slot->bitmap_left, .top = slot->bitmap_top };
    if (bitmap->width == 0 || bitmap->rows == 0) {
        return OK;
    }
    FAIL_IF(
        bitmap->pixel_mode != FT_PIXEL_MODE_MONO
            && bitmap->pixel_mode != FT_PIXEL_MODE_GRAY,
        "Unsupported GDI glyph bitmap");
    out->width = (int32_t)bitmap->width + bold;
    out->height = (int32_t)bitmap->rows;
    out->levels = Mem_AllocArrZ((size_t)out->width, (size_t)out->height);
    for (int32_t y = 0; y < out->height; y++) {
        for (int32_t x = 0; x < out->width; x++) {
            const int32_t coverage = M_Coverage(bitmap, x, y);
            out->levels[(size_t)y * (size_t)out->width + (size_t)x] =
                (uint8_t)(coverage * 17 / 256);
        }
    }
    return OK;
}

// Rasterizes a glyph of the loaded face to white pixels with the levels as
// alpha. Leaves out nullptr for a glyph without pixels.
static RESULT M_RenderGlyph(
    const FONT *const font, const uint32_t index, SDL_Surface **const out,
    int32_t *const left, int32_t *const top)
{
    *out = nullptr;
    FT_Face const face = Font_GetRasterFace(font);
    FAIL_IF(
        FT_Load_Glyph(face, index, M_LOAD_FLAGS) != 0, "Cannot load GDI glyph");
    const uint32_t style = TTF_GetFontStyle(Font_GetTtf(font));
    const bool bold = (style & TTF_STYLE_BOLD) != 0
        && (face->style_flags & FT_STYLE_FLAG_BOLD) == 0;
    M_LEVELS levels = {};
    if (face->glyph->format == FT_GLYPH_FORMAT_OUTLINE) {
        if ((style & TTF_STYLE_ITALIC) != 0
            && (face->style_flags & FT_STYLE_FLAG_ITALIC) == 0) {
            const FT_Matrix italic = { 65536, 16384, 0, 65536 };
            FT_Outline_Transform(&face->glyph->outline, &italic);
        }
        MUST(M_SampleOutline(face->glyph, bold, &levels));
    } else {
        MUST(M_QuantizeBitmap(face->glyph, bold, &levels));
    }
    if (bold) {
        M_Embolden(&levels);
    }
    *left = levels.left;
    *top = levels.top;
    if (levels.levels == nullptr) {
        return OK;
    }
    SDL_Surface *const surface =
        SDL_CreateSurface(levels.width, levels.height, SDL_PIXELFORMAT_RGBA32);
    if (surface == nullptr) {
        Mem_Free(levels.levels);
        return FAIL("Cannot create GDI glyph pixels: %s", SDL_GetError());
    }
    for (int32_t y = 0; y < levels.height; y++) {
        for (int32_t x = 0; x < levels.width; x++) {
            const int32_t level =
                levels.levels[(size_t)y * (size_t)levels.width + (size_t)x];
            uint8_t *const pixel = (uint8_t *)surface->pixels
                + (size_t)y * (size_t)surface->pitch + (size_t)x * 4;
            pixel[0] = pixel[1] = pixel[2] = 255;
            pixel[3] = (uint8_t)((level * 255 + 8) / 16);
        }
    }
    Mem_Free(levels.levels);
    *out = surface;
    return OK;
}

RESULT TextRaster_Glyph(
    const FONT *const font, const uint32_t index, SDL_Surface **const out,
    int32_t *const offset_x, int32_t *const offset_y)
{
    int32_t left = 0;
    int32_t top = 0;
    MUST(M_RenderGlyph(font, index, out, &left, &top));
    FT_Face const face = Font_GetRasterFace(font);
    const FT_Glyph_Metrics *const metrics = &face->glyph->metrics;
    *offset_x = left - (int32_t)floorf((float)metrics->horiBearingX / 64.0f);
    *offset_y = (int32_t)ceilf((float)metrics->horiBearingY / 64.0f) - top;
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
        const bool punctuation = (c >= 0x2000 && c <= 0x200a)
            || (c >= 0x2010 && c <= 0x2027) || (c >= 0x2030 && c <= 0x205e);
        const bool symbols =
            (c >= 0x2100 && c <= 0x23ff) || (c >= 0x2460 && c <= 0x27bf);
        const bool kana = (c >= 0x3000 && c <= 0x3029)
            || (c >= 0x3030 && c <= 0x3098) || (c >= 0x309b && c <= 0x30ff);
        const bool kanji = c >= 0x3400 && c <= 0x9fff;
        const bool fullwidth = c >= 0xff01 && c <= 0xffef;
        if (!latin && !punctuation && !symbols && !kana && !kanji
            && !fullwidth) {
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
    const float em = Font_GetAdvanceEm(font);
    FT_Fixed units = 0;
    if (em > 0.0f
        && FT_Get_Advance(face, index, FT_LOAD_NO_SCALE, &units) == 0) {
        const double scaled = (double)units * em / face->units_per_EM;
        *advance = (int32_t)floor(scaled + 0.5) + bold;
        return OK;
    }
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
        SDL_Surface *glyph = nullptr;
        int32_t glyph_left = 0;
        int32_t glyph_top = 0;
        result = M_RenderGlyph(f, index, &glyph, &glyph_left, &glyph_top);
        if (!IS_OK(result)) {
            break;
        }
        if (glyph != nullptr) {
            const int32_t left = pen + glyph_left;
            int32_t top = TTF_GetFontAscent(Font_GetTtf(font)) - glyph_top;
            if (f != font) {
                top += Font_GetFallbackDrop(font);
            }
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
