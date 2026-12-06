#include "th01/display/draw.h"

#include "core/base/assert.h"

#include <limits.h>
#include <string.h>

static bool M_Scalar(const uint32_t value)
{
    return value <= 0x10ffff && (value < 0xd800 || value > 0xdfff);
}

static uint32_t M_Normalize(const uint32_t value)
{
    return value < 0x20 || (value >= 0x7f && value <= 0x9f) ? 0x20 : value;
}

uint8_t Draw_GetCellWidth(const uint32_t value)
{
    return value < 0x80 || (value >= 0xff61 && value <= 0xff9f) ? 8 : 16;
}

size_t Draw_DecodeChar(
    const char *const text, const size_t size, uint32_t *const value)
{
    if (size == 0) {
        return 0;
    }
    const uint8_t first = (uint8_t)text[0];
    if (first < 0x80) {
        *value = M_Normalize(first);
        return 1;
    }
    const size_t length = first >= 0xc2 && first <= 0xdf //
        ? 2
        : first >= 0xe0 && first <= 0xef //
            ? 3
            : first >= 0xf0 && first <= 0xf4 //
                ? 4
                : 0;
    if (length == 0 || length > size) {
        return 0;
    }
    uint32_t result = first & (0x7f >> length);
    for (size_t i = 1; i < length; i++) {
        const uint8_t byte = (uint8_t)text[i];
        if ((byte & 0xc0) != 0x80) {
            return 0;
        }
        result = (result << 6) | (byte & 0x3f);
    }
    if (!M_Scalar(result) || (length == 2 && result < 0x80)
        || (length == 3 && result < 0x800)
        || (length == 4 && result < 0x10000)) {
        return 0;
    }
    *value = M_Normalize(result);
    return length;
}

static void M_Style(const DRAW_TEXT_STYLE *const style)
{
    ASSERT(
        style != nullptr && style->weight >= DRAW_TEXT_NORMAL
        && style->weight <= DRAW_TEXT_BLACK && style->spacing >= 0
        && style->spacing <= 7);
}

static uint16_t M_Weight(uint16_t row, const DRAW_TEXT_WEIGHT weight)
{
    if (weight == DRAW_TEXT_HEAVY || weight == DRAW_TEXT_BLACK) {
        row |= (uint16_t)(row << 1);
    }
    if (weight == DRAW_TEXT_BOLD || weight == DRAW_TEXT_BLACK) {
        const uint16_t before = row;
        row |= (uint16_t)(row << 1);
        const uint16_t added = before ^ row;
        row &= (uint16_t)~(added << 1);
    }
    return row;
}

static void M_Fill(
    int64_t left, int64_t top, int64_t right, int64_t bottom,
    const uint8_t color)
{
    left = left < 0 ? 0 : left;
    top = top < 0 ? 0 : top;
    right = right >= VIDEO_WIDTH ? VIDEO_WIDTH - 1 : right;
    bottom = bottom >= VIDEO_HEIGHT ? VIDEO_HEIGHT - 1 : bottom;
    if (left <= right && top <= bottom) {
        Video_FillBox(
            (int32_t)left, (int32_t)top, (int32_t)right, (int32_t)bottom,
            color);
    }
}

const DRAW_TEXT_GLYPH *Draw_FindGlyph(
    const DRAW_TEXT_FONT *const font, const uint32_t code_point)
{
    const uint32_t normalized = M_Normalize(code_point);
    int32_t left = 0;
    int32_t right = font->count;
    while (left < right) {
        const int32_t middle = left + (right - left) / 2;
        const DRAW_TEXT_GLYPH *const glyph = &font->glyphs[middle];
        if (glyph->code_point == normalized) {
            return glyph;
        }
        if (glyph->code_point < normalized) {
            left = middle + 1;
        } else {
            right = middle;
        }
    }
    return nullptr;
}

static int32_t M_Measure(
    const DRAW_TEXT_FONT *const font, const char *const text,
    const DRAW_TEXT_STYLE *const style)
{
    ASSERT(font != nullptr && text != nullptr);
    M_Style(style);
    const size_t size = strlen(text);
    int64_t extent = 0;
    for (size_t offset = 0; offset < size;) {
        uint32_t code_point;
        const size_t length =
            Draw_DecodeChar(text + offset, size - offset, &code_point);
        ASSERT(length != 0);
        const DRAW_TEXT_GLYPH *const glyph = Draw_FindGlyph(font, code_point);
        extent +=
            (glyph != nullptr ? glyph->width : Draw_GetCellWidth(code_point))
            + style->spacing;
        ASSERT(extent - style->spacing <= INT32_MAX);
        offset += length;
    }
    return size == 0 ? 0 : (int32_t)(extent - style->spacing);
}

void Draw_Text(
    const DRAW_TEXT_FONT *const font, const char *const text,
    const int32_t left, const int32_t top, const uint8_t color,
    const DRAW_TEXT_STYLE *const style)
{
    const int32_t width = M_Measure(font, text, style);
    if (width == 0) {
        return;
    }
    if (style->clear_background) {
        M_Fill(
            left, top, (int64_t)left + width - 1,
            (int64_t)top + (style->underline ? 17 : 15), 0);
    }
    if (style->underline) {
        M_Fill(
            left, (int64_t)top + 17, (int64_t)left + width - 1,
            (int64_t)top + 17, 7);
    }
    const size_t size = strlen(text);
    int64_t pen = left;
    for (size_t offset = 0; offset < size;) {
        uint32_t code_point;
        const size_t length =
            Draw_DecodeChar(text + offset, size - offset, &code_point);
        const DRAW_TEXT_GLYPH *const glyph = Draw_FindGlyph(font, code_point);
        const uint8_t cell_width =
            glyph != nullptr ? glyph->width : Draw_GetCellWidth(code_point);
        if (pen > VIDEO_WIDTH - cell_width) {
            break;
        }
        for (int32_t y = 0; y < 16; y++) {
            uint16_t row =
                M_Weight(glyph != nullptr ? glyph->rows[y] : 0, style->weight);
            if (style->reverse) {
                row ^= cell_width == 8 ? 0xff00 : 0xffff;
            }
            const int64_t py = (int64_t)top + y;
            if (py >= 0 && py < VIDEO_HEIGHT) {
                for (int32_t x = 0; x < cell_width; x++) {
                    const int64_t px = pen + x;
                    if ((row & (0x8000u >> x)) != 0 && px >= 0
                        && px < VIDEO_WIDTH) {
                        Video_Pixel((int32_t)px, (int32_t)py, color);
                    }
                }
            }
        }
        pen += cell_width + style->spacing;
        offset += length;
    }
}
