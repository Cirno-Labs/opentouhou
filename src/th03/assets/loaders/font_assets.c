#include "th03/assets/loaders/font_assets.h"

#include "core/base/assert.h"
#include "core/text/font_registry.h"

#include <string.h>

static const char *const m_FontFiles[][2] = {
    { "FONT.ROM", nullptr },
    { "NEC.BMP", nullptr },
    { "ANEX86.BMP", nullptr },
    { "FREECG98.BMP", nullptr },
    { "shnmk16.bdf", "shnm8x16r.bdf" },
};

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

// Converts a CP932 pair to its JIS X 0208 word.
static uint16_t M_Jis(const uint8_t lead, const uint8_t trail)
{
    uint16_t row = (lead - (lead < 0xa0 ? 0x81 : 0xc1)) * 2 + 0x21;
    uint16_t column;
    if (trail >= 0x9f) {
        row++;
        column = trail - 0x7e;
    } else {
        column = trail - (trail > 0x7e ? 0x20 : 0x1f);
    }
    return (row << 8) | column;
}

// Loads a character through the graphics selectors: a pair by its JIS
// word, and a single byte by the halfwidth cells of JIS rows 0x29 to 0x2b.
static RESULT M_LoadEncoded(
    const FONT_ROM *const rom, const uint8_t lead, const uint8_t trail,
    const bool wide, TEXT_GLYPH *const out)
{
    uint16_t jis = 0x2b21;
    if (wide) {
        jis = M_Jis(lead, trail);
    } else if (lead >= 0xa1 && lead <= 0xdf) {
        jis = lead + 0x2980;
    } else if (lead >= 0x21 && lead <= 0x7e) {
        jis = lead + 0x2900;
    }
    const uint16_t *const rows = FontRom_Cell(rom, jis, true);
    if (rows == nullptr) {
        return FAIL("The font ROM has no cell for JIS %04X", jis);
    }
    const bool half = jis >= 0x2921 && jis <= 0x2b7e;
    out->selector = jis;
    out->advance = half ? 8 : 16;
    for (size_t y = 0; y < 16; y++) {
        out->rows[y] = half ? rows[y] & 0xff00 : rows[y];
    }
    return OK;
}

RESULT FontAssets_LoadGlyph(
    const TEXT_FONT *const font, const char *const code_point,
    TEXT_GLYPH *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(font->rom == nullptr, "Invalid graphics font");
    const size_t size = strlen(code_point);
    FAIL_IF(
        size == 0 || Glyphs_CharacterSize(code_point, size) != size,
        "Expected one graphics text character");
    Glyphs_LoadCharacter(font->rom, code_point, size, M_LoadEncoded, out);
    return OK;
}

RESULT FontAssets_LoadText(
    const TEXT_FONT *const font, const char *const text,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    return Glyphs_LoadText(font->rom, text, M_LoadEncoded, allocator, out);
}

uint16_t FontAssets_GetTramRow(
    const TEXT_FONT *const font, const uint16_t selector, const bool wide,
    const uint8_t row)
{
    ASSERT(font->rom != nullptr && row < 16);
    const uint16_t *const rows = FontRom_Cell(font->rom, selector, wide);
    return rows != nullptr ? rows[row] : 0;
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
