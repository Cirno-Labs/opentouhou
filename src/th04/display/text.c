#include "th04/display/text.h"

#include "th04/display/video.h"

#include "core/base/assert.h"

#include <string.h>

static TEXT_DISPLAY m_Text;
static const FONT_ROM *m_Font;
static const TEXT_GLYPH *m_Gaiji;

static const uint32_t m_PlaneBases[4] = { 0xa8000, 0xb0000, 0xb8000, 0xe0000 };

const TEXT_DISPLAY *const g_Text = &m_Text;

static void M_BankByte(
    uint16_t words[TEXT_ROWS][TEXT_COLUMNS], const uint32_t offset,
    const uint8_t value)
{
    const size_t cell = offset / 2;
    uint16_t *const word = &words[cell / TEXT_COLUMNS][cell % TEXT_COLUMNS];
    const uint8_t shift = (offset & 1) * 8;
    *word = (uint16_t)((*word & ~(255u << shift)) | ((uint16_t)value << shift));
}

static void M_StoreByte(const uint32_t address, const uint8_t value)
{
    if (address >= 0xa0000 && address < 0xa0000 + 4000) {
        M_BankByte(m_Text.codes, address - 0xa0000, value);
    } else if (address >= 0xa2000 && address < 0xa2000 + 4000) {
        M_BankByte(m_Text.attributes, address - 0xa2000, value);
    } else if (g_Video->pages[g_Video->drawing_page] != nullptr) {
        for (uint8_t plane = 0; plane < 4; plane++) {
            if (address >= m_PlaneBases[plane]
                && address < m_PlaneBases[plane] + 32768) {
                Video_WritePlaneByte(
                    plane, (uint16_t)(address - m_PlaneBases[plane]), value);
                return;
            }
        }
    }
}

static void M_StoreWord(
    const uint16_t segment, const uint16_t offset, const uint16_t value)
{
    const uint32_t address = (uint32_t)segment * 16 + offset;
    M_StoreByte(address, (uint8_t)value);
    M_StoreByte(address + 1, (uint8_t)(value >> 8));
}

static uint16_t M_Segment(const int16_t row)
{
    return (uint16_t)(0xa000u + (uint16_t)row * 10u);
}

static uint16_t M_Code(const TEXT_GLYPH *const glyph)
{
    ASSERT(glyph->advance == 8 || glyph->advance == 16);
    return glyph->advance == 8 //
        ? glyph->selector
        : (uint16_t)(((glyph->selector & 255) << 8)
                     | ((glyph->selector >> 8) - 0x20));
}

static uint16_t M_GaijiCode(const uint8_t glyph)
{
    return (uint16_t)(((glyph & 127) << 8) + 0x56 + (glyph >> 7));
}

static void M_Character(
    const uint16_t segment, uint16_t offset, const uint16_t code,
    const bool wide, const bool gaiji, const uint16_t attribute)
{
    M_StoreWord(segment, (uint16_t)(offset + 0x2000), attribute);
    M_StoreWord(segment, offset, code);
    if (wide) {
        offset = (uint16_t)(offset + 2);
        M_StoreWord(segment, (uint16_t)(offset + 0x2000), attribute);
        M_StoreWord(segment, offset, code | (gaiji ? 0x8000 : 0x80));
    }
}

static void M_Attributes(
    const uint16_t segment, const uint16_t start, const uint16_t end,
    const uint16_t attribute)
{
    const size_t count = (uint16_t)(end - start) >> 1;
    uint16_t offset = (uint16_t)(start + 0x2000);
    for (size_t i = 0; i < count; i++) {
        M_StoreWord(segment, offset, attribute);
        offset = (uint16_t)(offset + 2);
    }
}

static uint8_t M_Row(const uint16_t code, const bool right, const uint8_t y)
{
    const uint8_t column = code & 127;
    const uint8_t cell = (code >> 8) & 127;
    if ((column == 0x56 || column == 0x57) && (code & 0xff00) != 0) {
        const uint16_t glyph = cell + (column - 0x56) * 128;
        return m_Gaiji != nullptr
            ? (uint8_t)(m_Gaiji[glyph].rows[y] >> (right ? 0 : 8))
            : 0;
    }
    if (m_Font == nullptr) {
        return 0;
    }
    const bool wide =
        column >= 1 && column <= 0x5e && cell >= 0x21 && cell <= 0x7e;
    const uint16_t selector =
        wide ? (uint16_t)(((column + 0x20) << 8) | cell) : (uint8_t)code;
    const uint16_t *const rows = FontRom_Cell(m_Font, selector, wide);
    return rows != nullptr ? (uint8_t)(rows[y] >> (wide && right ? 0 : 8)) : 0;
}

void Text_InitRam(void)
{
    memset(&m_Text, 0, sizeof(m_Text));
    m_Text.visible = true;
    m_Font = nullptr;
    m_Gaiji = nullptr;
}

void Text_ShutdownRam(void)
{
    memset(&m_Text, 0, sizeof(m_Text));
    m_Font = nullptr;
    m_Gaiji = nullptr;
}

void Text_SetFont(const TEXT_FONT *const font, const TEXT_GLYPH gaiji[256])
{
    m_Font = font != nullptr ? font->rom : nullptr;
    m_Gaiji = gaiji;
}

void Text_Clear(const uint16_t attribute)
{
    memset(m_Text.codes, 0, sizeof(m_Text.codes));
    Text_FillAttributes(0, 0, TEXT_COLUMNS - 1, TEXT_ROWS - 1, attribute);
}

