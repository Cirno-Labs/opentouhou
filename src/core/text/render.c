#include "core/text/render.h"

#include "core/base/array.h"
#include "core/text/font.h"
#include "core/text/glyphs.h"

#include <SDL3_ttf/SDL_ttf.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define M_MAX_PARAMS 16
#define M_NOTE_START '\x14'

// Styles font's chain for face and returns the font that draws it.
static const FONT *M_SetFace(const FONT *const font, const uint32_t face)
{
    TTF_FontStyleFlags flags = TTF_STYLE_NORMAL;
    if ((face & TEXT_FACE_BOLD) != 0) {
        flags |= TTF_STYLE_BOLD;
    }
    if ((face & TEXT_FACE_ITALIC) != 0) {
        flags |= TTF_STYLE_ITALIC;
    }
    if ((face & TEXT_FACE_UNDERLINE) != 0) {
        flags |= TTF_STYLE_UNDERLINE;
    }
    const FONT *const drawn = Font_GetFace(font, (face & TEXT_FACE_BOLD) != 0);
    for (const FONT *f = drawn; f != nullptr; f = Font_GetFallback(f)) {
        // A bold face is bold already, whatever its style bits say.
        const TTF_FontStyleFlags own =
            f == drawn && drawn != font ? flags & ~TTF_STYLE_BOLD : flags;
        if (TTF_GetFontStyle(Font_GetTtf(f)) != own) {
            TTF_SetFontStyle(Font_GetTtf(f), own);
        }
    }
    return drawn;
}

static RESULT M_Measure(
    const FONT *const font, const char *const text, const size_t size,
    const TEXT_STYLE *const style, int32_t *const width, int32_t *const height)
{
    *width = 0;
    *height = 0;
    FAIL_IF(
        font == nullptr || text == nullptr || style == nullptr
            || !isfinite(style->width_scale) || style->width_scale <= 0.0f
            || style->shadow_x == INT32_MIN || style->shadow_y == INT32_MIN,
        "Invalid text or style");
    if (size == 0) {
        return OK;
    }
    const FONT *const drawn = M_SetFace(font, style->face);
    int natural_width;
    int natural_height;
    MUST(TextGlyphs_Measure(
        drawn, text, size, style->gdi_raster, &natural_width, &natural_height));
    const double scaled_width =
        ceil(natural_width * (double)style->width_scale);
    FAIL_IF(
        scaled_width > INT32_MAX || natural_width < 0 || natural_height < 0,
        "Text dimensions exceed the image limit");
    *width = (int32_t)scaled_width;
    *height = natural_height;
    return OK;
}

static void M_Composite(
    IMAGE *const destination, const SDL_Surface *const source,
    const int32_t width, const int32_t x, const int32_t y,
    const GFX_COLOR color)
{
    for (int32_t row = 0; row < source->h; row++) {
        if (y + row < 0 || y + row >= destination->height) {
            continue;
        }
        const uint8_t *const pixels = (const uint8_t *)source->pixels
            + (size_t)row * (size_t)source->pitch;
        for (int32_t column = 0; column < width; column++) {
            if (x + column < 0 || x + column >= destination->width) {
                continue;
            }
            const int32_t sample =
                (int32_t)((int64_t)column * source->w / width);
            const uint32_t alpha =
                (pixels[(size_t)sample * 4 + 3] * color.alpha + 127u) / 255u;
            const size_t pixel = (size_t)(y + row) * (size_t)destination->width
                + (size_t)(x + column);
            uint8_t *const out = destination->pixels + pixel * 4;
            const uint32_t remaining = out[3] * (255u - alpha);
            const uint32_t total = alpha * 255u + remaining;
            if (total == 0) {
                continue;
            }
            const uint8_t channels[3] = { color.red, color.green, color.blue };
            for (int32_t channel = 0; channel < 3; channel++) {
                const uint32_t sum = channels[channel] * alpha * 255u
                    + out[channel] * remaining + total / 2u;
                out[channel] = (uint8_t)(sum / total);
            }
            out[3] = (uint8_t)((total + 127u) / 255u);
        }
    }
}

// Composites source, which begins left from the pen's start, with the pen
// at x.
static void M_CompositeRun(
    IMAGE *const destination, const SDL_Surface *const source,
    const int32_t left, const float width_scale, const int32_t x,
    const int32_t y, const GFX_COLOR color)
{
    const double width = ceil(source->w * (double)width_scale);
    if (width <= INT32_MAX) {
        const int32_t start = (int32_t)lround(left * (double)width_scale);
        M_Composite(destination, source, (int32_t)width, x + start, y, color);
    }
}

