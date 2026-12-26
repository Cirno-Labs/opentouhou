#include "tests/test.h"
#include "th05/assets/loaders/font_assets.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/text/font_registry.h"

#include <string.h>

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
    CHECK(Result_Ignore(FontAssets_Load(&font)));
    return font;
}

TEST(graphics_uses_direct_ank_and_full_jis)
{
    TEXT_FONT font = M_Font();
    TEXT_GLYPH glyph;
    CHECK(Result_Ignore(FontAssets_LoadGlyph(&font, "A", &glyph)));
    CHECK_EQ_INT(glyph.advance, 8);
    CHECK_EQ_INT(glyph.rows[0], 0x8100);
    CHECK(Result_Ignore(FontAssets_LoadGlyph(&font, " ", &glyph)));
    CHECK_EQ_INT(glyph.rows[0], 0x4000);
    CHECK(Result_Ignore(FontAssets_LoadGlyph(&font, "ｱ", &glyph)));
    CHECK_EQ_INT(glyph.advance, 8);
    CHECK_EQ_INT(glyph.rows[1], 0x4200);
    CHECK(Result_Ignore(FontAssets_LoadGlyph(&font, "あ", &glyph)));
    CHECK_EQ_INT(glyph.advance, 16);
    CHECK_EQ_INT(glyph.rows[2], 0x8421);
    CHECK(Result_Ignore(FontAssets_LoadTramGlyph(&font, 'A', &glyph)));
    CHECK_EQ_INT(glyph.rows[0], 0x8100);
    CHECK(!Result_Ignore(FontAssets_LoadTramGlyph(&font, 0x1f600, &glyph)));
    CHECK_EQ_INT(glyph.advance, 0);
    CHECK_EQ_INT(glyph.rows[0], 0);
    FontAssets_Free(&font);
    FontAssets_Free(&font);
    FontRegistry_Reset(false);
}

TEST(font_text_owns_glyphs_and_blanks_missing_characters)
{
    TEXT_FONT font = M_Font();
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
    FONTS_TEXT text;
    CHECK(Result_Ignore(
        FontAssets_LoadText(&font, "Aｱあ", Arena_Allocator(&memory), &text)));
    CHECK_EQ_INT(text.count, 3);
    CHECK_EQ_INT(text.glyphs[0].rows[0], 0x8100);
    CHECK_EQ_INT(text.glyphs[1].rows[1], 0x4200);
    CHECK_EQ_INT(text.glyphs[2].rows[2], 0x8421);
    FontAssets_Free(&font);
    FontRegistry_Reset(false);
    CHECK_EQ_INT(text.glyphs[2].rows[2], 0x8421);
    font = M_Font();
    CHECK(Result_Ignore(
        FontAssets_LoadText(&font, "", Arena_Allocator(&memory), &text)));
    CHECK_EQ_INT(text.count, 0);
    CHECK(text.glyphs == nullptr);
    // A character that the font or CP932 lacks loads as a blank
    // fullwidth space.
    CHECK(Result_Ignore(
        FontAssets_LoadText(&font, "A髙😀", Arena_Allocator(&memory), &text)));
    CHECK_EQ_INT(text.count, 3);
    CHECK_EQ_INT(text.glyphs[0].rows[0], 0x8100);
    for (int32_t i = 1; i < 3; i++) {
        CHECK_EQ_INT(text.glyphs[i].selector, 0x2121);
        CHECK_EQ_INT(text.glyphs[i].advance, 16);
        CHECK_EQ_INT(text.glyphs[i].rows[0], 0);
    }
    const char malformed[] = { (char)0xc0, (char)0xaf, 0 };
    CHECK(Result_Ignore(FontAssets_LoadText(
        &font, malformed, Arena_Allocator(&memory), &text)));
    CHECK_EQ_INT(text.count, 1);
    CHECK_EQ_INT(text.glyphs[0].selector, 0x2121);
    TEXT_GLYPH glyph;
    const char *const invalid[] = { "", "AB", "😀", malformed };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); i++) {
        CHECK(!Result_Ignore(FontAssets_LoadGlyph(&font, invalid[i], &glyph)));
        CHECK_EQ_INT(glyph.advance, 0);
    }
    FontAssets_Free(&font);
    CHECK(!Result_Ignore(FontAssets_LoadGlyph(&font, "A", &glyph)));
    FontRegistry_Reset(false);
    Arena_Free(&memory);
}

TEST(font_text_loads_text_of_any_length)
{
    TEXT_FONT font = M_Font();
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
    char long_text[4097];
    for (size_t i = 0; i + 3 < sizeof(long_text); i += 3) {
        memcpy(&long_text[i], "あ", 3);
    }
    long_text[4095] = 'A';
    long_text[4096] = 0;
    FONTS_TEXT text;
    CHECK(Result_Ignore(FontAssets_LoadText(
        &font, long_text, Arena_Allocator(&memory), &text)));
    CHECK_EQ_INT(text.count, 1366);
    CHECK_EQ_INT(text.glyphs[0].rows[2], 0x8421);
    CHECK_EQ_INT(text.glyphs[1364].rows[2], 0x8421);
    CHECK_EQ_INT(text.glyphs[1365].rows[0], 0x8100);
    FontAssets_Free(&font);
    FontRegistry_Reset(false);
    Arena_Free(&memory);
}

