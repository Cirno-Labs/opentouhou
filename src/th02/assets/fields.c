#include "th02/assets/fields.h"

#include "core/base/array.h"
#include "core/base/cp932.h"

#include <string.h>

typedef ARRAY(TRAM_CHARACTER) CHARACTER_ARRAY;

static uint16_t M_Code(const uint8_t lead, const uint8_t trail)
{
    uint16_t value = ((uint16_t)(uint8_t)(lead * 2u) << 8) | trail;
    bool carry = trail < 0x9f;
    if (carry) {
        const uint32_t sum = value + 0xfedfu + (trail < 0x80 ? 1u : 0u);
        value = (uint16_t)sum;
        carry = sum > UINT16_MAX;
    }
    const uint8_t low = (uint8_t)((value & 255) - 0xfe - (carry ? 1 : 0));
    value = ((value & 0xff00) | low) & 0x7f7f;
    return (uint16_t)((value >> 8) | (value << 8));
}

static uint16_t M_SingleCode(const uint8_t lead, const uint8_t trail)
{
    uint16_t value = ((uint16_t)(uint8_t)(lead * 2u) << 8) | trail;
    bool carry = trail < 0x9f;
    if (carry) {
        const uint32_t sum = value + 0xfedfu + (trail < 0x80 ? 1u : 0u);
        value = (uint16_t)sum;
        carry = sum > UINT16_MAX;
    }
    value = (uint16_t)(value - 0xdffe - (carry ? 1 : 0)) & 0x7f7f;
    value = (uint16_t)((value >> 8) | (value << 8));
    return (value & 0xff00) | (uint8_t)((value & 255) - 0x20);
}

static RESULT M_Characters(
    const uint8_t *const bytes, const size_t size, const char *const utf8,
    CHARACTER_ARRAY *const characters)
{
    uint32_t text_offset = 0;
    for (size_t offset = 0; offset < size;) {
        const uint8_t first = bytes[offset];
        const bool wide = (first > 0x80 && first <= 0x9f) || first >= 0xe0;
        FAIL_IF(
            wide && (first > 0xfc || offset + 1 >= size),
            "Unsupported or truncated original text character");
        const size_t length = wide ? 2 : 1;
        const TRAM_CHARACTER character = {
            .code = wide ? M_Code(first, bytes[offset + 1]) : first,
            .partial_code = wide ? M_Code(first, 0) : first,
            .source_end = (uint16_t)(offset + length),
            .single_code =
                wide ? M_SingleCode(first, bytes[offset + 1]) : first,
            .text_offset = text_offset,
            .wide = wide,
        };
        Array_Append(characters, character);
        const uint8_t utf8_first = (uint8_t)utf8[text_offset];
        text_offset += utf8_first < 0x80 ? 1 : utf8_first < 0xe0 ? 2 : 3;
        offset += length;
    }
    return OK;
}

RESULT Fields_ReadTram(
    READER *const reader, const size_t byte_size,
    const ALLOCATOR *const allocator, TRAM_TEXT *const out)
{
    *out = (TRAM_TEXT) {};
    MUST(Reader_Result(reader));
    FAIL_IF(
        byte_size > UINT16_MAX || byte_size > Reader_Remaining(reader),
        "Invalid original text field size");
    uint8_t *const bytes = Mem_Alloc(byte_size + 1);
    Reader_ReadBytes(reader, bytes, byte_size);
    bytes[byte_size] = 0;
    RESULT result = Reader_Result(reader);
    char *utf8 = nullptr;
    const size_t size = strlen((const char *)bytes);
    if (IS_OK(result)) {
        result = Cp932_Decode((const char *)bytes, size, &utf8);
    }
    CHARACTER_ARRAY characters;
    Array_Init(&characters, &g_HeapAllocator);
    if (IS_OK(result)) {
        result = M_Characters(bytes, size, utf8, &characters);
    }
    if (IS_OK(result)) {
        const size_t text_size = strlen(utf8) + 1;
        char *const copied_text = Allocator_Alloc(allocator, text_size);
        memcpy(copied_text, utf8, text_size);
        TRAM_CHARACTER *copied_characters = nullptr;
        if (characters.count != 0) {
            const size_t character_size = Mem_ArrSize(
                (size_t)characters.count, sizeof(*characters.items));
            copied_characters = Allocator_Alloc(allocator, character_size);
            memcpy(copied_characters, characters.items, character_size);
        }
        *out = (TRAM_TEXT) { copied_text, copied_characters, characters.count,
                             (uint16_t)size };
    }
    Array_Free(&characters);
    Mem_Free(utf8);
    Mem_Free(bytes);
    return result;
}

typedef struct {
    uint16_t rows[16];
    bool wide;
} CACHED_GLYPH;

static uint16_t M_Jis(const uint8_t lead, const uint8_t trail)
{
    if (!((lead >= 0x81 && lead < 0xa0) || (lead >= 0xe0 && lead < 0xf0))
        || trail < 0x40 || trail >= 0xfd || trail == 0x7f) {
        return 0;
    }
    uint16_t row = (lead - (lead < 0xa0 ? 0x81 : 0xc1)) * 2 + 0x21;
    uint16_t column;
    if (trail >= 0x9f) {
        row++;
        column = trail - 0x7e;
    } else {
        column = trail - (trail < 0x7f ? 0x1f : 0x20);
    }
    return (row << 8) | column;
}

