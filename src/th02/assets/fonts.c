#include "th02/assets/fonts.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/text/font_registry.h"

#include <string.h>

typedef struct {
    uint16_t rows[16];
    bool wide;
} CACHED_GLYPH;

static const char *const m_FontCandidates[][2] = {
    { "FONT.ROM", nullptr },
    { "NEC.BMP", nullptr },
    { "ANEX86.BMP", nullptr },
    { "FREECG98.BMP", nullptr },
    { "shnmk16.bdf", "shnm8x16r.bdf" },
};

static uint16_t M_TramRow(
    const void *const context, const uint16_t code, const bool wide,
    const uint8_t y)
{
    ASSERT(y < 16);
    const FONT_ROM *const rom = context;
    const uint16_t address =
        wide ? (uint16_t)(((code & 255) + 0x20) << 8) | (code >> 8) : code;
    const uint16_t *const rows = FontRom_Cell(rom, address, wide);
    return rows != nullptr ? rows[y] : 0;
}

static RESULT M_GraphicsRows(
    void *const context, const FONTS_CHARACTER *const character,
    uint16_t rows[16])
{
    const TEXT_FONT *const font = context;
    const uint32_t address = (uint32_t)character->selector + 0x2000;
    FAIL_IF(address > UINT16_MAX, "Unsupported graphics font selector");
    const uint16_t *const cell =
        FontRom_Cell(font->rom, (uint16_t)address, true);
    FAIL_IF(cell == nullptr, "Unsupported graphics font selector");
    memcpy(rows, cell, 16 * sizeof(*rows));
    return OK;
}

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
    const uint8_t *const bytes, const TEXT_STRING *const cells,
    const FONTS_GLYPH_LOADER *const font, CACHED_GLYPH *const cached)
{
    FAIL_IF(
        cells->count != 0 && (font == nullptr || font->load == nullptr),
        "Missing graphics text font");
    const size_t text_size = strlen(cells->text);
    size_t previous = 0;
    for (int32_t i = 0; i < cells->count; i++) {
        const TEXT_CHARACTER *const cell = &cells->characters[i];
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
        const FONTS_CHARACTER character = {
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
    const TEXT_STRING *const cells, const CACHED_GLYPH *const cached,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    const size_t text_size = strlen(cells->text) + 1;
    char *const text = Allocator_Alloc(allocator, text_size);
    memcpy(text, cells->text, text_size);
    const size_t count = (size_t)cells->count;
    TEXT_CHARACTER *characters = nullptr;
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
    *out =
        (FONTS_TEXT) { { text, characters, cells->count, cells->source_size },
                       glyphs,
                       cells->count };
}

RESULT Fonts_Load(TEXT_FONT *const font)
{
    font->rom = nullptr;
    for (size_t i = 0; i < ARRAY_SIZE(m_FontCandidates); i++) {
        const void *data;
        size_t size;
        if (FontRegistry_FindFile(m_FontCandidates[i][0], &data, &size)
            && Result_Log(
                FontRom_Open(
                    m_FontCandidates[i][0], m_FontCandidates[i][1], &font->rom),
                LOG_LEVEL_WARNING)) {
            return OK;
        }
    }
    return FAIL(
        "No PC-98 font: put FONT.ROM, NEC.BMP, ANEX86.BMP or FREECG98.BMP, or "
        "shnmk16.bdf with shnm8x16r.bdf, in opentouhou/fonts/");
}

void Fonts_Free(TEXT_FONT *const font)
{
    FontRom_Free(font->rom);
    font->rom = nullptr;
}

FONTS_TRAM_LOADER Fonts_GetTramLoader(const TEXT_FONT *const font)
{
    ASSERT(font->rom != nullptr);
    return (FONTS_TRAM_LOADER) { M_TramRow, font->rom };
}

FONTS_GLYPH_LOADER Fonts_GetGlyphLoader(TEXT_FONT *const font)
{
    ASSERT(font->rom != nullptr);
    return (FONTS_GLYPH_LOADER) { M_GraphicsRows, font };
}

RESULT Fonts_ReadGlyphs(
    READER *const reader, const size_t byte_size,
    const FONTS_GLYPH_LOADER *const font, const ALLOCATOR *const allocator,
    FONTS_TEXT *const out)
{
    *out = (FONTS_TEXT) {};
    MUST(Reader_Result(reader));
    FAIL_IF(
        byte_size > UINT16_MAX || byte_size > Reader_Remaining(reader),
        "Invalid original graphics text field size");
    uint8_t *const bytes = Mem_Alloc(byte_size);
    Reader_ReadBytes(reader, bytes, byte_size);
    READER buffer;
    Reader_OpenBuffer(&buffer, bytes, byte_size, nullptr);
    TEXT_STRING cells = {};
    RESULT result = Reader_Result(reader);
    if (IS_OK(result)) {
        result = Text_ReadString(&buffer, byte_size, &g_HeapAllocator, &cells);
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

RESULT Fonts_LoadText(
    const FONTS_GLYPH_LOADER *const font, const char *const text,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    char *bytes;
    MUST(Cp932_Encode(text, strlen(text), &bytes));
    const size_t size = strlen(bytes);
    READER reader;
    Reader_OpenBuffer(&reader, (const uint8_t *)bytes, size, nullptr);
    const RESULT result = Fonts_ReadGlyphs(&reader, size, font, allocator, out);
    Reader_Close(&reader);
    Mem_Free(bytes);
    return result;
}
