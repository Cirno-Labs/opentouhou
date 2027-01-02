#include "th11/anm/text.h"

#include "th11/anm/texture.h"
#include "th11/engine_config.h"
#include "th11/random.h"

#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/math/x87.h"
#include "core/text.h"
#include "stg/text_font.h"

#include <math.h>
#include <string.h>

#define M_SURFACE_WIDTH 1024
#define M_SURFACE_HEIGHT 64
#define M_SURFACE_BITS 4
#define M_DEFAULT_HEIGHT 17
#define M_LEAD 16
#define M_FONT_COUNT 4
#define M_SMALL_HEIGHT 15
#define M_LATIN_SMALL_HEIGHT 22
#define M_NOISE_COUNT 256
// Right-by-width text ends this many sprite pixels short of the
// sprite's right edge, as translated spell card names do.
#define M_RIGHT_GAP 4
// Bounds x and spacing, in sprite pixels.
#define M_PLACEMENT_LIMIT 16384

typedef struct {
    int32_t height;
    bool mincho;
    bool bold;
} M_FONT_SPEC;

typedef struct {
    FONT *font;
    int32_t offset_y;
    // Whether the font draws bold, after the engine config's font rule.
    bool bold;
} M_FONT;

static const M_FONT_SPEC m_FontSpecs[M_FONT_COUNT] = {
    { 32, false, false },
    { 32, true, true },
    { M_SMALL_HEIGHT, false, true },
    { M_SMALL_HEIGHT, true, true },
};

static const int32_t m_Neighbors[4][2] = {
    { -1, 0 },
    { 1, 0 },
    { 0, -1 },
    { 0, 1 },
};

static M_FONT m_Fonts[M_FONT_COUNT];
static TEXT_TABS m_Tabs;
static bool m_Initialized;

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
    return image->pixels + ((size_t)y * image->width + x) * 4;
}

