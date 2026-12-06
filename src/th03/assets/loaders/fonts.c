#include "th03/assets/loaders/fonts.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/text/font_registry.h"

#include <string.h>

static const char *const m_FontFiles[][2] = {
    { "FONT.ROM", nullptr },
    { "NEC.BMP", nullptr },
    { "ANEX86.BMP", nullptr },
    { "FREECG98.BMP", nullptr },
    { "shnmk16.bdf", "shnm8x16r.bdf" },
};

RESULT Fonts_Load(TEXT_FONT *const font)
{
    font->rom = nullptr;
    for (size_t i = 0; i < ARRAY_SIZE(m_FontFiles); i++) {
        const void *data;
        size_t size;
        if (FontRegistry_FindFile(m_FontFiles[i][0], &data, &size)
            && Result_Log(
                FontRom_Open(m_FontFiles[i][0], m_FontFiles[i][1], &font->rom),
                LOG_LEVEL_WARNING)) {
            return OK;
        }
    }
    return FAIL(
        "No PC-98 font: supply FONT.ROM, an Anex86 BMP or the BDF pair");
}

void Fonts_Free(TEXT_FONT *const font)
{
    FontRom_Free(font->rom);
    font->rom = nullptr;
}

RESULT Fonts_LoadGlyph(
    const TEXT_FONT *const font, const char *const code_point,
    TEXT_GLYPH *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(font->rom == nullptr, "Invalid graphics font");
    char *bytes;
    MUST(Cp932_Encode(code_point, strlen(code_point), &bytes));
    const size_t size = strlen(bytes);
    const uint8_t lead = (uint8_t)bytes[0];
    const uint8_t trail = size == 2 ? (uint8_t)bytes[1] : 0;
    Mem_Free(bytes);
    uint16_t jis = 0x2b21;
    if (size == 2 && ((lead >= 0x81 && lead <= 0x9f) || lead >= 0xe0)) {
        uint16_t row = (lead - (lead < 0xa0 ? 0x81 : 0xc1)) * 2 + 0x21;
        uint16_t column;
        if (trail >= 0x9f) {
            row++;
            column = trail - 0x7e;
        } else {
            column = trail - (trail > 0x7e ? 0x20 : 0x1f);
        }
        jis = (row << 8) | column;
    } else {
        FAIL_IF(size != 1, "Expected one graphics text byte");
        if (lead >= 0xa1 && lead <= 0xdf) {
            jis = lead + 0x2980;
        } else if (lead >= 0x21 && lead <= 0x7e) {
            jis = lead + 0x2900;
        }
    }
    const uint16_t *const rows = FontRom_Cell(font->rom, jis, true);
    FAIL_IF(rows == nullptr, "Unsupported graphics font selector");
    const bool half = jis >= 0x2921 && jis <= 0x2b7e;
    out->advance = half ? 8 : 16;
    for (size_t y = 0; y < 16; y++) {
        const uint16_t row = half ? rows[y] & 0xff00 : rows[y];
        out->rows[y] = row;
    }
    return OK;
}

RESULT Fonts_LoadText(
    const TEXT_FONT *const font, const char *const text,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    memset(out, 0, sizeof(*out));
    if (*text == '\0') {
        return OK;
    }
    size_t count = 0;
    for (const unsigned char *p = (const unsigned char *)text; *p != 0; p++) {
        if ((*p & 0xc0) != 0x80) {
            count++;
        }
    }
    FAIL_IF(count == 0, "Invalid UTF-8 graphics text");
    TEXT_GLYPH *const glyphs =
        Allocator_Alloc(allocator, count * sizeof(*glyphs));
    size_t at = 0;
    for (const char *p = text; *p != '\0';) {
        size_t size = 1;
        while (((uint8_t)p[size] & 0xc0) == 0x80) {
            size++;
        }
        if (size > 4 || at >= count) {
            Allocator_Free(allocator, glyphs, count * sizeof(*glyphs));
            return FAIL("Invalid UTF-8 graphics text");
        }
        char code_point[5] = {};
        memcpy(code_point, p, size);
        const RESULT result = Fonts_LoadGlyph(font, code_point, &glyphs[at++]);
        if (!IS_OK(result)) {
            Allocator_Free(allocator, glyphs, count * sizeof(*glyphs));
            return result;
        }
        p += size;
    }
    *out = (FONTS_TEXT) { .glyphs = glyphs, .count = (int32_t)count };
    return OK;
}

uint16_t Fonts_GetTramRow(
    const TEXT_FONT *const font, const uint16_t selector, const bool wide,
    const uint8_t row)
{
    ASSERT(font->rom != nullptr && row < 16);
    const uint16_t *const rows = FontRom_Cell(font->rom, selector, wide);
    return rows != nullptr ? rows[row] : 0;
}

RESULT Fonts_LoadTramGlyph(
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

RESULT Fonts_LoadGaiji(const BFNT *const bank, TEXT_GLYPH out[256])
{
    FAIL_IF(
        bank->width != 16 || bank->height != 16 || bank->count != 256
            || bank->first != 0 || bank->bits_per_pixel != 1
            || bank->has_palette || bank->pixels == nullptr,
        "Invalid gaiji font");
    for (size_t glyph = 0; glyph < 256; glyph++) {
        memset(&out[glyph], 0, sizeof(out[glyph]));
        out[glyph].advance = 16;
        for (size_t y = 0; y < 16; y++) {
            for (size_t x = 0; x < 16; x++) {
                out[glyph].rows[y] |=
                    (uint16_t)bank->pixels[glyph * 256 + y * 16 + x]
                    << (15 - x);
            }
        }
    }
    return OK;
}
