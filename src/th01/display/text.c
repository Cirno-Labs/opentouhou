#include "th01/display/text.h"

#include "core/base/assert.h"

#include <string.h>

static uint8_t m_Pixels[VIDEO_PAGE_SIZE];
static TEXT_DISPLAY m_Text = { m_Pixels, false };
const TEXT_DISPLAY *const g_Text = &m_Text;

static uint8_t M_Index(const uint16_t attribute)
{
    ASSERT(attribute <= 0xff);
    if ((attribute & TEXT_VISIBLE) == 0) {
        return 0;
    }
    return (uint8_t)((attribute >> 5) + 1);
}

static void M_Glyph(const TEXT_GLYPH *const glyph)
{
    ASSERT(glyph != nullptr);
    ASSERT(glyph->width == 8 || glyph->width == 16);
}

void Text_InitRam(void)
{
    memset(m_Pixels, 0, sizeof(m_Pixels));
    m_Text.visible = true;
}

void Text_ShutdownRam(void)
{
    memset(m_Pixels, 0, sizeof(m_Pixels));
    m_Text.visible = false;
}

void Text_SetVisible(const bool visible)
{
    m_Text.visible = visible;
}

void Text_Clear(const uint16_t attribute)
{
    Text_FillAttributes(0, 0, TEXT_COLUMNS - 1, TEXT_ROWS - 1, attribute);
}

void Text_FillAttributes(
    const uint16_t left, const uint16_t top, const uint16_t right,
    const uint16_t bottom, const uint16_t attribute)
{
    ASSERT(left <= right && right < TEXT_COLUMNS);
    ASSERT(top <= bottom && bottom < TEXT_ROWS);
    const uint8_t index = M_Index(attribute);
    const size_t width = (size_t)(right - left + 1) * 8;
    const size_t x = (size_t)left * 8;
    for (size_t y = (size_t)top * 16; y < (size_t)(bottom + 1) * 16; y++) {
        memset(m_Text.pixels + y * VIDEO_WIDTH + x, index, width);
    }
}

static void M_PutGlyph16(
    const TEXT_GLYPH *const glyph, const int32_t left, const int32_t top,
    const uint16_t foreground, const uint16_t background)
{
    M_Glyph(glyph);
    const uint8_t foreground_index = M_Index(foreground);
    const uint8_t background_index = M_Index(background);
    for (int32_t row = 0; row < 16; row++) {
        const int64_t y0 = (int64_t)top + row * 16;
        const int64_t y1 = y0 + 16;
        if (y1 <= 0 || y0 >= VIDEO_HEIGHT) {
            continue;
        }
        for (int32_t column = 0; column < glyph->width; column++) {
            const int64_t x0 = (int64_t)left + column * 16;
            const int64_t x1 = x0 + 16;
            if (x1 <= 0 || x0 >= VIDEO_WIDTH) {
                continue;
            }
            const int64_t clipped_left = x0 < 0 ? 0 : x0;
            const int64_t clipped_right = x1 < VIDEO_WIDTH ? x1 : VIDEO_WIDTH;
            const int64_t clipped_top = y0 < 0 ? 0 : y0;
            const int64_t clipped_bottom =
                y1 < VIDEO_HEIGHT ? y1 : VIDEO_HEIGHT;
            const uint8_t index = (glyph->rows[row] & (0x8000u >> column)) != 0
                ? foreground_index
                : background_index;
            for (int64_t y = clipped_top; y < clipped_bottom; y++) {
                memset(
                    m_Text.pixels + y * VIDEO_WIDTH + clipped_left, index,
                    (size_t)(clipped_right - clipped_left));
            }
        }
    }
}

void Text_PutLine16(
    const TEXT_GLYPH *const *const glyphs, const int32_t count,
    const uint16_t foreground, const uint16_t background)
{
    ASSERT(count >= 0 && count <= 5);
    ASSERT(count == 0 || glyphs != nullptr);
    int32_t width = 0;
    for (int32_t i = 0; i < count; i++) {
        M_Glyph(glyphs[i]);
        width += glyphs[i]->width;
    }
    ASSERT(width <= 40);
    Text_FillAttributes(0, 0, TEXT_COLUMNS - 1, 20, background);
    int32_t left = (VIDEO_WIDTH - width * 16) / 2;
    for (int32_t i = 0; i < count; i++) {
        M_PutGlyph16(glyphs[i], left, 80, foreground, background);
        left += glyphs[i]->width * 16;
    }
}

void Text_PutKanji16Reverse(const TEXT_GLYPH *const glyph)
{
    M_Glyph(glyph);
    ASSERT(glyph->width == 16);
    Text_FillAttributes(0, 0, TEXT_COLUMNS - 1, TEXT_ROWS - 1, TEXT_BLACK);
    M_PutGlyph16(glyph, 192, 80, TEXT_TRANSPARENT, TEXT_BLACK);
}

void Text_Scanout(uint8_t *const pixels, const size_t stride)
{
    ASSERT(stride >= VIDEO_WIDTH);
    for (size_t y = 0; y < VIDEO_HEIGHT; y++) {
        memcpy(
            pixels + y * stride, m_Text.pixels + y * VIDEO_WIDTH, VIDEO_WIDTH);
    }
}