typedef struct {
    const char *text;
    size_t size;
    uint32_t face;
    int32_t x;
    int32_t width;
    bool draw;
} M_PIECE;

typedef ARRAY(M_PIECE) M_PIECES;

typedef struct {
    const char *start;
    size_t size;
} M_PARAM;

typedef struct {
    TEXT_TABS *tabs;
    int32_t pen;
    int32_t tab;
    bool last;
} M_LINE;

typedef struct {
    M_PIECES pieces;
    int32_t width;
    int32_t height;
    bool plain;
} M_LAYOUT;

static size_t M_MatchMarkup(
    const char *const text, const size_t size, M_PARAM *const params,
    int32_t *const count)
{
    int32_t depth = 0;
    const char *start = text + 1;
    *count = 0;
    for (size_t i = 1; i < size; i++) {
        const char c = text[i];
        depth += c == '<';
        depth -= c == '>';
        if ((depth == 0 && c == '$') || depth == -1) {
            if (*count < M_MAX_PARAMS) {
                params[*count] =
                    (M_PARAM) { start, (size_t)(text + i - start) };
                (*count)++;
            }
            start = text + i + 1;
            if (depth == -1) {
                return *count >= 2 ? i + 1 : 0;
            }
        }
    }
    return 0;
}

static uint32_t M_ParseFace(const M_PARAM *const command, uint32_t face)
{
    for (size_t i = 0; i < command->size; i++) {
        switch (command->start[i]) {
        case 'b':
            face |= TEXT_FACE_BOLD;
            break;
        case 'i':
            face |= TEXT_FACE_ITALIC;
            break;
        case 'u':
            face |= TEXT_FACE_UNDERLINE;
            break;
        default:
            break;
        }
    }
    return face;
}

static RESULT M_MeasurePiece(
    const FONT *const font, const TEXT_STYLE *const style,
    M_LAYOUT *const layout, M_PIECE *const piece)
{
    TEXT_STYLE face = *style;
    face.face = piece->face;
    int32_t height;
    MUST(M_Measure(
        font, piece->text, piece->size, &face, &piece->width, &height));
    if (height > layout->height) {
        layout->height = height;
    }
    return OK;
}

static RESULT M_FindColumnEnd(
    const FONT *const font, const TEXT_STYLE *const style,
    M_LAYOUT *const layout, const M_PARAM *const params, const int32_t count,
    const M_PIECE *const piece, const M_LINE *const line, int32_t *const end)
{
    const int32_t pen = line->pen;
    const TEXT_TABS *const tabs = line->tabs;
    const int32_t stops = tabs != nullptr ? tabs->count : 0;
    *end = pen + piece->width;
    if (count > 2 && params[2].size > 0) {
        M_PIECE column = {
            .text = params[2].start,
            .size = params[2].size,
            .face = piece->face,
        };
        MUST(M_MeasurePiece(font, style, layout, &column));
        *end = pen + column.width;
    } else if (count > 2) {
        if (style->line_width > 0) {
            *end = style->line_width;
        }
    } else if (line->tab < stops) {
        *end = tabs->stops[line->tab];
    } else if (stops > 0 && line->last && style->line_width > 0) {
        *end = style->line_width;
    }
    return OK;
}

static RESULT M_SetTabStop(
    const FONT *const font, const TEXT_STYLE *const style,
    M_LAYOUT *const layout, const M_PARAM *const params, const int32_t count,
    const M_PIECE *const piece, const M_LINE *const line, int32_t *const end)
{
    int32_t widest = piece->width;
    for (int32_t i = 2; i < count; i++) {
        M_PIECE column = {
            .text = params[i].start,
            .size = params[i].size,
            .face = piece->face,
        };
        MUST(M_MeasurePiece(font, style, layout, &column));
        if (column.width > widest) {
            widest = column.width;
        }
    }
    *end = line->pen + widest;
    TEXT_TABS *const tabs = line->tabs;
    if (tabs != nullptr && line->tab < TEXT_TAB_STOP_COUNT) {
        while (tabs->count < line->tab) {
            tabs->stops[tabs->count++] = 0;
        }
        tabs->stops[line->tab] = *end;
        if (tabs->count <= line->tab) {
            tabs->count = line->tab + 1;
        }
    }
    return OK;
}