static void M_Fill(IMAGE *const surface, const uint32_t color)
{
    for (int32_t y = 0; y < surface->height; y++) {
        for (int32_t x = 0; x < surface->width; x++) {
            uint8_t *const pixel = M_Pixel(surface, x, y);
            pixel[0] = (uint8_t)(color >> 16);
            pixel[1] = (uint8_t)(color >> 8);
            pixel[2] = (uint8_t)color;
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
    for (int32_t y = 0; y < rows; y++) {
        for (int32_t x = 0; x < surface->width; x++) {
            uint8_t *const pixel = M_Pixel(surface, x, y);
            if (pixel[3] != 0) {
                continue;
            }
            uint32_t rgb[3] = {};
            int32_t count = 0;
            for (int32_t n = 0; n < 4; n++) {
                const int32_t nx = x + m_Neighbors[n][0];
                const int32_t ny = y + m_Neighbors[n][1];
                if (nx < 0 || nx >= surface->width || ny < 0 || ny >= rows) {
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
                pixel[i] =
                    (uint8_t)((count > 1 ? rgb[i] / count : rgb[i]) >> 1);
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

static TEXT_STYLE M_Style(const ANM_TEXT_FONT font)
{
    TEXT_STYLE style = Text_GetDefaultStyle();
    style.gdi_raster = true;
    style.line_width = M_SURFACE_WIDTH;
    style.lead = M_LEAD;
    style.face = m_Fonts[font].bold ? TEXT_FACE_BOLD : 0;
    return style;
}

static RESULT M_Stamp(
    IMAGE *const surface, const ANM_TEXT_FONT font, const char *const text,
    const int32_t x, const uint32_t color, const uint32_t outline,
    const bool plain)
{
    const M_FONT *const selected = &m_Fonts[font];
    const TEXT_STYLE style = M_Style(font);
    IMAGE glyphs;
    MUST(Text_RenderMarkup(
        selected->font, text, &style, &m_Tabs, &g_HeapAllocator, &glyphs));
    if (glyphs.pixels != nullptr) {
        const int32_t left = x - M_LEAD;
        const int32_t top = selected->offset_y;
        if (!plain) {
            Text_StampGdi(
                surface, &glyphs, left + 2, top + 4, M_Color(outline),
                M_SURFACE_BITS);
            Text_StampGdi(
                surface, &glyphs, left - 2, top + 4, M_Color(outline),
                M_SURFACE_BITS);
            Text_StampGdi(
                surface, &glyphs, left + 2, top, M_Color(outline),
                M_SURFACE_BITS);
            Text_StampGdi(
                surface, &glyphs, left - 2, top, M_Color(outline),
                M_SURFACE_BITS);
        }
        Text_StampGdi(
            surface, &glyphs, left, top + (plain ? 0 : 2), M_Color(color),
            M_SURFACE_BITS);
    }
    Image_Free(&glyphs);
    return OK;
}

static char *M_DecodeChunk(const char *const bytes, const size_t size)
{
    char *text = nullptr;
    if (Result_Ignore(Cp932_Decode(bytes, size, &text))) {
        // SHIFTJIS TextOut realizes standalone A0 (U+F8F0) as its default dot.
        // A valid pair ending in A0 decodes to its own character unchanged.
        if (strstr(text, "\xef\xa3\xb0") == nullptr) {
            return text;
        }
        Mem_Free(text);
    }
    // TextOut's two-byte chunks can cut a valid CP932 character in half.
    char *parts[2] = {};
    for (size_t i = 0; i < size; i++) {
        if ((uint8_t)bytes[i] == 0xa0
            || !Result_Ignore(Cp932_Decode(&bytes[i], 1, &parts[i]))) {
            parts[i] = Str_Dup("・");
        }
    }
    text = Str_Format("%s%s", parts[0], size > 1 ? parts[1] : "");
    Mem_Free(parts[0]);
    Mem_Free(parts[1]);
    return text;
}

static RESULT M_DrawSpaced(
    IMAGE *const surface, const ANM_TEXT_FONT font, const char *const text,
    const int32_t left, const int32_t spacing, const uint32_t color,
    const uint32_t outline)
{
    char *bytes = nullptr;
    const bool encoded =
        Result_Ignore(Cp932_Encode(text, strlen(text), &bytes));
    const char *cursor = encoded ? bytes : text;
    size_t remaining = strlen(cursor);
    int64_t position = left;
    RESULT result = OK;
    while (remaining != 0) {
        char *chunk;
        if (encoded) {
            const size_t size = remaining > 1 ? 2 : 1;
            chunk = M_DecodeChunk(cursor, size);
            cursor += size;
            remaining -= size;
        } else {
            // Text without a CP932 form advances one whole UTF-8 code point.
            size_t size = 1;
            while (size < remaining && ((uint8_t)cursor[size] & 0xc0) == 0x80) {
                size++;
            }
            chunk = Mem_Alloc(size + 1);
            memcpy(chunk, cursor, size);
            chunk[size] = '\0';
            cursor += size;
            remaining -= size;
        }
        if (position >= -16384 && position <= M_SURFACE_WIDTH + 16384) {
            result = M_Stamp(
                surface, font, chunk, (int32_t)position, color, outline, false);
        }
        Mem_Free(chunk);
        if (!IS_OK(result)) {
            break;
        }
        position += (int64_t)spacing * 2;
    }
    Mem_Free(bytes);
    return result;
}

static RESULT M_Rectangle(
    const ANM_SPRITE *const sprite, GFX_RECT *const rectangle)
{
    FAIL_IF(sprite->texture < 0, "Invalid text texture slot");
    GFX_TEXTURE *const texture = Anm_GetTexture(sprite->texture);
    FAIL_IF(texture == nullptr, "Text texture is not loaded");
    const float bounds[] = {
        sprite->x0, sprite->y0, sprite->x1, sprite->y1, sprite->width,
    };
    for (size_t i = 0; i < sizeof(bounds) / sizeof(bounds[0]); i++) {
        FAIL_IF(
            !isfinite(bounds[i]) || (double)bounds[i] < INT32_MIN
                || (double)bounds[i] > INT32_MAX,
            "Text rectangle is not representable");
    }
    const int32_t left = X87_Ftol(sprite->x0);
    const int32_t top = X87_Ftol(sprite->y0);
    const int32_t right = X87_Ftol(sprite->x1);
    const int32_t bottom = X87_Ftol(sprite->y1);
    FAIL_IF(
        left < 0 || top < 0 || right > GfxTexture_GetWidth(texture)
            || bottom > GfxTexture_GetHeight(texture) || right <= left
            || bottom <= top || sprite->width < 0,
        "Text rectangle exceeds the texture");
    *rectangle = (GFX_RECT) { left, top, right - left, bottom - top };
    return OK;
}

// Draws text from surface column left, which is twice the sprite's x.
static RESULT M_Draw(
    const ANM_VM *const vm, const GFX_RECT rectangle, const int32_t left,
    const uint32_t color, const uint32_t outline, const ANM_TEXT_FONT font,
    const int32_t spacing, const char *const text)
{
    if (m_Fonts[font].font == nullptr) {
        return OK;
    }
    IMAGE surface =
        Image_Create(M_SURFACE_WIDTH, M_SURFACE_HEIGHT, &g_HeapAllocator);
    if (vm->plain_text) {
        M_Fill(&surface, color);
    }
    const RESULT drawing = spacing != 0 && !vm->plain_text
        ? M_DrawSpaced(&surface, font, text, left, spacing, color, outline)
        : M_Stamp(&surface, font, text, left, color, outline, vm->plain_text);
    if (!IS_OK(drawing)) {
        Image_Free(&surface);
        return drawing;
    }
    const int32_t height =
        vm->font_height > M_DEFAULT_HEIGHT ? vm->font_height : M_DEFAULT_HEIGHT;
    M_FillTransparent(&surface, height * 2 + 6);
    const int32_t wide = (int64_t)rectangle.width * 2 + 22 < M_SURFACE_WIDTH
        ? rectangle.width * 2 + 22
        : M_SURFACE_WIDTH;
    const int32_t tall =
        height * 2 + 2 < M_SURFACE_HEIGHT ? height * 2 + 2 : M_SURFACE_HEIGHT;
    IMAGE source;
    const RESULT crop =
        Image_Crop(&surface, 0, 0, wide, tall, &g_HeapAllocator, &source);
    Image_Free(&surface);
    if (!IS_OK(crop)) {
        return crop;
    }
    // The original asks D3DX for a triangle filter. Wine's D3DX, which the
    // captures run on, point-samples instead, yet the captures match this
    // triangle resize; why is not known. A null rank table keeps the
    // conversion free of dithering.
    Image_ResizeTriangleDithered(
        &source, rectangle.width, rectangle.height, IMAGE_DEPTH_A4R4G4B4,
        Anm_GetTextureDepth(vm->sprite_data->texture), nullptr);
    const RESULT result =
        Anm_UpdateTexture(vm->sprite_data->texture, rectangle, &source);
    Image_Free(&source);
    return result;
}

// A translation's family replaces every face, the Mincho ones too, as
// in the fan translations. Without one, the Mincho specs ask for MS Mincho
// and the others for the default face.
static const char *M_Face(
    const M_FONT_SPEC *const spec, const char *const family)
{
    if (family != nullptr) {
        return family;
    }
    return spec->mincho ? "ＭＳ 明朝" : nullptr;
}

// Returns spec i as the engine config sets the small fonts: under the
// Latin translations' font rule, 22 px regular instead of 15 px bold.
static M_FONT_SPEC M_Spec(const int32_t i)
{
    M_FONT_SPEC spec = m_FontSpecs[i];
    if (spec.height == M_SMALL_HEIGHT
        && g_EngineConfig->text_layout.latin_small_fonts) {
        spec.height = M_LATIN_SMALL_HEIGHT;
        spec.bold = false;
    }
    return spec;
}

RESULT Anm_InitText(const char *const family)
{
    if (m_Initialized) {
        return OK;
    }
    MUST(Font_Init());
    m_Initialized = true;
    for (int32_t i = 0; i < M_FONT_COUNT; i++) {
        const M_FONT_SPEC spec = M_Spec(i);
        const char *const requested = M_Face(&spec, family);
        if (!Result_Ignore(TextFont_Open(
                requested, (float)spec.height, &m_Fonts[i].font))) {
            LOG_WARNING("No font opens, so ANM text is not drawn");
            continue;
        }
        m_Fonts[i].bold = spec.bold;
        const RESULT sizing = Font_SetSizeRounded(
            m_Fonts[i].font, (float)spec.height, &m_Fonts[i].offset_y);
        if (!IS_OK(sizing)) {
            Anm_ShutdownText();
            return sizing;
        }
    }
    return OK;
}

void Anm_ShutdownText(void)
{
    for (int32_t i = 0; i < M_FONT_COUNT; i++) {
        Font_Close(m_Fonts[i].font);
    }
    memset(m_Fonts, 0, sizeof(m_Fonts));
    memset(&m_Tabs, 0, sizeof(m_Tabs));
    if (m_Initialized) {
        Font_Shutdown();
        m_Initialized = false;
    }
}

void Anm_ResetText(void)
{
    memset(&m_Tabs, 0, sizeof(m_Tabs));
    for (int32_t i = 0; i < M_NOISE_COUNT; i++) {
        Random_U16();
    }
}

RESULT Anm_RenderText(
    ANM_VM *const vm, const ANM_TEXT_ALIGN align, int32_t x,
    const uint32_t color, const uint32_t outline, const ANM_TEXT_FONT font,
    const int32_t spacing, const char *text)
{
    FAIL_IF(
        vm == nullptr || vm->sprite_data == nullptr, "Text VM has no sprite");
    FAIL_IF(
        (uint32_t)font >= M_FONT_COUNT
            || (uint32_t)align > ANM_TEXT_RIGHT_BY_WIDTH,
        "Invalid text font or alignment");
    text = text != nullptr ? text : "";
    const size_t size = strlen(text);
    FAIL_IF(size > 65535, "Excessive text");
    GFX_RECT rectangle;
    MUST(M_Rectangle(vm->sprite_data, &rectangle));
    const uint32_t height =
        vm->font_height != 0 ? vm->font_height : M_DEFAULT_HEIGHT;
    char *bytes = nullptr;
    const uint32_t length = Result_Ignore(Cp932_Encode(text, size, &bytes))
        ? (uint32_t)strlen(bytes)
        : (uint32_t)size;
    Mem_Free(bytes);
    if (align == ANM_TEXT_RIGHT) {
        x = X87_Ftol(
            vm->sprite_data->width - (float)(((height - 1) * length) >> 1));
    } else if (align == ANM_TEXT_CENTER) {
        x = X87_Ftol(vm->sprite_data->width) / 2
            - (int32_t)(((height - 1) * length) >> 2);
    } else if (
        align == ANM_TEXT_RIGHT_BY_WIDTH && m_Fonts[font].font != nullptr) {
        const TEXT_STYLE style = M_Style(font);
        int32_t width = 0;
        int32_t tall = 0;
        MUST(Text_MeasureMarkup(
            m_Fonts[font].font, text, &style, &m_Tabs, &width, &tall));
        x = X87_Ftol(vm->sprite_data->width - (float)(width / 2 + M_RIGHT_GAP));
    }
    FAIL_IF(
        x < -M_PLACEMENT_LIMIT || x > M_PLACEMENT_LIMIT
            || spacing < -M_PLACEMENT_LIMIT || spacing > M_PLACEMENT_LIMIT,
        "Invalid text placement");
    RESULT result = OK;
    if (height > 8) {
        result =
            M_Draw(vm, rectangle, x * 2, color, outline, font, spacing, text);
    }
    vm->visible = true;
    return result;
}

// Returns the width that font lays text out in, in surface pixels.
static RESULT M_Measure(
    const ANM_TEXT_FONT font, const char *const text, int32_t *const width)
{
    *width = 0;
    if (m_Fonts[font].font == nullptr) {
        return OK;
    }
    const TEXT_STYLE style = M_Style(font);
    int32_t tall = 0;
    return Text_MeasureMarkup(
        m_Fonts[font].font, text, &style, &m_Tabs, width, &tall);
}

RESULT Anm_RenderRuby(
    ANM_VM *const vm, const uint32_t color, const char *const before,
    const char *const base, const char *const ruby)
{
    FAIL_IF(
        vm == nullptr || vm->sprite_data == nullptr, "Text VM has no sprite");
    FAIL_IF(
        before == nullptr || base == nullptr || ruby == nullptr,
        "Ruby text is missing");
    GFX_RECT rectangle;
    MUST(M_Rectangle(vm->sprite_data, &rectangle));
    int32_t before_width;
    int32_t base_width;
    int32_t ruby_width;
    MUST(M_Measure(ANM_TEXT_GOTHIC, before, &before_width));
    MUST(M_Measure(ANM_TEXT_GOTHIC, base, &base_width));
    MUST(M_Measure(ANM_TEXT_SMALL_GOTHIC, ruby, &ruby_width));
    // Halving after adding one rounds a centre at a half pixel up,
    // as the English translation's placement does.
    const int64_t twice =
        (int64_t)before_width * 2 + base_width - ruby_width + 1;
    const int64_t left = twice / 2;
    FAIL_IF(
        left < -2 * M_PLACEMENT_LIMIT || left > 2 * M_PLACEMENT_LIMIT,
        "Invalid text placement");
    const uint32_t height =
        vm->font_height != 0 ? vm->font_height : M_DEFAULT_HEIGHT;
    RESULT result = OK;
    if (height > 8) {
        result = M_Draw(
            vm, rectangle, (int32_t)left, color, 0, ANM_TEXT_SMALL_GOTHIC, 0,
            ruby);
    }
    vm->visible = true;
    return result;
}