static RESULT M_Resolve(
    const uint8_t *const bytes, const TRAM_TEXT *const cells,
    const DRAW_TEXT_FONT *const font, CACHED_GLYPH *const cached)
{
    FAIL_IF(
        cells->count != 0 && (font == nullptr || font->load == nullptr),
        "Missing graphics text font");
    const size_t text_size = strlen(cells->text);
    size_t previous = 0;
    for (int32_t i = 0; i < cells->count; i++) {
        const TRAM_CHARACTER *const cell = &cells->characters[i];
        const uint8_t first = bytes[previous];
        uint16_t jis;
        if (cell->wide) {
            jis = M_Jis(first, bytes[previous + 1]);
        } else if (first >= 0xa1 && first <= 0xdf) {
            jis = first + 0x2980;
        } else if ((first >= 0x21 && first <= 0x7e) || first == 0xa0) {
            jis = first + 0x2900;
        } else {
            jis = 0x2b21;
        }
        CACHED_GLYPH *const glyph = &cached[i];
        glyph->wide = !(jis >= 0x2921 && jis <= 0x2b7e);
        const size_t end = i + 1 < cells->count
            ? cells->characters[i + 1].text_offset
            : text_size;
        const DRAW_TEXT_CHARACTER character = {
            .selector =
                (uint16_t)(((uint8_t)((jis >> 8) - 0x20) << 8) | (jis & 255)),
            .wide = glyph->wide,
            .text = cells->text + cell->text_offset,
            .size = end - cell->text_offset,
        };
        MUST(font->load(font->context, &character, glyph->rows));
        if (!glyph->wide) {
            for (size_t y = 0; y < 16; y++) {
                glyph->rows[y] &= 0xff00;
            }
        }
        previous = cell->source_end;
    }
    return OK;
}

static void M_Copy(
    const TRAM_TEXT *const cells, const CACHED_GLYPH *const cached,
    const ALLOCATOR *const allocator, DRAW_TEXT *const out)
{
    const size_t text_size = strlen(cells->text) + 1;
    char *const text = Allocator_Alloc(allocator, text_size);
    memcpy(text, cells->text, text_size);
    const size_t count = (size_t)cells->count;
    TRAM_CHARACTER *characters = nullptr;
    DRAW_TEXT_GLYPH *glyphs = nullptr;
    if (count != 0) {
        const size_t character_size = Mem_ArrSize(count, sizeof(*characters));
        characters = Allocator_Alloc(allocator, character_size);
        memcpy(characters, cells->characters, character_size);
        const size_t descriptor_size = Mem_ArrSize(count, sizeof(*glyphs));
        glyphs = Allocator_Alloc(
            allocator,
            descriptor_size + Mem_ArrSize(count, 16 * sizeof(uint16_t)));
        uint16_t *const rows =
            (uint16_t *)((uint8_t *)glyphs + descriptor_size);
        for (size_t i = 0; i < count; i++) {
            memcpy(&rows[i * 16], cached[i].rows, sizeof(cached[i].rows));
            glyphs[i] = (DRAW_TEXT_GLYPH) { &rows[i * 16], cached[i].wide };
        }
    }
    *out = (DRAW_TEXT) { { text, characters, cells->count, cells->source_size },
                         glyphs,
                         cells->count };
}

RESULT Fields_ReadGlyphs(
    READER *const reader, const size_t byte_size,
    const DRAW_TEXT_FONT *const font, const ALLOCATOR *const allocator,
    DRAW_TEXT *const out)
{
    *out = (DRAW_TEXT) {};
    MUST(Reader_Result(reader));
    FAIL_IF(
        byte_size > UINT16_MAX || byte_size > Reader_Remaining(reader),
        "Invalid original graphics text field size");
    uint8_t *const bytes = Mem_Alloc(byte_size);
    Reader_ReadBytes(reader, bytes, byte_size);
    READER buffer;
    Reader_OpenBuffer(&buffer, bytes, byte_size, nullptr);
    TRAM_TEXT cells = {};
    RESULT result = Reader_Result(reader);
    if (IS_OK(result)) {
        result = Fields_ReadTram(&buffer, byte_size, &g_HeapAllocator, &cells);
    }
    Reader_Close(&buffer);
    CACHED_GLYPH *cached = nullptr;
    if (IS_OK(result)) {
        cached = Mem_Alloc(Mem_ArrSize((size_t)cells.count, sizeof(*cached)));
        result = M_Resolve(bytes, &cells, font, cached);
    }
    if (IS_OK(result)) {
        M_Copy(&cells, cached, allocator, out);
    }
    Mem_Free(cached);
    Mem_Free((void *)cells.characters);
    Mem_Free((void *)cells.text);
    Mem_Free(bytes);
    return result;
}
