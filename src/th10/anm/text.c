#include "th10/anm/text.h"

#include "th10/anm/texture.h"
#include "th10/anm/vm.h"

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
#define M_DEFAULT_HEIGHT 17
#define M_MAX_HEIGHT 31
// Room left of the pen for the ink that GDI keeps there: the original draws
// the shadow at 2x + 2 (0x00437DB0), so a J's tail lands inside the DIB.
#define M_LEAD 16

typedef enum {
    M_ALIGN_LEFT,
    M_ALIGN_RIGHT,
    M_ALIGN_RIGHT_BY_WIDTH,
    M_ALIGN_CENTER,
} M_ALIGN;

static FONT *m_Font;
// The tab stops of the layout markup, which the English endings set in
// their first lines and which hold for the whole process.
static TEXT_TABS m_Tabs;

static GFX_COLOR M_Color(const uint32_t color, const uint8_t alpha)
{
    return (GFX_COLOR) {
        (uint8_t)color,
        (uint8_t)(color >> 8),
        (uint8_t)(color >> 16),
        alpha,
    };
}

static GFX_COLOR M_FillColor(const uint32_t color)
{
    return (GFX_COLOR) {
        (uint8_t)(color >> 16),
        (uint8_t)(color >> 8),
        (uint8_t)color,
        0,
    };
}

static uint8_t *M_Pixel(IMAGE *const image, const int32_t x, const int32_t y)
{
    return image->pixels + ((size_t)y * (size_t)image->width + (size_t)x) * 4;
}

static void M_Fill(IMAGE *const surface, const GFX_COLOR color)
{
    for (int32_t y = 0; y < surface->height; y++) {
        for (int32_t x = 0; x < surface->width; x++) {
            uint8_t *const pixel = M_Pixel(surface, x, y);
            pixel[0] = color.red;
            pixel[1] = color.green;
            pixel[2] = color.blue;
            pixel[3] = 0;
        }
    }
}

static void M_FillTransparent(IMAGE *const surface, int32_t rows)
{
    rows = rows < surface->height ? rows : surface->height;
    for (int32_t y = 0; y < rows; y++) {
        for (int32_t x = 0; x < surface->width; x++) {
            uint8_t *const pixel = M_Pixel(surface, x, y);
            for (int32_t i = 0; i < 4; i++) {
                pixel[i] >>= 4;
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
                if (ny >= rows || other[3] == 0) {
                    continue;
                }
                for (int32_t i = 0; i < 3; i++) {
                    rgb[i] += other[i];
                }
                count++;
            }
            for (int32_t i = 0; i < 3; i++) {
                const uint32_t mean = count > 1 ? rgb[i] / count : rgb[i];
                pixel[i] = (uint8_t)(mean >> 1);
            }
        }
    }
    for (int32_t y = 0; y < rows; y++) {
        for (int32_t x = 0; x < surface->width; x++) {
            uint8_t *const pixel = M_Pixel(surface, x, y);
            for (int32_t i = 0; i < 4; i++) {
                pixel[i] = (uint8_t)(pixel[i] * 17);
            }
        }
    }
}

static RESULT M_SetFontSize(const int32_t height, int32_t *const offset_y)
{
    const int32_t size = height > M_DEFAULT_HEIGHT ? height : M_DEFAULT_HEIGHT;
    const int32_t font = size < M_MAX_HEIGHT ? size : M_MAX_HEIGHT;
    return Font_SetSizeRounded(m_Font, (float)(font * 2 - 2), offset_y);
}