TEST(font_registry_skips_invalid_rom)
{
    FontRegistry_Reset(false);
    const uint8_t bad[] = { 0 };
    FontRegistry_AddFile("FONT.ROM", "invalid test font", bad, sizeof(bad));
    TEXT_FONT font;
    CHECK(!Result_Ignore(FontAssets_Load(&font)));
    CHECK(font.rom == nullptr);
    FontAssets_Free(&font);
    FontRegistry_Reset(false);
}

// Builds a launcher table with -G as the second of two members, whose
// "mov si" points 0xb9 bytes in, and marks two pixels.
static size_t M_ZunCom(uint8_t *const bytes, const size_t size)
{
    memset(bytes, 0, size);
    const size_t member = 0x400;
    const size_t pixels = member + 0xb9;
    const size_t end = pixels + 256 * 16 * 2;
    bytes[0x20e] = 2;
    memcpy(&bytes[0x210], "-O      -G      ", 16);
    const uint16_t offsets[] = { 0x350, member - 0x2f, end - 0x2f };
    for (size_t i = 0; i < ARRAY_SIZE(offsets); i++) {
        bytes[0x310 + i * 2] = (uint8_t)offsets[i];
        bytes[0x310 + i * 2 + 1] = (uint8_t)(offsets[i] >> 8);
    }
    bytes[member + 7] = 0xbe;
    bytes[member + 8] = 0xb9;
    bytes[member + 9] = 0x01;
    bytes[pixels] = 0x80;
    bytes[end - 1] = 0x01;
    return end;
}

static bool M_LoadGaiji(
    const uint8_t *const bytes, const size_t size, TEXT_GLYPH *const glyphs)
{
    READER reader = {};
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    const bool ok = Result_Ignore(FontAssets_LoadGaiji(&reader, glyphs));
    Reader_Close(&reader);
    return ok;
}

TEST(gaiji_member_geometry_and_high_bit_order)
{
    uint8_t *const bytes = Mem_AllocZ(0x3000);
    const size_t size = M_ZunCom(bytes, 0x3000);
    TEXT_GLYPH *const glyphs = Mem_AllocZ(256 * sizeof(*glyphs));
    CHECK(M_LoadGaiji(bytes, size, glyphs));
    CHECK_EQ_INT(glyphs[0].rows[0], 0x8000);
    CHECK_EQ_INT(glyphs[0].rows[1], 0);
    CHECK_EQ_INT(glyphs[255].rows[15], 1);
    CHECK_EQ_INT(glyphs[0].advance, 16);
    CHECK_EQ_INT(glyphs[0].selector, 0);
    Mem_Free(glyphs);
    Mem_Free(bytes);
}

TEST(gaiji_rejects_bad_tables_and_keeps_out)
{
    uint8_t *const bytes = Mem_AllocZ(0x3000);
    TEXT_GLYPH *const glyphs = Mem_AllocZ(256 * sizeof(*glyphs));
    glyphs[0].rows[0] = 0x1234;
    for (size_t change = 0; change < 6; change++) {
        size_t size = M_ZunCom(bytes, 0x3000);
        switch (change) {
        case 0:
            size--;
            break;
        case 1:
            bytes[0x20e] = 1;
            break;
        case 2:
            bytes[0x20e] = 33;
            break;
        case 3:
            bytes[0x400 + 7] = 0xbf;
            break;
        case 4:
            bytes[0x314]--;
            break;
        default:
            size = 0x20f;
            break;
        }
        CHECK(!M_LoadGaiji(bytes, size, glyphs));
        CHECK_EQ_INT(glyphs[0].rows[0], 0x1234);
    }
    Mem_Free(glyphs);
    Mem_Free(bytes);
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
    CHECK(Result_Ignore(FontAssets_Load(&font)));
    TEXT_GLYPH glyph;
    CHECK(Result_Ignore(FontAssets_LoadGlyph(&font, "A", &glyph)));
    CHECK_EQ_INT(glyph.rows[0], 0xa500);
    CHECK_EQ_INT(glyph.advance, 8);
    CHECK(Result_Ignore(FontAssets_LoadTramGlyph(&font, 'A', &glyph)));
    CHECK_EQ_INT(glyph.rows[0], 0xa500);
    FontAssets_Free(&font);
    FontRegistry_Reset(false);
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
    CHECK(Result_Ignore(FontAssets_LoadTramGlyph(&font, U'ł', &glyph)));
    CHECK_EQ_INT(glyph.advance, 8);
    CHECK_EQ_INT(glyph.rows[13], 0x8100);
    FontAssets_Free(&font);
    FontRegistry_Reset(false);
}