void Text_SetVisible(const bool visible)
{
    m_Text.visible = visible;
}

void Text_PutGlyph(
    const int16_t column, const int16_t row, const TEXT_GLYPH *const glyph,
    const uint16_t attribute)
{
    M_Character(
        M_Segment(row), (uint16_t)((uint16_t)column * 2u), M_Code(glyph),
        glyph->advance == 16, false, attribute);
}

void Text_PutText(
    const int16_t column, const int16_t row, const FONTS_TEXT *const text,
    const uint16_t attribute)
{
    ASSERT(text->count >= 0);
    const uint16_t segment = M_Segment(row);
    const uint16_t start = (uint16_t)((uint16_t)column * 2u);
    uint16_t offset = start;
    for (size_t i = 0; i < (size_t)text->count; i++) {
        const TEXT_GLYPH *const glyph = &text->glyphs[i];
        const uint16_t code = M_Code(glyph);
        M_StoreWord(segment, offset, code);
        offset = (uint16_t)(offset + 2);
        if (glyph->advance == 16) {
            M_StoreWord(segment, offset, code | 0x80);
            offset = (uint16_t)(offset + 2);
        }
    }
    M_Attributes(segment, start, offset, attribute);
}

void Text_PutGaiji(
    const int16_t column, const int16_t row, const uint8_t glyph,
    const uint16_t attribute)
{
    M_Character(
        M_Segment(row), (uint16_t)((uint16_t)column * 2u), M_GaijiCode(glyph),
        true, true, attribute);
}

void Text_PutGaijiText(
    const int16_t column, const int16_t row, const uint8_t *const glyphs,
    const size_t count, const uint16_t attribute)
{
    const uint16_t segment = M_Segment(row);
    const uint16_t start = (uint16_t)((uint16_t)column * 2u);
    uint16_t offset = start;
    for (size_t i = 0; i < count; i++) {
        const uint16_t code = M_GaijiCode(glyphs[i]);
        M_StoreWord(segment, offset, code);
        offset = (uint16_t)(offset + 2);
        M_StoreWord(segment, offset, code | 0x8000);
        offset = (uint16_t)(offset + 2);
    }
    M_Attributes(segment, start, offset, attribute);
}

void Text_FillAttributes(
    const uint16_t left, const uint16_t top, const uint16_t right,
    const uint16_t bottom, const uint16_t attribute)
{
    ASSERT(
        left <= right && right < TEXT_COLUMNS && top <= bottom
        && bottom < TEXT_ROWS);
    for (size_t row = top; row <= bottom; row++) {
        for (size_t column = left; column <= right; column++) {
            m_Text.attributes[row][column] = attribute;
        }
    }
}

void Text_AdvanceBlink(void)
{
    m_Text.blink_frame = (m_Text.blink_frame + 1) & 127;
}

void Text_Scanout(uint8_t *const pixels, const size_t stride)
{
    ASSERT(stride >= VIDEO_WIDTH);
    for (size_t row = 0; row < TEXT_ROWS; row++) {
        for (size_t y = 0; y < 16; y++) {
            uint8_t *const line = pixels + (row * 16 + y) * stride;
            memset(line, 0, VIDEO_WIDTH);
            if (!m_Text.visible) {
                continue;
            }
            bool right = false;
            uint16_t previous = 0;
            for (size_t column = 0; column < TEXT_COLUMNS; column++) {
                const uint16_t code = m_Text.codes[row][column];
                const uint16_t attribute = m_Text.attributes[row][column];
                const uint8_t jis_row = code & 127;
                const uint8_t cell = (code >> 8) & 127;
                const bool wide = jis_row == 0x56 || jis_row == 0x57
                    || (jis_row >= 1 && jis_row <= 0x5e && cell >= 0x21
                        && cell <= 0x7e);
                if (!wide
                    || (right && (code & 0x7f7f) != (previous & 0x7f7f))) {
                    right = false;
                }
                uint8_t mask =
                    (attribute & TEXT_VISIBLE) != 0 ? M_Row(code, right, y) : 0;
                if ((attribute & TEXT_BLINK) != 0 && m_Text.blink_frame < 32) {
                    mask = 0;
                }
                if ((attribute & TEXT_REVERSE) != 0) {
                    mask ^= 255;
                }
                for (size_t bit = 0; bit < 8; bit++) {
                    if ((mask & (0x80u >> bit)) != 0) {
                        line[column * 8 + bit] = ((attribute >> 5) & 7) + 1;
                    }
                }
                previous = code;
                right = wide && (code & 0xff00) != 0 && !right;
            }
            if (y == 15) {
                for (size_t column = 0; column < TEXT_COLUMNS; column++) {
                    if ((m_Text.attributes[row][column] & TEXT_UNDERLINE)
                        != 0) {
                        for (size_t x = column * 8 + 4;
                             x < column * 8 + 12 && x < VIDEO_WIDTH; x++) {
                            line[x] =
                                ((m_Text.attributes[row][x / 8] >> 5) & 7) + 1;
                        }
                    }
                }
            }
            for (size_t column = 0; column < TEXT_COLUMNS; column++) {
                if ((m_Text.attributes[row][column] & TEXT_VERTICAL_LINE)
                    != 0) {
                    line[column * 8 + 4] =
                        ((m_Text.attributes[row][column] >> 5) & 7) + 1;
                }
            }
        }
    }
}
