#include "th02/assets/loaders/font_assets.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/text/font_registry.h"

#include <string.h>

typedef struct {
    uint16_t rows[16];
    bool wide;
} CACHED_GLYPH;

// A CP932 field up to its first zero.
typedef struct {
    uint8_t *bytes;
    size_t size;
    size_t count;
} FIELD;

static const char *const m_FontFiles[][2] = {
    { "FONT.ROM", nullptr },
    { "NEC.BMP", nullptr },
    { "ANEX86.BMP", nullptr },
    { "FREECG98.BMP", nullptr },
    { "shnmk16.bdf", "shnm8x16r.bdf" },
};

// Reads byte_size bytes and counts the glyphs before the first zero,
// failing on bytes that do not decode as CP932.
static RESULT M_ReadField(
    READER *const reader, const size_t byte_size, FIELD *const out)
{
    *out = (FIELD) {};
    MUST(Reader_Result(reader));
    FAIL_IF(
        byte_size > UINT16_MAX || byte_size > Reader_Remaining(reader),
        "Invalid original text field size");
    uint8_t *const bytes = Mem_Alloc(byte_size + 1);
    Reader_ReadBytes(reader, bytes, byte_size);
    bytes[byte_size] = 0;
    const size_t size = strlen((const char *)bytes);
    size_t count = 0;
    RESULT result = Reader_Result(reader);
    if (IS_OK(result)) {
        char *utf8 = nullptr;
        result = Cp932_Decode((const char *)bytes, size, &utf8);
        Mem_Free(utf8);
    }
    for (size_t offset = 0; IS_OK(result) && offset < size; count++) {
        const uint8_t first = bytes[offset];
        const bool wide = Cp932_IsLeadByte(first);
        if (first > 0xfc || (wide && offset + 1 >= size)) {
            result = FAIL("Unsupported or truncated original text code");
        }
        offset += wide ? 2 : 1;
    }
    if (!IS_OK(result)) {
        Mem_Free(bytes);
        return result;
    }
    *out = (FIELD) { bytes, size, count };
    return OK;
}

// The text RAM code word that the original stores for a CP932 pair: the
// JIS column in the high byte and the row minus 0x20 in the low one.
static uint16_t M_TramCode(const uint8_t lead, const uint8_t trail)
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

static uint16_t M_AnkRow(
    const FONT_ROM *const rom, const uint8_t code, size_t y)
{
    const uint16_t *const rows = FontRom_Cell(rom, code, false);
    return rows != nullptr ? rows[y] & 0xff00 : 0;
}

// Resolves the cells that text RAM shows for word, and for a wide word
// word | 0x80 after it, with nothing to their left. A wide word with a
// zero column reads as two ANK bytes. JIS rows 0x29 to 0x2b show their
// left half in both cells.
static void M_TramGlyph(
    const FONT_ROM *const rom, const uint16_t word, const bool wide,
    TEXT_GLYPH *const out)
{
    *out = (TEXT_GLYPH) { .advance = wide ? 16 : 8 };
    if (!wide || (word >> 8) == 0) {
        for (size_t y = 0; y < 16; y++) {
            out->rows[y] = M_AnkRow(rom, (uint8_t)word, y);
            if (wide) {
                out->rows[y] |= M_AnkRow(rom, (uint8_t)(word | 0x80), y) >> 8;
            }
        }
        return;
    }
    const uint16_t code = word & 0x7f7f;
    const uint16_t jis = (uint16_t)((((code & 255) + 0x20) << 8) | (code >> 8));
    const uint16_t *const rows = FontRom_Cell(rom, jis, true);
    if (rows == nullptr) {
        return;
    }
    const uint8_t row = code & 127;
    const bool half = row >= 9 && row < 12;
    for (size_t y = 0; y < 16; y++) {
        const uint16_t left = rows[y] & 0xff00;
        out->rows[y] = half ? left | (left >> 8) : rows[y];
    }
}