static RESULT M_PlaceCommand(
    const FONT *const font, const TEXT_STYLE *const style,
    M_LAYOUT *const layout, const M_PARAM *const params, const int32_t count,
    M_LINE *const line)
{
    M_PIECE piece = {
        .text = params[1].start,
        .size = params[1].size,
        .face = M_ParseFace(&params[0], style->face),
        .draw = true,
    };
    MUST(M_MeasurePiece(font, style, layout, &piece));
    int32_t column_end;
    MUST(M_FindColumnEnd(
        font, style, layout, params, count, &piece, line, &column_end));
    int32_t x = line->pen;
    bool aligned = false;
    for (size_t i = 0; i < params[0].size; i++) {
        switch (params[0].start[i]) {
        case 's':
            column_end = x;
            piece.draw = false;
            aligned = true;
            break;
        case 't':
            MUST(M_SetTabStop(
                font, style, layout, params, count, &piece, line, &column_end));
            aligned = true;
            break;
        case 'l':
            aligned = true;
            break;
        case 'c':
            x += (column_end - x) / 2 - piece.width / 2;
            aligned = true;
            break;
        case 'r':
            x = column_end - piece.width;
            aligned = true;
            break;
        default:
            break;
        }
    }
    piece.x = x;
    Array_Append(&layout->pieces, piece);
    line->pen = x + (aligned ? column_end - x : piece.width);
    line->tab += aligned;
    return OK;
}

static RESULT M_Layout(
    const FONT *const font, const char *const text,
    const TEXT_STYLE *const style, TEXT_TABS *const tabs,
    M_LAYOUT *const layout)
{
    *layout = (M_LAYOUT) {};
    Array_Create(&layout->pieces, &g_HeapAllocator);
    FAIL_IF(text == nullptr || style == nullptr, "Invalid text or style");
    const char *const note = strchr(text, M_NOTE_START);
    const size_t size = note != nullptr ? (size_t)(note - text) : strlen(text);
    M_LINE line = { .tabs = tabs };
    size_t i = 0;
    const char *run_start = nullptr;
    int32_t run_pen = 0;
    int32_t run_piece = -1;
    while (i < size) {
        M_PARAM params[M_MAX_PARAMS];
        int32_t count;
        const size_t matched = text[i] == '<'
            ? M_MatchMarkup(text + i, size - i, params, &count)
            : 0;
        if (matched > 0) {
            run_start = nullptr;
            run_piece = -1;
            line.last = i + matched >= size;
            MUST(M_PlaceCommand(font, style, layout, params, count, &line));
            i += matched;
            continue;
        }
        const char *const next = memchr(text + i + 1, '<', size - i - 1);
        const size_t run =
            next != nullptr ? (size_t)(next - text) - i : size - i;
        if (run_start == nullptr) {
            run_start = text + i;
            run_pen = line.pen;
        }
        i += run;
        M_PIECE piece = {
            run_start, (size_t)(text + i - run_start), style->face, run_pen, 0,
            true,
        };
        MUST(M_MeasurePiece(font, style, layout, &piece));
        if (run_piece >= 0) {
            layout->pieces.items[run_piece] = piece;
        } else {
            run_piece = layout->pieces.count;
            Array_Append(&layout->pieces, piece);
        }
        line.pen = run_pen + piece.width;
    }
    layout->plain = note == nullptr && layout->pieces.count == 1
        && layout->pieces.items[0].text == text
        && layout->pieces.items[0].size == size;
    int32_t right = line.pen;
    for (int32_t j = 0; j < layout->pieces.count; j++) {
        const M_PIECE *const piece = &layout->pieces.items[j];
        if (piece->draw && piece->x + piece->width > right) {
            right = piece->x + piece->width;
        }
    }
    layout->width = right > 0 ? right : 0;
    return OK;
}

static RESULT M_DrawPieces(
    const FONT *const font, const M_LAYOUT *const layout,
    const TEXT_STYLE *const style, IMAGE *const image, const int32_t x,
    const int32_t y, const GFX_COLOR color)
{
    for (int32_t i = 0; i < layout->pieces.count; i++) {
        const M_PIECE *const piece = &layout->pieces.items[i];
        if (!piece->draw || piece->size == 0) {
            continue;
        }
        const FONT *const drawn = M_SetFace(font, piece->face);
        SDL_Surface *surface;
        int32_t left;
        MUST(TextGlyphs_Render(
            drawn, piece->text, piece->size, style->gdi_raster, &surface,
            &left));
        M_CompositeRun(
            image, surface, left, style->width_scale, x + piece->x, y, color);
        SDL_DestroySurface(surface);
    }
    return OK;
}

