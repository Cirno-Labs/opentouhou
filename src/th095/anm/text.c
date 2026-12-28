#include "th095/anm/text.h"

#include "th095/anm/texture.h"
#include "th095/anm/vm.h"
#include "th095/engine_config.h"

#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/math/x87.h"
#include "core/text.h"
#include "stg/text_font.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define M_SURFACE_WIDTH 1024
#define M_SURFACE_HEIGHT 64
#define M_SURFACE_BITS 4
#define M_DEFAULT_SIZE 15
#define M_LARGEST_UNDRAWN 8
#define M_SHADOW_OFFSET 3
// Room left of the pen for the ink that GDI keeps there.
#define M_LEAD 16
// The glyph width whose font measures text placed by its drawn width.
#define M_MEASURE_GLYPH_WIDTH 17
// The pixels that right aligned text placed by its drawn width moves left
// past that width.
#define M_RIGHT_MEASURE_PAD 4

typedef enum {
    M_ALIGN_LEFT,
    M_ALIGN_RIGHT,
    M_ALIGN_CENTER,
} M_ALIGN;

static FONT *m_Font;

static GFX_COLOR M_Color(const uint32_t color)
{
    return (GFX_COLOR) {
        (uint8_t)color,
        (uint8_t)(color >> 8),
        (uint8_t)(color >> 16),
        255,
    };
}

static uint8_t *M_Pixel(IMAGE *const image, const int32_t x, const int32_t y)
{
    return image->pixels + ((size_t)y * (size_t)image->width + (size_t)x) * 4;
}

// The original's fonts, by the width of the text's glyphs.
static float M_FontHeight(const int32_t width)
{
    if (width <= 17) {
        return 30.0f;
    }
    if (width <= 18) {
        return 34.0f;
    }
    return width <= 19 ? 36.0f : 38.0f;
}

