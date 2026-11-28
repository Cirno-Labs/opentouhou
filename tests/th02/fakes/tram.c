#include "tests/th02/fakes/tram.h"

#include "core/base/assert.h"

#include <string.h>

TRAM fake_Tram;
const TRAM *const g_Tram = &fake_Tram;

static uint16_t M_Segment(const uint16_t y)
{
    return (uint16_t)(0xa000u + y * 10u);
}

static void M_Store(
    const uint16_t segment, const uint16_t offset, const uint16_t word)
{
    const uint32_t address = (uint32_t)segment * 16 + offset;
    if (address >= 0xa0000 && address < 0xa2000) {
        fake_Tram.codes[(address - 0xa0000) / 2] = word;
    } else if (address >= 0xa2000 && address < 0xa4000) {
        fake_Tram.attributes[(address - 0xa2000) / 2] = word;
    }
}

static uint16_t M_GaijiCode(const uint8_t glyph)
{
    return ((uint16_t)(glyph & 127) << 8) | (0x56 + (glyph >> 7));
}

void Text_InitRam(void)
{
    memset(&fake_Tram, 0, sizeof(fake_Tram));
}

void Text_Fill(const uint16_t code, const uint16_t attribute)
{
    for (size_t cell = 0; cell < TRAM_COLUMNS * TRAM_ROWS; cell++) {
        fake_Tram.codes[cell] = code;
        fake_Tram.attributes[cell] = attribute;
    }
}

void Text_PutGaiji(
    const uint16_t x, const uint16_t y, const uint16_t glyph,
    const uint16_t attribute)
{
    const uint16_t segment = M_Segment(y);
    const uint16_t offset = (uint16_t)(x * 2u);
    const uint16_t code = M_GaijiCode((uint8_t)glyph);
    M_Store(segment, (uint16_t)(offset + 0x2000), attribute);
    M_Store(segment, offset, code);
    M_Store(segment, (uint16_t)(offset + 0x2002), attribute);
    M_Store(segment, (uint16_t)(offset + 2), code | 0x8000);
}

void Text_PutGaijiString(
    const uint16_t x, const uint16_t y, const uint8_t *glyphs,
    const uint16_t attribute)
{
    const uint16_t segment = M_Segment(y);
    const uint16_t first = (uint16_t)(x * 2u);
    uint16_t offset = first;
    while (*glyphs != 0) {
        const uint16_t code = M_GaijiCode(*glyphs++);
        M_Store(segment, offset, code);
        offset = (uint16_t)(offset + 2);
        M_Store(segment, offset, code | 0x8000);
        offset = (uint16_t)(offset + 2);
    }
    const size_t count = (uint16_t)(offset - first) / 2;
    offset = (uint16_t)(first + 0x2000);
    for (size_t cell = 0; cell < count; cell++) {
        M_Store(segment, offset, attribute);
        offset = (uint16_t)(offset + 2);
    }
}

void Text_FillAttributes(
    const uint16_t x1, const uint16_t y1, const uint16_t x2, const uint16_t y2,
    const uint16_t attribute)
{
    ASSERT(x1 <= x2 && x2 < TRAM_COLUMNS);
    ASSERT(y1 <= y2 && y2 < TRAM_ROWS);
    for (size_t y = y1; y <= y2; y++) {
        for (size_t x = x1; x <= x2; x++) {
            fake_Tram.attributes[y * TRAM_COLUMNS + x] = attribute;
        }
    }
}

void Text_PutText(
    const uint16_t x, const uint16_t y, const TRAM_TEXT *const text,
    const uint16_t source_bytes, const uint16_t attribute)
{
    const uint16_t segment = M_Segment(y);
    const uint16_t first = (uint16_t)(x * 2u);
    uint16_t offset = first;
    uint16_t previous_end = 0;
    for (int32_t i = 0; i < text->count && source_bytes > previous_end; i++) {
        const TRAM_CHARACTER *const character = &text->characters[i];
        const bool partial = source_bytes < character->source_end;
        const uint16_t code =
            partial ? character->partial_code : character->code;
        M_Store(segment, offset, code);
        offset = (uint16_t)(offset + 2);
        if (character->wide) {
            M_Store(segment, offset, code | 0x80);
            offset = (uint16_t)(offset + 2);
        }
        if (partial) {
            break;
        }
        previous_end = character->source_end;
    }
    const size_t count = (uint16_t)(offset - first) / 2;
    offset = (uint16_t)(first + 0x2000);
    for (size_t cell = 0; cell < count; cell++) {
        M_Store(segment, offset, attribute);
        offset = (uint16_t)(offset + 2);
    }
}

void Text_PutCharacter(
    const uint16_t x, const uint16_t y, const TRAM_CHARACTER *const character,
    const uint16_t attribute)
{
    const uint16_t segment = M_Segment(y);
    const uint16_t offset = (uint16_t)(x * 2u);
    const uint16_t code =
        character->wide ? character->single_code : character->code;
    M_Store(segment, (uint16_t)(offset + 0x2000), attribute);
    M_Store(segment, offset, code);
    if (character->wide) {
        M_Store(segment, (uint16_t)(offset + 0x2002), attribute);
        M_Store(segment, (uint16_t)(offset + 2), code | 0x80);
    }
}

