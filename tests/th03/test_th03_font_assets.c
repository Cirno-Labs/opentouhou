#include "tests/test.h"
#include "th03/assets/loaders/font_assets.h"

#include "core/base/memory.h"
#include "core/text/font_registry.h"

static void M_Cell(
    uint8_t *const bytes, const uint16_t jis, const uint16_t bits)
{
    const size_t offset =
        0x1800 + (((jis >> 8) - 0x21) * 96 + (jis & 255) - 0x20) * 32;
    bytes[offset] = bits >> 8;
    bytes[offset + 16] = bits & 255;
}

TEST(graphics_resolves_unicode_through_jis_rows_while_tram_uses_ank)
{
    FontRegistry_Reset(false);
    uint8_t *const bytes = Mem_AllocZ(288768);
    bytes[0x800 + 'A' * 16] = 0x80;
    M_Cell(bytes, 0x2941, 0x4101);
    M_Cell(bytes, 0x2a21, 0xa501);
    M_Cell(bytes, 0x2b21, 0x2000);
    M_Cell(bytes, 0x2422, 0x8001);
    M_Cell(bytes, 0x2121, 0x1234);
    FontRegistry_AddFile("FONT.ROM", "generated", bytes, 288768);
    Mem_Free(bytes);
    TEXT_FONT font;
    CHECK(Result_Ignore(FontAssets_Load(&font)));
    TEXT_GLYPH glyph;
    CHECK(Result_Ignore(FontAssets_LoadGlyph(&font, "A", &glyph)));
    CHECK_EQ_INT(glyph.advance, 8);
    CHECK_EQ_INT(glyph.rows[0], 0x4100);
    CHECK_EQ_INT(glyph.rows[1], 0);
    CHECK_EQ_INT(FontAssets_GetTramRow(&font, 'A', false, 0), 0x8000);
    CHECK(Result_Ignore(FontAssets_LoadTramGlyph(&font, U'A', &glyph)));
    CHECK_EQ_INT(glyph.rows[0], 0x8000);
    CHECK_EQ_INT(glyph.advance, 8);
    CHECK(Result_Ignore(FontAssets_LoadTramGlyph(&font, U'あ', &glyph)));
    CHECK_EQ_INT(glyph.rows[0], 0x8001);
    CHECK_EQ_INT(glyph.advance, 16);
    CHECK(Result_Ignore(FontAssets_LoadGlyph(&font, "｡", &glyph)));
    CHECK_EQ_INT(glyph.rows[0], 0xa500);
    CHECK_EQ_INT(glyph.advance, 8);
    CHECK(Result_Ignore(FontAssets_LoadGlyph(&font, " ", &glyph)));
    CHECK_EQ_INT(glyph.rows[0], 0x2000);
    CHECK(Result_Ignore(FontAssets_LoadGlyph(&font, "あ", &glyph)));
    CHECK_EQ_INT(glyph.rows[0], 0x8001);
    CHECK_EQ_INT(glyph.advance, 16);
    CHECK(!Result_Ignore(FontAssets_LoadGlyph(&font, "AA", &glyph)));
    CHECK_EQ_INT(glyph.advance, 0);
    CHECK(Result_Ignore(FontAssets_LoadGlyph(&font, "🌸", &glyph)));
    CHECK_EQ_INT(glyph.advance, 16);
    CHECK_EQ_INT(glyph.rows[0], 0);
    FONTS_TEXT text;
    CHECK(Result_Ignore(
        FontAssets_LoadText(&font, "Aあ 　｡", &g_HeapAllocator, &text)));
    CHECK_EQ_INT(text.count, 5);
    CHECK_EQ_INT(text.glyphs[0].rows[0], 0x4100);
    CHECK_EQ_INT(text.glyphs[1].rows[0], 0x8001);
    CHECK_EQ_INT(text.glyphs[2].rows[0], 0x2000);
    CHECK_EQ_INT(text.glyphs[3].rows[0], 0x1234);
    CHECK_EQ_INT(text.glyphs[3].advance, 16);
    CHECK_EQ_INT(text.glyphs[4].rows[0], 0xa500);
    Allocator_Free(
        &g_HeapAllocator, (void *)text.glyphs, text.count * sizeof(TEXT_GLYPH));
    const char long_text[] =
        "A translated line far longer than any of the original's, with "
        "あ and 🌸 in it, still loads every one of its glyphs.";
    CHECK(Result_Ignore(
        FontAssets_LoadText(&font, long_text, &g_HeapAllocator, &text)));
    CHECK_EQ_INT(text.count, 113);
    CHECK_EQ_INT(text.glyphs[62].rows[0], 0x8001);
    FontAssets_Free(&font);
    CHECK_EQ_INT(text.glyphs[62].rows[0], 0x8001);
    Allocator_Free(
        &g_HeapAllocator, (void *)text.glyphs, text.count * sizeof(TEXT_GLYPH));
    CHECK(
        Result_Ignore(FontAssets_LoadText(&font, "", &g_HeapAllocator, &text)));
    CHECK_EQ_INT(text.count, 0);
    CHECK(text.glyphs == nullptr);
    CHECK(!Result_Ignore(
        FontAssets_LoadText(&font, "あ", &g_HeapAllocator, &text)));
    CHECK_EQ_INT(text.count, 0);
    FontAssets_Free(&font);
    FontRegistry_Reset(false);
}