static RESULT M_LayoutSize(
    const M_LAYOUT *const layout, const TEXT_STYLE *const style,
    int32_t *const width, int32_t *const height)
{
    *width = layout->width;
    *height = layout->height;
    if (*width != 0 && *height != 0 && style->shadow.alpha != 0) {
        const int64_t full_width = (int64_t)*width + llabs(style->shadow_x);
        const int64_t full_height = (int64_t)*height + llabs(style->shadow_y);
        FAIL_IF(
            full_width > INT32_MAX || full_height > INT32_MAX
                || full_width * full_height > INT32_MAX / 4,
            "Text shadow exceeds the image limit");
        *width = (int32_t)full_width;
        *height = (int32_t)full_height;
    }
    return OK;
}

TEXT_STYLE Text_GetDefaultStyle(void)
{
    return (TEXT_STYLE) {
        .width_scale = 1.0f,
        .color = { 255, 255, 255, 255 },
    };
}

RESULT Text_Measure(
    const FONT *const font, const char *const text,
    const TEXT_STYLE *const style, int32_t *const width, int32_t *const height)
{
    FAIL_IF(text == nullptr, "Invalid text or style");
    MUST(M_Measure(font, text, strlen(text), style, width, height));
    if (*width != 0 && style->shadow.alpha != 0) {
        const int64_t full_width = (int64_t)*width + llabs(style->shadow_x);
        const int64_t full_height = (int64_t)*height + llabs(style->shadow_y);
        FAIL_IF(
            full_width > INT32_MAX || full_height > INT32_MAX,
            "Text shadow exceeds the image limit");
        *width = (int32_t)full_width;
        *height = (int32_t)full_height;
    }
    return OK;
}

// Checks that the style's lead fits before a line of the given width.
static RESULT M_CheckLead(const TEXT_STYLE *const style, const int32_t width)
{
    FAIL_IF(style->lead < 0, "Negative text lead");
    FAIL_IF(
        (int64_t)width + style->lead > INT32_MAX,
        "Text lead exceeds the image limit");
    return OK;
}

RESULT Text_Render(
    const FONT *const font, const char *const text,
    const TEXT_STYLE *const style, const ALLOCATOR *const allocator,
    IMAGE *const out)
{
    *out = (IMAGE) {};
    FAIL_IF(allocator == nullptr, "Missing text image allocator");
    int32_t width = 0;
    int32_t height = 0;
    MUST(Text_Measure(font, text, style, &width, &height));
    if (width == 0 || height == 0) {
        return OK;
    }
    MUST(M_CheckLead(style, width));
    SDL_Surface *surface;
    int32_t left;
    const FONT *const drawn = M_SetFace(font, style->face);
    MUST(TextGlyphs_Render(
        drawn, text, strlen(text), style->gdi_raster, &surface, &left));
    const bool shadow = style->shadow.alpha != 0;
    const int32_t shadow_x = shadow ? style->shadow_x : 0;
    const int32_t shadow_y = shadow ? style->shadow_y : 0;
    const int32_t origin_x = style->lead + (shadow_x < 0 ? -shadow_x : 0);
    const int32_t origin_y = shadow_y < 0 ? -shadow_y : 0;
    const double scale = style->width_scale;
    const double glyph_width = ceil((surface->w + left) * scale);
    if (!isfinite(glyph_width) || glyph_width > INT32_MAX) {
        SDL_DestroySurface(surface);
        return FAIL("Rendered text exceeds the image limit");
    }
    const int64_t full_width =
        (int64_t)glyph_width + llabs(shadow_x) + style->lead;
    const int64_t full_height = (int64_t)surface->h + llabs(shadow_y);
    if (full_width > INT32_MAX || full_height > INT32_MAX
        || full_width * full_height > INT32_MAX / 4) {
        SDL_DestroySurface(surface);
        return FAIL("Rendered text exceeds the image limit");
    }
    IMAGE image =
        Image_Create((int32_t)full_width, (int32_t)full_height, allocator);
    if (shadow) {
        M_CompositeRun(
            &image, surface, left, style->width_scale, origin_x + shadow_x,
            origin_y + shadow_y, style->shadow);
    }
    M_CompositeRun(
        &image, surface, left, style->width_scale, origin_x, origin_y,
        style->color);
    SDL_DestroySurface(surface);
    *out = image;
    return OK;
}

RESULT Text_MeasureMarkup(
    const FONT *const font, const char *const text,
    const TEXT_STYLE *const style, TEXT_TABS *const tabs, int32_t *const width,
    int32_t *const height)
{
    *width = 0;
    *height = 0;
    M_LAYOUT layout;
    RESULT result = M_Layout(font, text, style, tabs, &layout);
    if (IS_OK(result)) {
        result = layout.plain //
            ? Text_Measure(font, text, style, width, height)
            : M_LayoutSize(&layout, style, width, height);
    }
    Array_Free(&layout.pieces);
    return result;
}

