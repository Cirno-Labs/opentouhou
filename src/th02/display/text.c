#include "th02/display/text.h"

#include "core/base/assert.h"

#include <string.h>

// The DOS console as the game leaves it in text RAM.
typedef struct {
    uint8_t attribute;
    uint8_t cursor_column;
    uint8_t cursor_row;
} TRAM_CONSOLE;

static TEXT_DISPLAY m_Text;
static TRAM_CONSOLE m_Console;
static GAIJI m_Gaiji;

const TEXT_DISPLAY *const g_Text = &m_Text;
const GAIJI *const g_TextGaiji = &m_Gaiji;

// Writes a half-cell at index cells from the top left, dropping cells past
// the visible layer.
static void M_Put(
    const size_t index, const uint16_t rows[16], const bool right,
    const uint16_t attribute)
{
    if (index >= TRAM_ROWS * TRAM_COLUMNS) {
        return;
    }
    TEXT_CELL *const cell =
        &m_Text.cells[index / TRAM_COLUMNS][index % TRAM_COLUMNS];
    cell->attribute = (uint8_t)attribute;
    for (size_t y = 0; y < 16; y++) {
        cell->rows[y] = (uint8_t)(right ? rows[y] : rows[y] >> 8);
    }
}

static void M_PutGlyph(
    const size_t index, const TEXT_GLYPH *const glyph, const uint16_t attribute)
{
    for (size_t half = 0; half < glyph->advance / 8u; half++) {
        M_Put(index + half, glyph->rows, half != 0, attribute);
    }
}

static uint8_t M_Gaiji(const char code)
{
    if (code == ' ') {
        return GAIJI_BLANK;
    }
    if (code >= '0' && code <= '9') {
        return (uint8_t)(GAIJI_DIGIT_0 + (code - '0'));
    }
    ASSERT(code >= 'A' && code <= 'Z');
    const char letter = code == 'M' ? 'N' : code == 'N' ? 'M' : code;
    return (uint8_t)(GAIJI_LETTER_A + (letter - 'A'));
}

void Text_InitRam(void)
{
    memset(&m_Text, 0, sizeof(m_Text));
    m_Text.visible = true;
}

void Text_SetVisible(const bool visible)
{
    m_Text.visible = visible;
}

void Text_Clear(const uint8_t attribute)
{
    memset(m_Text.cells, 0, sizeof(m_Text.cells));
    Text_FillAttributes(0, 0, TRAM_COLUMNS - 1, TRAM_ROWS - 1, attribute);
}

void Text_PutGaiji(
    const uint16_t x, const uint16_t y, const uint16_t glyph,
    const uint16_t attribute)
{
    const size_t index = (size_t)y * TRAM_COLUMNS + x;
    M_Put(index, m_Gaiji.rows[(uint8_t)glyph], false, attribute);
    M_Put(index + 1, m_Gaiji.rows[(uint8_t)glyph], true, attribute);
}

void Text_PutGaijiString(
    const uint16_t x, const uint16_t y, const uint8_t *glyphs,
    const uint16_t attribute)
{
    for (uint16_t column = x; *glyphs != 0; column += 2) {
        Text_PutGaiji(column, y, *glyphs++, attribute);
    }
}

// The bold font swaps N and M, so N maps to 0xb6.
TEXT_GAIJI Text_ToGaiji(const char *const text)
{
    TEXT_GAIJI gaiji = {};
    const size_t length = strlen(text);
    ASSERT(length < sizeof(gaiji.glyphs));
    for (size_t i = 0; i < length; i++) {
        gaiji.glyphs[i] = M_Gaiji(text[i]);
    }
    return gaiji;
}

void Text_FillAttributes(
    const uint16_t left, const uint16_t top, const uint16_t right,
    const uint16_t bottom, const uint16_t attribute)
{
    ASSERT(left <= right && right < TRAM_COLUMNS);
    ASSERT(top <= bottom && bottom < TRAM_ROWS);
    for (size_t y = top; y <= bottom; y++) {
        for (size_t x = left; x <= right; x++) {
            m_Text.cells[y][x].attribute = (uint8_t)attribute;
        }
    }
}

void Text_PutText(
    const uint16_t x, const uint16_t y, const FONTS_TRAM_TEXT *const text,
    const uint16_t source_bytes, const uint16_t attribute)
{
    size_t index = (size_t)y * TRAM_COLUMNS + x;
    uint16_t previous_end = 0;
    for (int32_t i = 0; i < text->count && source_bytes > previous_end; i++) {
        const FONTS_TRAM_GLYPH *const glyph = &text->glyphs[i];
        const bool partial = source_bytes < glyph->source_end;
        const TEXT_GLYPH *const cells =
            partial ? &glyph->partial : &glyph->full;
        M_PutGlyph(index, cells, attribute);
        index += cells->advance / 8u;
        if (partial) {
            break;
        }
        previous_end = glyph->source_end;
    }
}