TEST(bundled_bdf_pair_supplies_graphics_and_tram_after_invalid_rom)
{
    static const char full[] =
        "STARTFONT 2.1\nSTARTPROPERTIES 4\nPIXEL_SIZE 16\n"
        "FONT_ASCENT 14\nFONT_DESCENT 2\n"
        "CHARSET_REGISTRY \"JISX0208.1990\"\n"
        "ENDPROPERTIES\nCHARS 0\nENDFONT\n";
    static const char half[] =
        "STARTFONT 2.1\nSTARTPROPERTIES 4\nPIXEL_SIZE 16\n"
        "FONT_ASCENT 14\nFONT_DESCENT 2\n"
        "CHARSET_REGISTRY \"JISX0201.1976\"\nENDPROPERTIES\n"
        "CHARS 1\nSTARTCHAR A\nENCODING 65\nBBX 8 1 0 13\n"
        "BITMAP\nA5\nENDCHAR\nENDFONT\n";
    FontRegistry_Reset(false);
    TEXT_FONT font;
    CHECK(!Result_Ignore(FontAssets_Load(&font)));
    FontRegistry_AddFile("FONT.ROM", "generated", "bad", 3);
    FontRegistry_AddFile("shnmk16.bdf", "generated", full, sizeof(full) - 1);
    FontRegistry_AddFile("shnm8x16r.bdf", "generated", half, sizeof(half) - 1);
    CHECK(Result_Ignore(FontAssets_Load(&font)));
    TEXT_GLYPH glyph;
    CHECK(Result_Ignore(FontAssets_LoadGlyph(&font, "A", &glyph)));
    CHECK_EQ_INT(glyph.rows[0], 0xa500);
    CHECK_EQ_INT(FontAssets_GetTramRow(&font, 'A', false, 0), 0xa500);
    FontAssets_Free(&font);
    FontRegistry_Reset(false);
}

TEST(gaiji_masks_resolve_without_recoloring_and_reject_other_banks)
{
    uint8_t *const pixels = Mem_AllocZ(256 * 256);
    TEXT_GLYPH *const glyphs = Mem_AllocZ(256 * sizeof(*glyphs));
    pixels[255 * 256] = 1;
    pixels[255 * 256 + 15] = 1;
    pixels[255 * 256 + 255] = 1;
    BFNT bank = {
        .width = 16,
        .height = 16,
        .count = 256,
        .bits_per_pixel = 1,
        .pixels = pixels,
    };
    CHECK(Result_Ignore(FontAssets_LoadGaiji(&bank, glyphs)));
    CHECK_EQ_INT(glyphs[255].rows[0], 0x8001);
    CHECK_EQ_INT(glyphs[255].rows[15], 1);
    CHECK_EQ_INT(glyphs[255].advance, 16);
    CHECK_EQ_INT(glyphs[254].rows[0], 0);
    bank.bits_per_pixel = 4;
    CHECK(!Result_Ignore(FontAssets_LoadGaiji(&bank, glyphs)));
    CHECK_EQ_INT(glyphs[255].rows[0], 0x8001);
    bank.bits_per_pixel = 1;
    bank.count = 255;
    CHECK(!Result_Ignore(FontAssets_LoadGaiji(&bank, glyphs)));
    Mem_Free(glyphs);
    Mem_Free(pixels);
}

// A ROM of blank cells with a fallback font that draws only U+0142.
static TEXT_FONT M_FallbackFont(void)
{
    static const char fallback[] =
        "STARTFONT 2.1\nSTARTPROPERTIES 4\nPIXEL_SIZE 16\n"
        "FONT_ASCENT 14\nFONT_DESCENT 2\n"
        "CHARSET_REGISTRY \"ISO10646\"\nENDPROPERTIES\n"
        "CHARS 1\nSTARTCHAR lslash\nENCODING 322\nBBX 8 2 0 0\n"
        "BITMAP\n42\n81\nENDCHAR\nENDFONT\n";
    FontRegistry_Reset(false);
    uint8_t *const bytes = Mem_AllocZ(288768);
    FontRegistry_AddFile("FONT.ROM", "synthetic blank ROM", bytes, 288768);
    Mem_Free(bytes);
    FontRegistry_AddFile(
        "etl16-latin.bdf", "synthetic fallback", fallback,
        sizeof(fallback) - 1);
    TEXT_FONT font;
    CHECK(Result_Ignore(FontAssets_Load(&font)));
    return font;
}

TEST(fallback_letters_are_half_width)
{
    TEXT_FONT font = M_FallbackFont();
    TEXT_GLYPH glyph;
    CHECK(Result_Ignore(FontAssets_LoadGlyph(&font, "ł", &glyph)));
    CHECK_EQ_INT(glyph.advance, 8);
    CHECK_EQ_INT(glyph.rows[12], 0x4200);
    FontAssets_Free(&font);
    FontRegistry_Reset(false);
}
