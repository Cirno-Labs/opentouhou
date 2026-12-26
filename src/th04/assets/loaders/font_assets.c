#include "th04/assets/loaders/font_assets.h"

#include "core/base/cp932.h"
#include "core/text/font_registry.h"

#include <string.h>

static const char *const m_FontFiles[][2] = {
    { "FONT.ROM", nullptr },
    { "NEC.BMP", nullptr },
    { "ANEX86.BMP", nullptr },
    { "FREECG98.BMP", nullptr },
    { "shnmk16.bdf", "shnm8x16r.bdf" },
};

static RESULT M_LoadEncoded(
    const FONT_ROM *const rom, const uint8_t lead, const uint8_t trail,
    const bool wide, TEXT_GLYPH *const out)
{
    memset(out, 0, sizeof(*out));
    uint16_t selector = lead;
    if (wide) {
        uint16_t row = (lead - (lead < 0xa0 ? 0x81 : 0xc1)) * 2 + 0x21;
        uint16_t column;
        if (trail >= 0x9f) {
            row++;
            column = trail - 0x7e;
        } else {
            column = trail - (trail > 0x7e ? 0x20 : 0x1f);
        }
        selector = (row << 8) | column;
    }
    const uint16_t *const rows = FontRom_Cell(rom, selector, wide);
    FAIL_IF(rows == nullptr, "Unsupported font selector");
    memcpy(out->rows, rows, sizeof(out->rows));
    out->selector = selector;
    out->advance = wide && !FontRom_IsFallback(selector) ? 16 : 8;
    return OK;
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
        "No PC-98 font: supply FONT.ROM, an Anex86 BMP or the BDF pair");
}

void FontAssets_Free(TEXT_FONT *const font)
{
    FontRom_Free(font->rom);
    font->rom = nullptr;
}

RESULT FontAssets_LoadGlyph(
    const TEXT_FONT *const font, const char *const character,
    TEXT_GLYPH *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(font->rom == nullptr, "Invalid text font");
    char *bytes;
    MUST(FontRom_Encode(character, strlen(character), &bytes));
    const size_t size = strlen(bytes);
    if (size != 1 && (size != 2 || !Cp932_IsLeadByte((uint8_t)bytes[0]))) {
        Mem_Free(bytes);
        return FAIL("Expected one text character");
    }
    const RESULT result = M_LoadEncoded(
        font->rom, (uint8_t)bytes[0], size == 2 ? (uint8_t)bytes[1] : 0,
        size == 2, out);
    Mem_Free(bytes);
    return result;
}

RESULT FontAssets_LoadText(
    const TEXT_FONT *const font, const char *const text,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    return Glyphs_LoadText(font->rom, text, M_LoadEncoded, allocator, out);
}

RESULT FontAssets_LoadTramGlyph(
    const TEXT_FONT *const font, const uint32_t code_point,
    TEXT_GLYPH *const out)
{
    memset(out, 0, sizeof(*out));
    const bool half = (code_point >= 0x20 && code_point <= 0x7e)
        || (code_point >= 0xff61 && code_point <= 0xff9f);
    FAIL_IF(
        !half
            && (code_point < 0x80 || code_point >= 0x10000
                || (code_point >= 0xd800 && code_point <= 0xdfff)),
        "Unsupported text RAM character");
    char text[4] = {};
    if (code_point < 0x80) {
        text[0] = (char)code_point;
    } else if (code_point < 0x800) {
        text[0] = (char)(0xc0 | (code_point >> 6));
        text[1] = (char)(0x80 | (code_point & 0x3f));
    } else {
        text[0] = (char)(0xe0 | (code_point >> 12));
        text[1] = (char)(0x80 | ((code_point >> 6) & 0x3f));
        text[2] = (char)(0x80 | (code_point & 0x3f));
    }
    TEXT_GLYPH glyph;
    MUST(FontAssets_LoadGlyph(font, text, &glyph));
    FAIL_IF(
        !half && glyph.advance != 16 && !FontRom_IsFallback(glyph.selector),
        "Unsupported text RAM character");
    *out = glyph;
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
