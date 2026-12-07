#include "th03/display/text.h"

#include "core/base/assert.h"

#include <string.h>

static TEXT_DISPLAY m_Text;
const TEXT_DISPLAY *const g_Text = &m_Text;

void Text_InitRam(void)
{
    memset(&m_Text, 0, sizeof(m_Text));
    m_Text.visible = true;
}

void Text_ShutdownRam(void)
{
    memset(&m_Text, 0, sizeof(m_Text));
}

void Text_Clear(const uint16_t attribute)
{
    memset(m_Text.cells, 0, sizeof(m_Text.cells));
    Text_FillAttributes(0, 0, TEXT_COLUMNS - 1, TEXT_ROWS - 1, attribute);
}

void Text_SetVisible(const bool visible)
{
    m_Text.visible = visible;
}

void Text_PutGlyph(
    const uint16_t column, const uint16_t row, const TEXT_GLYPH *const glyph,
    const uint16_t attribute)
{
    ASSERT(column < TEXT_COLUMNS && row < TEXT_ROWS);
    ASSERT(attribute <= UINT8_MAX);
    ASSERT(glyph->advance == 8 || glyph->advance == 16);
    ASSERT(column + glyph->advance / 8 <= TEXT_COLUMNS);
    for (size_t half = 0; half < glyph->advance / 8; half++) {
        TEXT_CELL *const cell = &m_Text.cells[row][column + half];
        cell->attribute = (uint8_t)attribute;
        for (size_t y = 0; y < 16; y++) {
            cell->rows[y] = (uint8_t)(glyph->rows[y] >> (8 - half * 8));
        }
    }
}

void Text_FillAttributes(
    const uint16_t left, const uint16_t top, const uint16_t right,
    const uint16_t bottom, const uint16_t attribute)
{
    ASSERT(attribute <= UINT8_MAX);
    ASSERT(left <= right && right < TEXT_COLUMNS);
    ASSERT(top <= bottom && bottom < TEXT_ROWS);
    for (size_t y = top; y <= bottom; y++) {
        for (size_t x = left; x <= right; x++) {
            m_Text.cells[y][x].attribute = (uint8_t)attribute;
        }
    }
}

void Text_AdvanceBlink(void)
{
    m_Text.blink_frame = (m_Text.blink_frame + 1) & 127;
}

void Text_Scanout(uint8_t *const pixels, const size_t stride)
{
    ASSERT(stride >= 640);
    for (size_t row = 0; row < TEXT_ROWS; row++) {
        for (size_t y = 0; y < 16; y++) {
            uint8_t *const line = pixels + (row * 16 + y) * stride;
            memset(line, 0, 640);
            if (!m_Text.visible) {
                continue;
            }
            for (size_t x = 0; x < TEXT_COLUMNS; x++) {
                const TEXT_CELL *const cell = &m_Text.cells[row][x];
                const uint8_t attribute = cell->attribute;
                const bool shown = (attribute & TEXT_VISIBLE) != 0
                    && ((attribute & TEXT_BLINK) == 0
                        || m_Text.blink_frame >= 32);
                const uint8_t mask = shown ? cell->rows[y] : 0;
                for (size_t dot = 0; dot < 8; dot++) {
                    const bool covered = (mask & (0x80u >> dot)) != 0;
                    line[x * 8 + dot] =
                        covered != ((attribute & TEXT_REVERSE) != 0)
                        ? (attribute >> 5) + 1
                        : 0;
                }
            }
            if (y == 15) {
                for (size_t x = 0; x < TEXT_COLUMNS; x++) {
                    if ((m_Text.cells[row][x].attribute & TEXT_UNDERLINE)
                        != 0) {
                        for (size_t dot = x * 8 + 4;
                             dot < x * 8 + 12 && dot < 640; dot++) {
                            line[dot] =
                                (m_Text.cells[row][dot / 8].attribute >> 5) + 1;
                        }
                    }
                }
            }
            for (size_t x = 0; x < TEXT_COLUMNS; x++) {
                if ((m_Text.cells[row][x].attribute & TEXT_VERTICAL_LINE)
                    != 0) {
                    line[x * 8 + 4] = (m_Text.cells[row][x].attribute >> 5) + 1;
                }
            }
        }
    }
}