RESULT Text_RenderMarkup(
    const FONT *const font, const char *const text,
    const TEXT_STYLE *const style, TEXT_TABS *const tabs,
    const ALLOCATOR *const allocator, IMAGE *const out)
{
    *out = (IMAGE) {};
    FAIL_IF(allocator == nullptr, "Missing text image allocator");
    M_LAYOUT layout;
    RESULT result = M_Layout(font, text, style, tabs, &layout);
    int32_t width = 0;
    int32_t height = 0;
    if (IS_OK(result) && layout.plain) {
        Array_Free(&layout.pieces);
        return Text_Render(font, text, style, allocator, out);
    }
    if (IS_OK(result)) {
        result = M_LayoutSize(&layout, style, &width, &height);
    }
    if (IS_OK(result)) {
        result = M_CheckLead(style, width);
    }
    if (!IS_OK(result) || width == 0 || height == 0) {
        Array_Free(&layout.pieces);
        return result;
    }
    width += style->lead;
    IMAGE image = Image_Create(width, height, allocator);
    const bool shadow = style->shadow.alpha != 0;
    const int32_t origin_x =
        style->lead + (shadow && style->shadow_x < 0 ? -style->shadow_x : 0);
    const int32_t origin_y =
        shadow && style->shadow_y < 0 ? -style->shadow_y : 0;
    if (shadow) {
        result = M_DrawPieces(
            font, &layout, style, &image, origin_x + style->shadow_x,
            origin_y + style->shadow_y, style->shadow);
    }
    if (IS_OK(result)) {
        result = M_DrawPieces(
            font, &layout, style, &image, origin_x, origin_y, style->color);
    }
    Array_Free(&layout.pieces);
    if (!IS_OK(result)) {
        Image_Free(&image);
        return result;
    }
    *out = image;
    return OK;
}

static const uint8_t m_Intensities[17] = {
    0,   77,  104, 124, 140, 154, 167, 178, 189,
    199, 208, 217, 225, 233, 240, 248, 255,
};

static uint8_t M_Expand(const int32_t value, const int32_t bits)
{
    return (uint8_t)((value << (8 - bits)) | (value >> (2 * bits - 8)));
}

static const int16_t m_Weights[17] = {
    0,   77,  105, 125, 141, 155, 168, 180, 190,
    200, 209, 218, 226, 234, 241, 249, 256,
};

static uint8_t M_Paint(
    const uint8_t destination, const uint8_t color, const int32_t level,
    const int32_t bits)
{
    const int32_t mask = (0xff << (8 - bits)) & 0xff;
    const int32_t surface = destination & mask;
    const int32_t text = color & mask;
    const int32_t value = text >= surface
        ? surface + (text - surface) * m_Weights[level] / 256
        : text + (surface - text) * m_Weights[16 - level] / 256;
    return M_Expand(value >> (8 - bits), bits);
}

uint8_t Text_GdiIntensity(const uint8_t coverage)
{
    const int32_t level = (coverage * 16 + 127) / 255;
    return level <= 1 ? 0 : m_Intensities[level];
}

void Text_StampGdi(
    IMAGE *const surface, const IMAGE *const glyphs, const int32_t x,
    const int32_t y, const GFX_COLOR color, const int32_t bits)
{
    const uint8_t rgb[3] = { color.red, color.green, color.blue };
    for (int32_t row = 0; row < glyphs->height; row++) {
        const int32_t target_y = row + y;
        if (target_y < 0 || target_y >= surface->height) {
            continue;
        }
        for (int32_t column = 0; column < glyphs->width; column++) {
            const int32_t target_x = column + x;
            const size_t at =
                (size_t)row * (size_t)glyphs->width + (size_t)column;
            const uint8_t coverage = glyphs->pixels[at * 4 + 3];
            const int32_t level = (coverage * 16 + 127) / 255;
            if (level <= 1 || target_x < 0 || target_x >= surface->width) {
                continue;
            }
            const size_t target =
                (size_t)target_y * (size_t)surface->width + (size_t)target_x;
            uint8_t *const pixel = surface->pixels + target * 4;
            for (int32_t i = 0; i < 3; i++) {
                pixel[i] = M_Paint(pixel[i], rgb[i], level, bits);
            }
            pixel[3] = 255;
        }
    }
}
