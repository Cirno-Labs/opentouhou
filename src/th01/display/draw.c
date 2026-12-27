#include "th01/display/draw.h"

#include "core/base/assert.h"

#include <limits.h>
#include <string.h>

static void M_Style(const DRAW_TEXT_STYLE *const style)
{
    ASSERT(
        style != nullptr && style->weight >= DRAW_TEXT_NORMAL
        && style->weight <= DRAW_TEXT_BLACK && style->spacing >= 0
        && style->spacing <= 7);
}

// Returns the weighted row; bits 17..16 hold the dots added left of the cell.
static uint32_t M_Weight(uint32_t row, const DRAW_TEXT_WEIGHT weight)
{
    if (weight == DRAW_TEXT_HEAVY || weight == DRAW_TEXT_BLACK) {
        row |= row << 1;
    }
    if (weight == DRAW_TEXT_BOLD || weight == DRAW_TEXT_BLACK) {
        const uint32_t before = row;
        row |= row << 1;
        const uint32_t added = before ^ row;
        row &= ~(added << 1);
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

int32_t Draw_MeasureText(
    const FONTS_TEXT *const font, const char *const text,
    const DRAW_TEXT_STYLE *const style)
{
    ASSERT(font != nullptr && text != nullptr);
    M_Style(style);
    const size_t size = strlen(text);
    int64_t extent = 0;
    for (size_t offset = 0; offset < size;) {
        uint32_t code_point;
        const size_t length =
            FontAssets_DecodeChar(text + offset, size - offset, &code_point);
        ASSERT(length != 0);
        const TEXT_GLYPH *const glyph = FontAssets_FindGlyph(font, code_point);
        const int32_t width = glyph != nullptr
            ? glyph->width
            : FontAssets_GetCellWidth(code_point);
        extent += width + style->spacing;
        ASSERT(extent - style->spacing <= INT32_MAX);
        offset += length;
    }
    return size == 0 ? 0 : (int32_t)(extent - style->spacing);
}

void Draw_Text(
    const FONTS_TEXT *const font, const char *const text, const int32_t left,
    const int32_t top, const uint8_t color, const DRAW_TEXT_STYLE *const style,
    const bool fix_bold)
{
    const int32_t width = Draw_MeasureText(font, text, style);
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
            FontAssets_DecodeChar(text + offset, size - offset, &code_point);
        const TEXT_GLYPH *const glyph = FontAssets_FindGlyph(font, code_point);
        const uint8_t cell_width = glyph != nullptr
            ? glyph->width
            : FontAssets_GetCellWidth(code_point);
        if (pen > VIDEO_WIDTH - cell_width) {
            break;
        }
        // A reverse cell is a filled block, so it has no dots left of it.
        const int32_t lead = fix_bold && !style->reverse ? 2 : 0;
        for (int32_t y = 0; y < 16; y++) {
            uint32_t row =
                M_Weight(glyph != nullptr ? glyph->rows[y] : 0, style->weight);
            if (style->reverse) {
                row ^= cell_width == 8 ? 0xff00 : 0xffff;
            }
            const int64_t py = (int64_t)top + y;
            if (py >= 0 && py < VIDEO_HEIGHT) {
                for (int32_t x = -lead; x < cell_width; x++) {
                    const int64_t px = pen + x;
                    if (((row >> (15 - x)) & 1) != 0 && px >= 0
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
