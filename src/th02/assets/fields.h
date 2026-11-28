#pragma once

// Text fields: the CP932 strings that the game's files hold, decoded into
// characters for text RAM or rendered into glyph masks for Draw_Text.

#include "th02/display/draw.h"

#include "core/io/reader.h"

typedef struct {
    uint16_t code;
    uint16_t partial_code;
    uint16_t source_end;
    uint16_t single_code;
    uint32_t text_offset;
    bool wide;
} TRAM_CHARACTER;

// Decoded text, owned by its loading allocator.
typedef struct {
    const char *text;
    const TRAM_CHARACTER *characters;
    int32_t count;
    uint16_t source_size;
} TRAM_TEXT;

typedef struct {
    uint16_t selector;
    bool wide;
    const char *text;
    size_t size;
} DRAW_TEXT_CHARACTER;

// Renders one character into sixteen mask rows, bit 15 leftmost.
typedef struct {
    RESULT (*load)(
        void *context, const DRAW_TEXT_CHARACTER *character, uint16_t rows[16]);
    void *context;
} DRAW_TEXT_FONT;

typedef struct {
    TRAM_TEXT cells;
    const DRAW_TEXT_GLYPH *glyphs;
    int32_t count;
} DRAW_TEXT;

// Reads a CP932 field of up to 65535 bytes, all of it even past zero,
// keeping noncanonical selectors.
RESULT Fields_ReadTram(
    READER *reader, size_t byte_size, const ALLOCATOR *allocator,
    TRAM_TEXT *out);

// Reads a CP932 text field, all of it even past zero, rendering each
// character with font.
RESULT Fields_ReadGlyphs(
    READER *reader, size_t byte_size, const DRAW_TEXT_FONT *font,
    const ALLOCATOR *allocator, DRAW_TEXT *out);