static void M_ResolveTram(
    const FIELD *const field, const FONT_ROM *const rom,
    const ALLOCATOR *const allocator, FONTS_TRAM_TEXT *const out)
{
    *out = (FONTS_TRAM_TEXT) {};
    if (field->count == 0) {
        return;
    }
    FONTS_TRAM_GLYPH *const glyphs =
        Allocator_Alloc(allocator, Mem_ArrSize(field->count, sizeof(*glyphs)));
    size_t offset = 0;
    for (size_t i = 0; i < field->count; i++) {
        const uint8_t first = field->bytes[offset];
        const bool wide = Cp932_IsLeadByte(first);
        const uint16_t full =
            wide ? M_TramCode(first, field->bytes[offset + 1]) : first;
        const uint16_t partial = wide ? M_TramCode(first, 0) : first;
        offset += wide ? 2 : 1;
        FONTS_TRAM_GLYPH *const glyph = &glyphs[i];
        M_TramGlyph(rom, full, wide, &glyph->full);
        M_TramGlyph(rom, partial, wide, &glyph->partial);
        glyph->source_end = (uint16_t)offset;
    }
    *out = (FONTS_TRAM_TEXT) { glyphs, (int32_t)field->count };
}

static RESULT M_GraphicsRows(
    const TEXT_FONT *const font, const uint16_t selector, uint16_t rows[16])
{
    FAIL_IF(font->rom == nullptr, "Invalid graphics font");
    const uint32_t address = (uint32_t)selector + 0x2000;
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

// The JIS code that the graphics font shows for the CP932 character at
// bytes.
static uint16_t M_GraphicsJis(const uint8_t *const bytes)
{
    const uint8_t first = bytes[0];
    if (Cp932_IsLeadByte(first)) {
        return M_Jis(first, bytes[1]);
    }
    if (first >= 0xa1 && first <= 0xdf) {
        return first + 0x2980;
    }
    if ((first >= 0x21 && first <= 0x7e) || first == 0xa0) {
        return first + 0x2900;
    }
    return 0x2b21;
}

static uint16_t M_GraphicsSelector(const uint16_t jis)
{
    return (uint16_t)(((uint8_t)((jis >> 8) - 0x20) << 8) | (jis & 255));
}

static RESULT M_ResolveGraphics(
    const FIELD *const field, const TEXT_FONT *const font,
    CACHED_GLYPH *const cached)
{
    size_t offset = 0;
    for (size_t i = 0; i < field->count; i++) {
        const uint8_t *const bytes = &field->bytes[offset];
        const uint16_t jis = M_GraphicsJis(bytes);
        offset += Cp932_IsLeadByte(bytes[0]) ? 2 : 1;
        CACHED_GLYPH *const glyph = &cached[i];
        glyph->wide = !(jis >= 0x2921 && jis <= 0x2b7e);
        const uint16_t selector = M_GraphicsSelector(jis);
        MUST(M_GraphicsRows(font, selector, glyph->rows));
        if (!glyph->wide) {
            for (size_t y = 0; y < 16; y++) {
                glyph->rows[y] &= 0xff00;
            }
        }
    }
    return OK;
}

// Says whether rom has a graphics cell for the CP932 character at bytes.
static bool M_HasGraphicsCell(const FONT_ROM *const rom, const char *bytes)
{
    const uint16_t jis = M_GraphicsJis((const uint8_t *)bytes);
    const uint32_t address = (uint32_t)M_GraphicsSelector(jis) + 0x2000;
    return address <= UINT16_MAX
        && FontRom_Cell(rom, (uint16_t)address, true) != nullptr;
}

static const TEXT_GLYPH *M_CopyGraphics(
    const CACHED_GLYPH *const cached, const size_t count,
    const ALLOCATOR *const allocator)
{
    if (count == 0) {
        return nullptr;
    }
    TEXT_GLYPH *const glyphs =
        Allocator_Alloc(allocator, Mem_ArrSize(count, sizeof(TEXT_GLYPH)));
    for (size_t i = 0; i < count; i++) {
        memcpy(glyphs[i].rows, cached[i].rows, sizeof(cached[i].rows));
        glyphs[i].advance = cached[i].wide ? 16 : 8;
    }
    return glyphs;
}

RESULT FontAssets_Load(TEXT_FONT *const font)
{
    font->rom = nullptr;
    for (size_t i = 0; i < ARRAY_SIZE(m_FontFiles); i++) {
        const void *data;
        size_t size;
        if (FontRegistry_FindFile(m_FontFiles[i][0], &data, &size)
            && Result_Log(
                FontRom_Load(m_FontFiles[i][0], m_FontFiles[i][1], &font->rom),
                LOG_LEVEL_WARNING)) {
            return OK;
        }
    }
    return FAIL(
        "No PC-98 font: put FONT.ROM, NEC.BMP, ANEX86.BMP or FREECG98.BMP, or "
        "shnmk16.bdf with shnm8x16r.bdf, in opentouhou/fonts/");
}

void FontAssets_Free(TEXT_FONT *const font)
{
    FontRom_Free(font->rom);
    font->rom = nullptr;
}

RESULT FontAssets_ReadGlyphs(
    READER *const reader, const size_t byte_size, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    *out = (FONTS_TEXT) {};
    FIELD field;
    MUST(M_ReadField(reader, byte_size, &field));
    const size_t cached_size = Mem_ArrSize(field.count, sizeof(CACHED_GLYPH));
    CACHED_GLYPH *const cached =
        field.count != 0 ? Mem_Alloc(cached_size) : nullptr;
    const RESULT result = M_ResolveGraphics(&field, font, cached);
    if (IS_OK(result)) {
        M_ResolveTram(&field, font->rom, allocator, &out->tram);
        out->glyphs = M_CopyGraphics(cached, field.count, allocator);
        out->count = (int32_t)field.count;
    }
    Mem_Free(cached);
    Mem_Free(field.bytes);
    return result;
}

char *FontAssets_EncodeText(const TEXT_FONT *const font, const char *const text)
{
    static const char blank[] = "\x81\x40";
    const size_t length = strlen(text);
    char *const out = Mem_Alloc(Mem_ArrSize(length, 2) + 1);
    size_t size = 0;
    for (size_t offset = 0; offset < length;) {
        size_t bytes = 1;
        while (offset + bytes < length
               && ((uint8_t)text[offset + bytes] & 0xc0) == 0x80) {
            bytes++;
        }
        char *encoded = nullptr;
        const RESULT result = Cp932_Encode(&text[offset], bytes, &encoded);
        const char *glyph = blank;
        if (Result_Log(result, LOG_LEVEL_WARNING)) {
            if (font->rom == nullptr || M_HasGraphicsCell(font->rom, encoded)) {
                glyph = encoded;
            } else {
                LOG_WARNING(
                    "The font has no glyph for '%.*s'", (int)bytes,
                    &text[offset]);
            }
        }
        const size_t glyph_size = strlen(glyph);
        memcpy(&out[size], glyph, glyph_size);
        size += glyph_size;
        Mem_Free(encoded);
        offset += bytes;
    }
    out[size] = 0;
    return out;
}

RESULT FontAssets_LoadText(
    const TEXT_FONT *const font, const char *const text,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    char *const bytes = FontAssets_EncodeText(font, text);
    const size_t size = strlen(bytes);
    READER reader;
    Reader_OpenBuffer(&reader, (const uint8_t *)bytes, size, nullptr);
    const RESULT result =
        FontAssets_ReadGlyphs(&reader, size, font, allocator, out);
    Reader_Close(&reader);
    Mem_Free(bytes);
    return result;
}

RESULT FontAssets_ReadTramText(
    READER *const reader, const size_t byte_size, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, FONTS_TRAM_TEXT *const out)
{
    *out = (FONTS_TRAM_TEXT) {};
    FAIL_IF(font->rom == nullptr, "Invalid text font");
    FIELD field;
    MUST(M_ReadField(reader, byte_size, &field));
    M_ResolveTram(&field, font->rom, allocator, out);
    Mem_Free(field.bytes);
    return OK;
}

RESULT FontAssets_LoadTramGlyph(
    const TEXT_FONT *const font, const uint32_t code_point,
    TEXT_GLYPH *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(font->rom == nullptr, "Invalid text font");
    FAIL_IF(
        !FontRom_Glyph(font->rom, code_point, out->rows, &out->advance),
        "Unsupported text font code point");
    return OK;
}

RESULT FontAssets_LoadGaiji(const BFNT *const bank, TEXT_GLYPH out[256])
{
    uint16_t rows[256][16];
    MUST(Bfnt_DecodeGaiji(bank, rows));
    for (size_t glyph = 0; glyph < 256; glyph++) {
        memset(&out[glyph], 0, sizeof(out[glyph]));
        memcpy(out[glyph].rows, rows[glyph], sizeof(rows[glyph]));
        out[glyph].advance = 16;
    }
    return OK;
}