void Text_PutGlyph(
    const uint16_t column, const uint16_t row, const TEXT_GLYPH *const glyph,
    const uint16_t attribute)
{
    ASSERT(column < TRAM_COLUMNS && row < TRAM_ROWS);
    ASSERT(attribute <= UINT8_MAX);
    ASSERT(glyph->advance == 8 || glyph->advance == 16);
    ASSERT(column + glyph->advance / 8 <= TRAM_COLUMNS);
    M_PutGlyph((size_t)row * TRAM_COLUMNS + column, glyph, attribute);
}

void Text_InitConsole(const uint8_t attribute)
{
    memset(&m_Console, 0, sizeof(m_Console));
    m_Console.attribute = attribute;
}

void Text_ClearConsole(void)
{
    Text_Clear(m_Console.attribute);
    m_Console.cursor_column = m_Console.cursor_row = 0;
}

void Text_SetGaiji(const GAIJI *const gaiji)
{
    m_Gaiji = *gaiji;
}

void Text_AdvanceBlink(void)
{
    m_Text.blink_frame = (m_Text.blink_frame + 1) & 127;
}

void Text_SampleClock(const uint64_t microseconds)
{
    // The 21.0526 MHz dot clock scans 848 by 440 dots per refresh. The
    // display starts its first refresh at time zero.
    const uint64_t frames = microseconds / 1865600000ULL * 105263ULL
        + microseconds % 1865600000ULL * 105263ULL / 1865600000ULL;
    m_Text.blink_frame = (frames + 1) & 127;
}

RESULT Text_RegisterGaiji(GAIJI *const bank, const BFNT *const font)
{
    FAIL_IF(
        font->width != 16 || font->height != 16 || font->count != 256
            || font->first != 0 || font->bits_per_pixel != 1
            || font->has_palette || font->pixels == nullptr,
        "Invalid gaiji font");
    for (size_t pixel = 0; pixel < 256 * 16 * 16; pixel++) {
        FAIL_IF(font->pixels[pixel] > 1, "Invalid gaiji mask pixel");
    }
    for (size_t glyph = 0; glyph < 256; glyph++) {
        for (size_t y = 0; y < 16; y++) {
            uint16_t row = 0;
            for (size_t x = 0; x < 16; x++) {
                row |= (uint16_t)font->pixels[glyph * 256 + y * 16 + x]
                    << (15 - x);
            }
            bank->rows[glyph][y] = row;
        }
    }
    return OK;
}

void Text_Scanout(uint8_t *const pixels, const size_t stride)
{
    ASSERT(stride >= 640);
    const bool blink_visible = m_Text.blink_frame >= 32;
    for (size_t row = 0; row < TRAM_ROWS; row++) {
        const TEXT_CELL *const cells = m_Text.cells[row];
        for (size_t y = 0; y < 16; y++) {
            uint8_t *const line = pixels + (row * 16 + y) * stride;
            memset(line, 0, 640);
            if (!m_Text.visible) {
                continue;
            }
            for (size_t x = 0; x < TRAM_COLUMNS; x++) {
                const uint8_t attribute = cells[x].attribute;
                const bool shown = (attribute & TRAM_VISIBLE) != 0
                    && ((attribute & TRAM_BLINK) == 0 || blink_visible);
                const uint8_t mask = shown ? cells[x].rows[y] : 0;
                for (size_t dot = 0; dot < 8; dot++) {
                    const bool covered = (mask & (0x80u >> dot)) != 0;
                    line[x * 8 + dot] =
                        covered != ((attribute & TRAM_REVERSE) != 0)
                        ? (attribute >> 5) + 1
                        : 0;
                }
            }
            if (y == 15) {
                for (size_t x = 0; x < TRAM_COLUMNS; x++) {
                    if ((cells[x].attribute & TRAM_UNDERLINE) != 0) {
                        for (size_t dot = x * 8 + 4;
                             dot < x * 8 + 12 && dot < 640; dot++) {
                            line[dot] = (cells[dot / 8].attribute >> 5) + 1;
                        }
                    }
                }
            }
            for (size_t x = 0; x < TRAM_COLUMNS; x++) {
                if ((cells[x].attribute & TRAM_VERTICAL_LINE) != 0) {
                    line[x * 8 + 4] = (cells[x].attribute >> 5) + 1;
                }
            }
        }
    }
}

void Text_PutNumber(
    const uint16_t left, const uint16_t top, const uint8_t digits,
    const int32_t value, const uint8_t attribute, const bool show_zero)
{
    ASSERT(digits <= 8);
    if (digits == 0) {
        return;
    }
    int32_t divisor = 10000000;
    for (uint8_t remaining = 8; remaining > digits; remaining--) {
        divisor /= 10;
    }
    bool significant = false;
    for (uint8_t i = 0; i < digits; i++) {
        const int32_t digit = (value / divisor) % 10;
        divisor /= 10;
        significant |= digit != 0;
        if (significant || (show_zero && i == digits - 1)) {
            Text_PutGaiji(
                (uint16_t)(left + i * 2), top, (uint8_t)(GAIJI_DIGIT_0 + digit),
                attribute);
        }
    }
}