// Cuts the surface to four bits a channel, leaves only the first rows
// opaque where the text drew, and gives their transparent pixels the mean
// color of their opaque neighbours.
static void M_Bleed(IMAGE *const surface, int32_t rows)
{
    rows = rows < surface->height ? rows : surface->height;
    for (int32_t y = 0; y < surface->height; y++) {
        for (int32_t x = 0; x < surface->width; x++) {
            uint8_t *const pixel = M_Pixel(surface, x, y);
            for (int32_t i = 0; i < 4; i++) {
                pixel[i] >>= 4;
            }
            if (y >= rows) {
                pixel[3] = 0;
            }
        }
    }
    const int32_t near[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
    for (int32_t y = 0; y < rows; y++) {
        for (int32_t x = 0; x < surface->width; x++) {
            uint8_t *const pixel = M_Pixel(surface, x, y);
            if (pixel[3] != 0) {
                continue;
            }
            uint32_t rgb[3] = {};
            uint32_t count = 0;
            for (int32_t n = 0; n < 4; n++) {
                const int32_t nx = x + near[n][0];
                const int32_t ny = y + near[n][1];
                if (nx < 0 || nx >= surface->width || ny < 0
                    || ny >= surface->height) {
                    continue;
                }
                const uint8_t *const other = M_Pixel(surface, nx, ny);
                if (other[3] == 0) {
                    continue;
                }
                for (int32_t i = 0; i < 3; i++) {
                    rgb[i] += other[i];
                }
                count++;
            }
            for (int32_t i = 0; i < 3; i++) {
                pixel[i] = (uint8_t)(count > 1 ? rgb[i] / count : rgb[i]);
            }
        }
    }
    for (int32_t i = 0; i < surface->width * surface->height * 4; i++) {
        surface->pixels[i] = (uint8_t)(surface->pixels[i] * 17);
    }
}

// Draws text at x of the texture's rows from y, width pixels wide and
// height high, in glyphs width pixels wide.
static RESULT M_Draw(
    const int32_t texture, const int32_t x, const int32_t y,
    const int32_t width, const int32_t glyph_width, const int32_t height,
    const uint32_t color, const uint32_t shadow, const char *const text)
{
    if (m_Font == nullptr) {
        return OK;
    }
    GFX_TEXTURE *const destination = Anm_GetTexture(texture);
    FAIL_IF(destination == nullptr, "Text texture is not loaded");
    FAIL_IF(
        glyph_width < 1 || glyph_width * 2 > M_SURFACE_HEIGHT || height < 1
            || width < 1 || width > GfxTexture_GetWidth(destination)
            || x < -16384 || x > 16384 || y < 0
            || (int64_t)y + height > GfxTexture_GetHeight(destination),
        "Text rows exceed the texture");
    int32_t offset_y = 0;
    MUST(Font_SetSizeRounded(m_Font, M_FontHeight(glyph_width), &offset_y));
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.gdi_raster = true;
    style.line_width = M_SURFACE_WIDTH;
    style.lead = M_LEAD;
    IMAGE glyphs;
    MUST(Text_RenderMarkup(
        m_Font, text, &style, nullptr, &g_HeapAllocator, &glyphs));
    IMAGE surface =
        Image_Create(M_SURFACE_WIDTH, M_SURFACE_HEIGHT, &g_HeapAllocator);
    if (glyphs.pixels != nullptr) {
        const int32_t left = x * 2 - M_LEAD;
        Text_StampGdi(
            &surface, &glyphs, left + M_SHADOW_OFFSET,
            offset_y + M_SHADOW_OFFSET, M_Color(shadow), M_SURFACE_BITS);
        Text_StampGdi(
            &surface, &glyphs, left, offset_y, M_Color(color), M_SURFACE_BITS);
    }
    Image_Free(&glyphs);
    M_Bleed(&surface, glyph_width * 2 + M_SHADOW_OFFSET * 2);
    const int32_t wide = width * 2;
    IMAGE source;
    MUST(Image_Crop(
        &surface, 0, 0, wide < M_SURFACE_WIDTH ? wide : M_SURFACE_WIDTH,
        glyph_width * 2, &g_HeapAllocator, &source));
    Image_Free(&surface);
    if (width <= source.width && height <= source.height) {
        Image_DownsampleTriangle(
            &source, width, height, IMAGE_DEPTH_A4R4G4B4,
            Anm_GetTextureDepth(texture));
    } else {
        Image_Resize(&source, width, height);
    }
    const RESULT result =
        Anm_UpdateTexture(texture, (GFX_RECT) { 0, y, width, height }, &source);
    Image_Free(&source);
    return result;
}

static int32_t M_ByteLength(const char *const text)
{
    char *bytes;
    if (!IS_OK(Cp932_Encode(text, strlen(text), &bytes))) {
        return (int32_t)strlen(text);
    }
    const int32_t count = (int32_t)strlen(bytes);
    Mem_Free(bytes);
    return count;
}

// Returns the width of text in the pixels of the surface, at the font of
// glyphs M_MEASURE_GLYPH_WIDTH wide, or 0 without a font.
static int32_t M_MeasureWidth(const char *const text)
{
    int32_t offset_y = 0;
    const float height = M_FontHeight(M_MEASURE_GLYPH_WIDTH);
    if (m_Font == nullptr
        || !Result_Ignore(Font_SetSizeRounded(m_Font, height, &offset_y))) {
        return 0;
    }
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.gdi_raster = true;
    style.line_width = M_SURFACE_WIDTH;
    int32_t width = 0;
    int32_t tall = 0;
    if (!Result_Ignore(
            Text_MeasureMarkup(m_Font, text, &style, nullptr, &width, &tall))) {
        return 0;
    }
    return width;
}

// Returns the x of text in the texture for align, from the sprite's
// position and size.
static float M_AlignX(
    const ANM_SPRITE *const sprite, const char *const text,
    const int32_t glyph_width, const M_ALIGN align)
{
    if (align == M_ALIGN_LEFT) {
        return sprite->x0;
    }
    const float right = sprite->x0 + sprite->width * sprite->scale_x;
    const float center = sprite->x0 + sprite->width * sprite->scale_x / 2.0f;
    if (g_EngineConfig->text_layout.align_by_width) {
        // The width in surface pixels moves the text by as many texture
        // pixels, twice as far as the text is wide.
        const int32_t width = M_MeasureWidth(text);
        if (align == M_ALIGN_RIGHT) {
            return right - (float)(width + M_RIGHT_MEASURE_PAD);
        }
        return center - (float)(width / 2);
    }
    const float advance =
        (float)M_ByteLength(text) * (float)glyph_width * sprite->scale_x;
    if (align == M_ALIGN_RIGHT) {
        return right - advance / 2.0f;
    }
    return center - advance / 4.0f;
}

static RESULT M_Format(
    ANM_VM *const vm, const uint32_t color, const uint32_t shadow,
    const char *const format, va_list args, const M_ALIGN align)
{
    FAIL_IF(
        vm == nullptr || vm->sprite_data == nullptr || format == nullptr,
        "Text VM has no sprite or format");
    va_list measure;
    va_copy(measure, args);
    const int size = vsnprintf(nullptr, 0, format, measure);
    va_end(measure);
    FAIL_IF(size < 0 || size > 65535, "Invalid or excessive formatted text");
    char *const text = Mem_Alloc((size_t)size + 1);
    vsnprintf(text, (size_t)size + 1, format, args);
    const ANM_SPRITE *const sprite = vm->sprite_data;
    const int32_t glyph_width =
        vm->font_width > 0 ? vm->font_width : M_DEFAULT_SIZE;
    const int32_t glyph_height =
        vm->font_height > 0 ? vm->font_height : M_DEFAULT_SIZE;
    const float x = M_AlignX(sprite, text, glyph_width, align);
    RESULT result = OK;
    if (glyph_width > M_LARGEST_UNDRAWN) {
        result = M_Draw(
            sprite->texture, X87_Ftol(x), X87_Ftol(sprite->y0),
            X87_Ftol(sprite->texture_width),
            X87_Ftol((float)glyph_width * sprite->scale_x),
            X87_Ftol((float)glyph_height * sprite->scale_y), color, shadow,
            text);
    }
    Mem_Free(text);
    vm->visible = true;
    return result;
}

RESULT Anm_InitText(const char *const family)
{
    if (m_Font != nullptr) {
        return OK;
    }
    MUST(Font_Init());
    if (!Result_Ignore(TextFont_Open(family, 30.0f, &m_Font))) {
        LOG_WARNING(
            "No font opens, so text is not drawn. Install MS Gothic, or put "
            "a font in opentouhou/fonts/ of the data folder.");
    }
    return OK;
}

void Anm_ShutdownText(void)
{
    Font_Close(m_Font);
    m_Font = nullptr;
    Font_Shutdown();
}

RESULT Anm_RenderText(
    ANM_VM *const vm, const uint32_t color, const uint32_t shadow,
    const char *const format, ...)
{
    va_list args;
    va_start(args, format);
    const RESULT result =
        M_Format(vm, color, shadow, format, args, M_ALIGN_LEFT);
    va_end(args);
    return result;
}

RESULT Anm_RenderTextRightAligned(
    ANM_VM *const vm, const uint32_t color, const uint32_t shadow,
    const char *const format, ...)
{
    va_list args;
    va_start(args, format);
    const RESULT result =
        M_Format(vm, color, shadow, format, args, M_ALIGN_RIGHT);
    va_end(args);
    return result;
}

RESULT Anm_RenderTextCentered(
    ANM_VM *const vm, const uint32_t color, const uint32_t shadow,
    const char *const format, ...)
{
    va_list args;
    va_start(args, format);
    const RESULT result =
        M_Format(vm, color, shadow, format, args, M_ALIGN_CENTER);
    va_end(args);
    return result;
}
