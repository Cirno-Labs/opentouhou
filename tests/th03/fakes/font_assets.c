#include "tests/th03/fakes/font_assets.h"

#include "tests/th03/fakes/fake.h"

#include <stdio.h>
#include <string.h>

FAKE_FONTS fake_Fonts;

RESULT FontAssets_Load(TEXT_FONT *const font)
{
    Fake_Called("FontAssets_Load");
    font->rom = nullptr;
    return OK;
}

void FontAssets_Free(TEXT_FONT *const font)
{
    Fake_Called("FontAssets_Free");
    font->rom = nullptr;
}

RESULT FontAssets_LoadGlyph(
    const TEXT_FONT *const font, const char *const code_point,
    TEXT_GLYPH *const out)
{
    Fake_Called("FontAssets_LoadGlyph");
    if (fake_Fonts.glyph_count < FAKE_MAX_GLYPHS) {
        snprintf(
            fake_Fonts.glyphs[fake_Fonts.glyph_count], FAKE_GLYPH_SIZE, "%s",
            code_point);
    }
    fake_Fonts.glyph_count++;
    memset(out, 0, sizeof(*out));
    out->advance = 16;
    out->rows[0] = (uint16_t)((uint8_t)code_point[0] << 8);
    if (code_point[0] != '\0') {
        out->rows[0] |= (uint8_t)code_point[1];
    }
    return OK;
}

RESULT FontAssets_LoadText(
    const TEXT_FONT *const font, const char *const text,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    Fake_Called("FontAssets_LoadText");
    if (fake_Fonts.text_count < FAKE_MAX_TEXTS) {
        snprintf(
            fake_Fonts.texts[fake_Fonts.text_count], FAKE_TEXT_SIZE, "%s",
            text);
    }
    fake_Fonts.text_count++;
    memset(out, 0, sizeof(*out));
    return OK;
}

uint16_t FontAssets_GetTramRow(
    const TEXT_FONT *const font, const uint16_t selector, const bool wide,
    const uint8_t row)
{
    Fake_Called("FontAssets_GetTramRow");
    return 0;
}

RESULT FontAssets_LoadTramGlyph(
    const TEXT_FONT *const font, const uint32_t code_point,
    TEXT_GLYPH *const out)
{
    Fake_Called("FontAssets_LoadTramGlyph");
    memset(out, 0, sizeof(*out));
    return OK;
}

RESULT FontAssets_LoadGaiji(const BFNT *const bank, TEXT_GLYPH out[256])
{
    Fake_Called("FontAssets_LoadGaiji");
    memset(out, 0, 256 * sizeof(out[0]));
    return OK;
}
