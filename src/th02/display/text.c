#include "th02/display/text.h"

#include "core/base/assert.h"

#include <string.h>

// The DOS console as the game leaves it in text RAM.
typedef struct {
    uint8_t attribute;
    uint8_t cursor_column;
    uint8_t cursor_row;
} TEXT_CONSOLE;

static TEXT_DISPLAY m_Text;
static TEXT_CONSOLE m_Console;
static TEXT_GLYPH m_Gaiji[256];
static TEXT_FALLBACK m_Fallback;

const TEXT_DISPLAY *const g_Text = &m_Text;
const TEXT_GLYPH *const g_TextGaiji = m_Gaiji;

// Writes a half-cell at index cells from the top left, dropping cells past
// the visible layer.
static void M_Put(
    const size_t index, const uint16_t rows[16], const bool right,
    const uint16_t attribute)
{
    if (index >= TEXT_ROWS * TEXT_COLUMNS) {
        return;
    }
    TEXT_CELL *const cell =
        &m_Text.cells[index / TEXT_COLUMNS][index % TEXT_COLUMNS];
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

// The gaiji ID of a code point, or zero if the gaiji lack it. The bold
// font swaps N and M, so N maps to 0xb6.
static uint8_t M_GaijiId(const uint32_t code)
{
    if (code == ' ') {
        return GAIJI_BLANK;
    }
    if (code >= '0' && code <= '9') {
        return (uint8_t)(GAIJI_DIGIT_0 + (code - '0'));
    }
    if (code < 'A' || code > 'Z') {
        return 0;
    }
    const uint32_t letter = code == 'M' ? 'N' : code == 'N' ? 'M' : code;
    return (uint8_t)(GAIJI_LETTER_A + (letter - 'A'));
}

// Decodes one UTF-8 character; a byte that starts none reads as itself.
static size_t M_Decode(const char *const text, uint32_t *const out)
{
    const uint8_t first = (uint8_t)text[0];
    size_t length = 1;
    uint32_t value = first;
    if (first >= 0xf0) {
        length = 4;
        value = first & 0x07;
    } else if (first >= 0xe0) {
        length = 3;
        value = first & 0x0f;
    } else if (first >= 0xc0) {
        length = 2;
        value = first & 0x1f;
    }
    for (size_t i = 1; i < length; i++) {
        const uint8_t next = (uint8_t)text[i];
        if ((next & 0xc0) != 0x80) {
            *out = first;
            return 1;
        }
        value = value << 6 | (next & 0x3f);
    }
    *out = value;
    return length;
}

void Text_InitRam(void)
{
    memset(&m_Text, 0, sizeof(m_Text));
    m_Text.visible = true;
}

void Text_ShutdownRam(void)
{
    memset(&m_Text, 0, sizeof(m_Text));
}

void Text_SetVisible(const bool visible)
{
    m_Text.visible = visible;
}

void Text_Clear(const uint16_t attribute)
{
    memset(m_Text.cells, 0, sizeof(m_Text.cells));
    Text_FillAttributes(0, 0, TEXT_COLUMNS - 1, TEXT_ROWS - 1, attribute);
}

void Text_PutGaiji(
    const uint16_t column, const uint16_t row, const uint8_t glyph,
    const uint16_t attribute)
{
    const size_t index = (size_t)row * TEXT_COLUMNS + column;
    M_Put(index, m_Gaiji[glyph].rows, false, attribute);
    M_Put(index + 1, m_Gaiji[glyph].rows, true, attribute);
}

void Text_PutGaijiText(
    const uint16_t column, const uint16_t row, const uint8_t *glyphs,
    const uint16_t attribute)
{
    for (uint16_t cursor = column; *glyphs != 0; cursor += 2) {
        Text_PutGaiji(cursor, row, *glyphs++, attribute);
    }
}

void Text_SetFallback(const TEXT_FALLBACK fallback)
{
    m_Fallback = fallback;
}

size_t Text_NextLabelGlyph(
    const char *const text, const TEXT_GLYPH gaiji[256],
    TEXT_GLYPH *const glyph)
{
    if (*text == 0) {
        return 0;
    }
    uint32_t code_point;
    const size_t size = M_Decode(text, &code_point);
    const uint8_t id = M_GaijiId(code_point);
    if (id != 0) {
        *glyph = gaiji[id];
    } else if (m_Fallback == nullptr || !m_Fallback(code_point, glyph)) {
        memset(glyph, 0, sizeof(*glyph));
    }
    return size;
}

uint16_t Text_PutLabel(
    const uint16_t column, const uint16_t row, const char *text,
    const uint16_t attribute)
{
    uint16_t cursor = column;
    TEXT_GLYPH glyph;
    size_t size;
    while ((size = Text_NextLabelGlyph(text, m_Gaiji, &glyph)) != 0) {
        const size_t index = (size_t)row * TEXT_COLUMNS + cursor;
        M_Put(index, glyph.rows, false, attribute);
        M_Put(index + 1, glyph.rows, true, attribute);
        text += size;
        cursor += 2;
    }
    return cursor;
}

void Text_FillAttributes(
    const uint16_t left, const uint16_t top, const uint16_t right,
    const uint16_t bottom, const uint16_t attribute)
{
    ASSERT(left <= right && right < TEXT_COLUMNS);
    ASSERT(top <= bottom && bottom < TEXT_ROWS);
    for (size_t y = top; y <= bottom; y++) {
        for (size_t x = left; x <= right; x++) {
            m_Text.cells[y][x].attribute = (uint8_t)attribute;
        }
    }
}

void Text_PutText(
    const uint16_t column, const uint16_t row,
    const FONTS_TRAM_TEXT *const text, const uint16_t source_bytes,
    const uint16_t attribute)
{
    size_t index = (size_t)row * TEXT_COLUMNS + column;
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
    ASSERT(column < TEXT_COLUMNS && row < TEXT_ROWS);
    ASSERT(attribute <= UINT8_MAX);
    ASSERT(glyph->advance == 8 || glyph->advance == 16);
    ASSERT(column + glyph->advance / 8 <= TEXT_COLUMNS);
    M_PutGlyph((size_t)row * TEXT_COLUMNS + column, glyph, attribute);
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

void Text_SetGaiji(const TEXT_GLYPH gaiji[256])
{
    memcpy(m_Gaiji, gaiji, sizeof(m_Gaiji));
}

void Text_AdvanceBlink(void)
{
    m_Text.blink_frame = (m_Text.blink_frame + 1) & 127;
}

void Text_SampleClock(const uint64_t microseconds)
{
    // The 21.0526 MHz dot clock scans 848 by 440 dots per refresh. The text
    // GDC counts blink refreshes from power-on and no code resets the count,
    // so its lead on time zero, PMD's start, is boot timing: the 355 DEMO
    // PLAY edges of demo_cycle put it at 15598 to 15753 microseconds.
    const uint64_t time = microseconds + 15676;
    const uint64_t frames = time / 1865600000ULL * 105263ULL
        + time % 1865600000ULL * 105263ULL / 1865600000ULL;
    m_Text.blink_frame = frames & 127;
}

void Text_Scanout(uint8_t *const pixels, const size_t stride)
{
    ASSERT(stride >= 640);
    const bool blink_visible = m_Text.blink_frame >= 32;
    for (size_t row = 0; row < TEXT_ROWS; row++) {
        const TEXT_CELL *const cells = m_Text.cells[row];
        for (size_t y = 0; y < 16; y++) {
            uint8_t *const line = pixels + (row * 16 + y) * stride;
            memset(line, 0, 640);
            if (!m_Text.visible) {
                continue;
            }
            for (size_t x = 0; x < TEXT_COLUMNS; x++) {
                const uint8_t attribute = cells[x].attribute;
                const bool shown = (attribute & TEXT_VISIBLE) != 0
                    && ((attribute & TEXT_BLINK) == 0 || blink_visible);
                const uint8_t mask = shown ? cells[x].rows[y] : 0;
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
                    if ((cells[x].attribute & TEXT_UNDERLINE) != 0) {
                        for (size_t dot = x * 8 + 4;
                             dot < x * 8 + 12 && dot < 640; dot++) {
                            line[dot] = (cells[dot / 8].attribute >> 5) + 1;
                        }
                    }
                }
            }
            for (size_t x = 0; x < TEXT_COLUMNS; x++) {
                if ((cells[x].attribute & TEXT_VERTICAL_LINE) != 0) {
                    line[x * 8 + 4] = (cells[x].attribute >> 5) + 1;
                }
            }
        }
    }
}

void Text_PutNumber(
    const uint16_t column, const uint16_t row, const uint8_t digits,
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
                (uint16_t)(column + i * 2), row,
                (uint8_t)(GAIJI_DIGIT_0 + digit), attribute);
        }
    }
}