void Text_ConsoleInit(TRAM_CONSOLE *const console, const uint8_t attribute)
{
    memset(console, 0, sizeof(*console));
    console->attribute = attribute;
    console->cursor_visible = true;
    console->system_line_visible = true;
}

void Text_ConsoleClear(TRAM_CONSOLE *const console)
{
    Text_Fill(' ', console->attribute);
    console->cursor_column = console->cursor_row = 0;
}

void Text_DisplayInit(TRAM_DISPLAY *const display, const uint8_t blink_frame)
{
    memset(display, 0, sizeof(*display));
    display->blink_frame = blink_frame & 127;
    display->visible = true;
}

void Text_DisplayVSync(TRAM_DISPLAY *const display)
{
    display->blink_frame = (display->blink_frame + 1) & 127;
}

void Text_DisplayClock(TRAM_DISPLAY *const display, const uint64_t microseconds)
{
    // The 21.0526 MHz dot clock scans 848 by 440 dots per refresh. The
    // display starts its first refresh at time zero.
    const uint64_t frames = microseconds / 1865600000ULL * 105263ULL
        + microseconds % 1865600000ULL * 105263ULL / 1865600000ULL;
    display->blink_frame = (frames + 1) & 127;
}

bool Text_DisplayBlinkVisible(const TRAM_DISPLAY *const display)
{
    return display->blink_frame >= 32;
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

typedef struct {
    uint16_t code;
    uint8_t attribute;
    bool wide;
    bool right;
} TRAM_CELL;

static uint16_t M_Row(
    const GAIJI *const bank, const TRAM_FONT *const font,
    const TRAM_CELL *const cell, const uint8_t y)
{
    const uint8_t column = cell->code & 127;
    if (cell->wide && (column == 0x56 || column == 0x57)) {
        const size_t glyph = (cell->code >> 8) + (column - 0x56) * 128;
        return bank->rows[glyph][y];
    }
    return font->row != nullptr
        ? font->row(font->context, cell->code, cell->wide, y)
        : 0;
}

void Text_Scanout(
    const GAIJI *const bank, const TRAM_FONT *const font,
    const uint16_t first_cell, const bool blink_visible, uint8_t *const pixels,
    const size_t stride)
{
    ASSERT(stride >= 640);
    for (size_t row = 0; row < TRAM_ROWS; row++) {
        TRAM_CELL cells[TRAM_COLUMNS];
        bool gaiji_right = false;
        bool kanji_right = false;
        uint16_t previous = 0;
        for (size_t x = 0; x < TRAM_COLUMNS; x++) {
            const size_t index =
                (first_cell + row * TRAM_COLUMNS + x) % TRAM_PLANE_CELLS;
            const uint16_t code = g_Tram->codes[index];
            TRAM_CELL *const cell = &cells[x];
            *cell = (TRAM_CELL) {
                .code = code & 0x7f7f,
                .attribute = (uint8_t)g_Tram->attributes[index],
            };
            if (kanji_right) {
                cell->code = previous;
                cell->wide = true;
                cell->right = true;
                kanji_right = false;
            } else if ((code >> 8) == 0) {
                cell->code = code;
                gaiji_right = false;
            } else {
                cell->wide = true;
                const uint8_t column = cell->code & 127;
                if (column == 0x56 || column == 0x57) {
                    cell->right = gaiji_right;
                    gaiji_right = !gaiji_right;
                } else {
                    gaiji_right = false;
                    kanji_right = column < 9 || column >= 12;
                }
            }
            previous = cell->code;
        }
        for (uint8_t y = 0; y < 16; y++) {
            uint8_t *const line = pixels + (row * 16 + y) * stride;
            for (size_t x = 0; x < TRAM_COLUMNS; x++) {
                const TRAM_CELL *const cell = &cells[x];
                const uint8_t attribute = cell->attribute;
                const bool shown = (attribute & 1) != 0
                    && ((attribute & 2) == 0 || blink_visible);
                const uint16_t bits = shown ? M_Row(bank, font, cell, y) : 0;
                const uint8_t mask = cell->right ? bits : bits >> 8;
                for (size_t dot = 0; dot < 8; dot++) {
                    const bool covered = (mask & (0x80u >> dot)) != 0;
                    line[x * 8 + dot] = covered != ((attribute & 4) != 0)
                        ? (attribute >> 5) + 1
                        : 0;
                }
            }
            if (y == 15) {
                for (size_t x = 0; x < TRAM_COLUMNS; x++) {
                    if ((cells[x].attribute & 8) != 0) {
                        for (size_t dot = x * 8 + 4;
                             dot < x * 8 + 12 && dot < 640; dot++) {
                            line[dot] = (cells[dot / 8].attribute >> 5) + 1;
                        }
                    }
                }
            }
            for (size_t x = 0; x < TRAM_COLUMNS; x++) {
                if ((cells[x].attribute & 16) != 0) {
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
