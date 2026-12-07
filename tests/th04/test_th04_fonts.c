#include "tests/test.h"
#include "tests/test_allocator.h"
#include "th04/assets/loaders/fonts.h"

#include "core/text/font_registry.h"

static TEXT_FONT M_Font(void)
{
    FontRegistry_Reset(false);
    uint8_t *const bytes = Mem_AllocZ(288768);
    bytes[0x800 + 'A' * 16] = 0x81;
    bytes[0x800 + ' ' * 16] = 0x40;
    bytes[0x800 + 0xb1 * 16 + 1] = 0x42;
    const size_t jis_a = 0x1800 + (0x24 - 0x21) * 96 * 32 + (0x22 - 0x20) * 32;
    bytes[jis_a + 2] = 0x84;
    bytes[jis_a + 16 + 2] = 0x21;
    const size_t jis_graphics_a =
        0x1800 + (0x29 - 0x21) * 96 * 32 + (0x41 - 0x20) * 32;
    bytes[jis_graphics_a] = 0x02;
    FontRegistry_AddFile("FONT.ROM", "synthetic selector test", bytes, 288768);
    Mem_Free(bytes);
    TEXT_FONT font;
    CHECK(Result_Ignore(Fonts_Load(&font)));
    return font;
}

TEST(graphics_uses_direct_ank_and_full_jis)
{
    TEXT_FONT font = M_Font();
    TEXT_GLYPH glyph;
    CHECK(Result_Ignore(Fonts_LoadGlyph(&font, "A", &glyph)));
    CHECK_EQ_INT(glyph.advance, 8);
    CHECK_EQ_INT(glyph.rows[0], 0x8100);
    CHECK(Result_Ignore(Fonts_LoadGlyph(&font, " ", &glyph)));
    CHECK_EQ_INT(glyph.rows[0], 0x4000);
    CHECK(Result_Ignore(Fonts_LoadGlyph(&font, "ｱ", &glyph)));
    CHECK_EQ_INT(glyph.advance, 8);
    CHECK_EQ_INT(glyph.rows[1], 0x4200);
    CHECK(Result_Ignore(Fonts_LoadGlyph(&font, "あ", &glyph)));
    CHECK_EQ_INT(glyph.advance, 16);
    CHECK_EQ_INT(glyph.rows[2], 0x8421);
    CHECK(Result_Ignore(Fonts_LoadTramGlyph(&font, 'A', &glyph)));
    CHECK_EQ_INT(glyph.rows[0], 0x8100);
    CHECK(!Result_Ignore(Fonts_LoadTramGlyph(&font, 0x1f600, &glyph)));
    CHECK_EQ_INT(glyph.advance, 0);
    CHECK_EQ_INT(glyph.rows[0], 0);
    Fonts_Free(&font);
    Fonts_Free(&font);
    FontRegistry_Reset(false);
}

TEST(font_text_owns_glyphs_and_rejects_bad_characters)
{
    TEXT_FONT font = M_Font();
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    FONTS_TEXT text;
    CHECK(
        Result_Ignore(Fonts_LoadText(&font, "Aｱあ", &memory.allocator, &text)));
    CHECK_EQ_INT(text.count, 3);
    CHECK_EQ_INT(text.glyphs[0].rows[0], 0x8100);
    CHECK_EQ_INT(text.glyphs[1].rows[1], 0x4200);
    CHECK_EQ_INT(text.glyphs[2].rows[2], 0x8421);
    Fonts_Free(&font);
    FontRegistry_Reset(false);
    CHECK_EQ_INT(text.glyphs[2].rows[2], 0x8421);
    Fonts_FreeText(&text, &memory.allocator);
    Fonts_FreeText(&text, &memory.allocator);
    font = M_Font();
    CHECK(Result_Ignore(Fonts_LoadText(&font, "", &memory.allocator, &text)));
    CHECK_EQ_INT(text.count, 0);
    CHECK(text.glyphs == nullptr);
    CHECK(
        !Result_Ignore(Fonts_LoadText(&font, "A髙", &memory.allocator, &text)));
    CHECK(text.glyphs == nullptr);
    CHECK_EQ_INT(memory.live_bytes, 0);
    const char malformed[] = { (char)0xc0, (char)0xaf, 0 };
    CHECK(!Result_Ignore(
        Fonts_LoadText(&font, malformed, &memory.allocator, &text)));
    TEXT_GLYPH glyph;
    const char *const invalid[] = { "", "AB", "😀", malformed };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); i++) {
        CHECK(!Result_Ignore(Fonts_LoadGlyph(&font, invalid[i], &glyph)));
        CHECK_EQ_INT(glyph.advance, 0);
    }
    Fonts_Free(&font);
    CHECK(!Result_Ignore(Fonts_LoadGlyph(&font, "A", &glyph)));
    CHECK_EQ_INT(memory.live_blocks, 0);
    CHECK_EQ_INT(memory.size_errors, 0);
    FontRegistry_Reset(false);
}

TEST(font_registry_skips_invalid_rom)
{
    FontRegistry_Reset(false);
    const uint8_t bad[] = { 0 };
    FontRegistry_AddFile("FONT.ROM", "invalid test font", bad, sizeof(bad));
    TEXT_FONT font;
    CHECK(!Result_Ignore(Fonts_Load(&font)));
    CHECK(font.rom == nullptr);
    Fonts_Free(&font);
    FontRegistry_Reset(false);
}

TEST(gaiji_geometry_and_high_bit_order)
{
    uint8_t *const pixels = Mem_AllocZ(256 * 256);
    pixels[0] = 1;
    pixels[255 * 256 + 255] = 1;
    BFNT bank = {
        .width = 16,
        .height = 16,
        .count = 256,
        .first = 0,
        .bits_per_pixel = 1,
        .pixels = pixels,
    };
    TEXT_GLYPH *const glyphs = Mem_Alloc(256 * sizeof(*glyphs));
    CHECK(Result_Ignore(Fonts_LoadGaiji(&bank, glyphs)));
    CHECK_EQ_INT(glyphs[0].rows[0], 0x8000);
    CHECK_EQ_INT(glyphs[255].rows[15], 1);
    CHECK_EQ_INT(glyphs[0].advance, 16);
    bank.width = 8;
    CHECK(!Result_Ignore(Fonts_LoadGaiji(&bank, glyphs)));
    CHECK_EQ_INT(glyphs[0].rows[0], 0x8000);
    Mem_Free(glyphs);
    Mem_Free(pixels);
}

TEST(bdf_fallback_after_invalid_rom)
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
    FontRegistry_AddFile("FONT.ROM", "synthetic invalid ROM", "bad", 3);
    FontRegistry_AddFile(
        "shnmk16.bdf", "synthetic BDF", full, sizeof(full) - 1);
    FontRegistry_AddFile(
        "shnm8x16r.bdf", "synthetic BDF", half, sizeof(half) - 1);
    TEXT_FONT font;
    CHECK(Result_Ignore(Fonts_Load(&font)));
    TEXT_GLYPH glyph;
    CHECK(Result_Ignore(Fonts_LoadGlyph(&font, "A", &glyph)));
    CHECK_EQ_INT(glyph.rows[0], 0xa500);
    CHECK_EQ_INT(glyph.advance, 8);
    CHECK(Result_Ignore(Fonts_LoadTramGlyph(&font, 'A', &glyph)));
    CHECK_EQ_INT(glyph.rows[0], 0xa500);
    Fonts_Free(&font);
    FontRegistry_Reset(false);
}