static RESULT M_Draw(
    const ANM_SPRITE *const sprite, const int32_t x, const int32_t height,
    const uint32_t color, const char *const text, const bool plain)
{
    if (m_Font == nullptr) {
        return OK;
    }
    const int32_t texture = sprite->texture;
    GFX_TEXTURE *const destination = Anm_GetTexture(texture);
    FAIL_IF(destination == nullptr, "Text texture is not loaded");
    const GFX_RECT rect = {
        X87_Ftol(sprite->x0),
        X87_Ftol(sprite->y0),
        X87_Ftol(sprite->x1) - X87_Ftol(sprite->x0),
        X87_Ftol(sprite->y1) - X87_Ftol(sprite->y0),
    };
    FAIL_IF(
        rect.width < 1 || rect.height < 1 || rect.x < 0 || rect.y < 0
            || (int64_t)rect.x + rect.width > GfxTexture_GetWidth(destination)
            || (int64_t)rect.y + rect.height > GfxTexture_GetHeight(destination)
            || x < -16384 || x > 16384,
        "Text rectangle exceeds the texture");
    const int32_t size = height > M_DEFAULT_HEIGHT ? height : M_DEFAULT_HEIGHT;
    int32_t offset_y = 0;
    MUST(M_SetFontSize(height, &offset_y));
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.gdi_raster = true;
    // An empty markup column reaches the surface's edge.
    style.line_width = M_SURFACE_WIDTH;
    style.lead = M_LEAD;
    IMAGE glyphs;
    MUST(Text_RenderMarkup(
        m_Font, text, &style, &m_Tabs, &g_HeapAllocator, &glyphs));
    IMAGE surface =
        Image_Create(M_SURFACE_WIDTH, M_SURFACE_HEIGHT, &g_HeapAllocator);
    M_Fill(&surface, plain ? M_FillColor(color) : M_Color(0, 0));
    if (glyphs.pixels != nullptr) {
        if (!plain) {
            const GFX_COLOR black = { 0, 0, 0, 255 };
            Text_StampGdi(
                &surface, &glyphs, x * 2 + 2 - M_LEAD, offset_y + 2, black,
                M_SURFACE_BITS);
        }
        Text_StampGdi(
            &surface, &glyphs, x * 2 - M_LEAD, offset_y, M_Color(color, 255),
            M_SURFACE_BITS);
    }
    Image_Free(&glyphs);
    M_FillTransparent(&surface, size * 2 + 6);
    const int32_t wide = rect.width * 2 + 22;
    const int32_t tall = size * 2 + 2;
    IMAGE source;
    MUST(Image_Crop(
        &surface, 0, 0, wide < M_SURFACE_WIDTH ? wide : M_SURFACE_WIDTH,
        tall < M_SURFACE_HEIGHT ? tall : M_SURFACE_HEIGHT, &g_HeapAllocator,
        &source));
    Image_Free(&surface);
    if (rect.width <= source.width && rect.height <= source.height) {
        Image_DownsampleTriangle(
            &source, rect.width, rect.height, IMAGE_DEPTH_A4R4G4B4,
            Anm_GetTextureDepth(texture));
    } else {
        Image_Resize(&source, rect.width, rect.height);
    }
    const RESULT result = Anm_UpdateTexture(texture, rect, &source);
    Image_Free(&source);
    return result;
}

static uint32_t M_ByteLength(const char *const text)
{
    char *bytes;
    if (!IS_OK(Cp932_Encode(text, strlen(text), &bytes))) {
        return (uint32_t)strlen(text);
    }
    const uint32_t count = (uint32_t)strlen(bytes);
    Mem_Free(bytes);
    return count;
}

static uint32_t M_MeasureWidth(const char *const text, const int32_t height)
{
    int32_t offset_y = 0;
    if (m_Font == nullptr || !Result_Ignore(M_SetFontSize(height, &offset_y))) {
        return 0;
    }
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.gdi_raster = true;
    style.line_width = M_SURFACE_WIDTH;
    int32_t width = 0;
    int32_t tall = 0;
    if (!Result_Ignore(
            Text_MeasureMarkup(m_Font, text, &style, &m_Tabs, &width, &tall))) {
        return 0;
    }
    return (uint32_t)(width / 2);
}

static RESULT M_Format(
    ANM_VM *const vm, const uint32_t color, const char *const format,
    va_list args, const M_ALIGN align)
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
    const uint32_t height =
        vm->font_height > 0 ? vm->font_height : M_DEFAULT_HEIGHT;
    int32_t x = 0;
    if (align == M_ALIGN_RIGHT) {
        const uint32_t width = ((height - 1) * M_ByteLength(text)) >> 1;
        x = X87_Ftol(sprite->width - (float)width);
    } else if (align == M_ALIGN_RIGHT_BY_WIDTH) {
        const uint32_t width = M_MeasureWidth(text, (int32_t)height);
        x = X87_Ftol(sprite->width - (float)width);
    } else if (align == M_ALIGN_CENTER) {
        const uint32_t quarter = ((height - 1) * M_ByteLength(text)) >> 2;
        const uint32_t half = (uint32_t)(X87_Ftol(sprite->width) / 2);
        x = (int32_t)(half - quarter);
    }
    RESULT result = OK;
    if (height > 8) {
        result =
            M_Draw(sprite, x, (int32_t)height, color, text, vm->plain_text);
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
    memset(&m_Tabs, 0, sizeof(m_Tabs));
    Font_Shutdown();
}

RESULT Anm_RenderText(
    ANM_VM *const vm, const uint32_t color, const char *const format, ...)
{
    va_list args;
    va_start(args, format);
    const RESULT result = M_Format(vm, color, format, args, M_ALIGN_LEFT);
    va_end(args);
    return result;
}

RESULT Anm_RenderTextRightAligned(
    ANM_VM *const vm, const uint32_t color, const char *const format, ...)
{
    va_list args;
    va_start(args, format);
    const RESULT result = M_Format(vm, color, format, args, M_ALIGN_RIGHT);
    va_end(args);
    return result;
}

RESULT Anm_RenderTextRightAlignedByWidth(
    ANM_VM *const vm, const uint32_t color, const char *const format, ...)
{
    va_list args;
    va_start(args, format);
    const RESULT result =
        M_Format(vm, color, format, args, M_ALIGN_RIGHT_BY_WIDTH);
    va_end(args);
    return result;
}

RESULT Anm_RenderTextCentered(
    ANM_VM *const vm, const uint32_t color, const char *const format, ...)
{
    va_list args;
    va_start(args, format);
    const RESULT result = M_Format(vm, color, format, args, M_ALIGN_CENTER);
    va_end(args);
    return result;
}
