#include "tests/test.h"
#include "th02/assets/loaders/font_assets.h"
#include "th02/display/draw.h"
#include "th02/display/text.h"
#include "th02/display/video.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/io/reader.h"
#include "core/text/font_registry.h"

static void M_SetCell(
    uint8_t *const bytes, const uint16_t address, const uint16_t bits)
{
    const size_t offset =
        0x1800 + (((address >> 8) - 0x21) * 96 + (address & 255) - 0x20) * 32;
    bytes[offset] = bits >> 8;
    bytes[offset + 16] = bits & 255;
}

static RESULT M_ReadText(
    const TEXT_FONT *const font, const uint8_t *const bytes, const size_t size,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    const RESULT result =
        FontAssets_ReadGlyphs(&reader, size, font, allocator, out);
    Reader_Close(&reader);
    return result;
}

TEST(registered_rom_drives_both_planes_without_merging_unicode_aliases)
{
    FontRegistry_Reset(false);
    uint8_t *const bytes = Mem_AllocZ(288768);
    bytes[0x800 + 'A' * 16] = 0x80;
    M_SetCell(bytes, 0x2941, 0x4000);
    M_SetCell(bytes, 0x2262, 0x2001);
    M_SetCell(bytes, 0x2d70, 0x1002);
    FontRegistry_AddFile("font.rom", "test", bytes, 288768);
    Mem_Free(bytes);
    TEXT_FONT font;
    CHECK(Result_Ignore(FontAssets_Load(&font)));
    ARENA arena;
    Arena_Create(&arena, "text font integration", 1024 * 1024);
    const uint8_t field[] = { 'A', 0x81, 0xe0, 0x87, 0x90 };
    FONTS_TEXT text;
    CHECK(Result_Ignore(M_ReadText(
        &font, field, sizeof(field), Arena_Allocator(&arena), &text)));
    CHECK_EQ_INT(text.count, 3);
    CHECK_EQ_INT(text.glyphs[0].rows[0], 0x4000);
    CHECK_EQ_INT(text.glyphs[1].rows[0], 0x2001);
    CHECK_EQ_INT(text.glyphs[2].rows[0], 0x1002);
    CHECK_EQ_INT(text.tram.count, 3);
    CHECK_EQ_INT(text.tram.glyphs[0].full.rows[0], 0x8000);
    CHECK_EQ_INT(text.tram.glyphs[1].full.rows[0], 0x2001);
    CHECK_EQ_INT(text.tram.glyphs[2].full.rows[0], 0x1002);
    TEXT_GLYPH glyph;
    CHECK(Result_Ignore(FontAssets_LoadTramGlyph(&font, 'A', &glyph)));
    CHECK_EQ_INT(glyph.rows[0], 0x8000);

    Text_InitRam();
    Text_PutText(0, 0, &text.tram, UINT16_MAX, 0xe1);
    uint8_t *const pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    Text_Scanout(pixels, VIDEO_WIDTH);
    CHECK_EQ_INT(pixels[0], 8);
    CHECK_EQ_INT(pixels[1], 0);
    CHECK_EQ_INT(pixels[10], 8);
    CHECK_EQ_INT(pixels[23], 8);
    CHECK_EQ_INT(pixels[27], 8);
    CHECK_EQ_INT(pixels[38], 8);
    Mem_Free(pixels);
    FontAssets_Free(&font);
    CHECK(font.rom == nullptr);
    FontRegistry_Reset(false);
    Video_Init(Arena_Allocator(&arena));

    Draw_ClipReset();

    Draw_Text(text.glyphs, text.count, 0, 0, 7, false);
    CHECK_EQ_INT(g_Video->pages[0][0], 0);
    CHECK_EQ_INT(g_Video->pages[0][1], 7);
    CHECK_EQ_INT(g_Video->pages[0][10], 7);
    CHECK_EQ_INT(g_Video->pages[0][23], 7);
    CHECK_EQ_INT(g_Video->pages[0][27], 7);
    CHECK_EQ_INT(g_Video->pages[0][38], 7);
    Arena_Free(&arena);
}

TEST(bundled_bdf_names_supply_graphics_ascii_after_a_bad_preferred_font)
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
    FontRegistry_AddFile("FONT.ROM", "test", "bad", 3);
    FontRegistry_AddFile("shnmk16.bdf", "test", full, sizeof(full) - 1);
    FontRegistry_AddFile("shnm8x16r.bdf", "test", half, sizeof(half) - 1);
    TEXT_FONT font;
    CHECK(Result_Ignore(FontAssets_Load(&font)));
    TEXT_GLYPH glyph;
    CHECK(Result_Ignore(FontAssets_LoadTramGlyph(&font, 'A', &glyph)));
    CHECK_EQ_INT(glyph.rows[0], 0xa500);
    ARENA arena;
    Arena_Create(&arena, "bdf graphics text", 8192);
    FONTS_TEXT text;
    CHECK(Result_Ignore(
        FontAssets_LoadText(&font, "A", Arena_Allocator(&arena), &text)));
    CHECK_EQ_INT(text.glyphs[0].rows[0], 0xa500);
    Arena_Free(&arena);
    FontAssets_Free(&font);
    FontRegistry_Reset(false);
}

TEST(missing_fonts_and_unsupported_graphics_selectors_fail_explicitly)
{
    FontRegistry_Reset(false);
    TEXT_FONT font;
    CHECK(!Result_Ignore(FontAssets_Load(&font)));
    CHECK(font.rom == nullptr);
    FontAssets_Free(&font);
    uint8_t *const bytes = Mem_AllocZ(288768);
    FontRegistry_AddFile("FONT.ROM", "test", bytes, 288768);
    Mem_Free(bytes);
    CHECK(Result_Ignore(FontAssets_Load(&font)));
    ARENA arena;
    Arena_Create(&arena, "invalid text font selector", 8192);
    const uint8_t field[] = { 0xf0, 0x40 };
    FONTS_TEXT text;
    CHECK(!Result_Ignore(M_ReadText(
        &font, field, sizeof(field), Arena_Allocator(&arena), &text)));
    CHECK_EQ_INT(arena.used, 0);
    CHECK(text.glyphs == nullptr && text.tram.glyphs == nullptr);
    FontAssets_Free(&font);
    FontRegistry_Reset(false);
    Arena_Free(&arena);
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

TEST(fallback_letters_take_one_cell)
{
    TEXT_FONT font = M_FallbackFont();
    ARENA arena;
    Arena_Create(&arena, "fallback text", 8192);
    FONTS_TEXT text;
    CHECK(Result_Ignore(
        FontAssets_LoadText(&font, "ł", Arena_Allocator(&arena), &text)));
    CHECK_EQ_INT(text.count, 1);
    CHECK_EQ_INT(text.glyphs[0].advance, 8);
    CHECK_EQ_INT(text.glyphs[0].rows[12], 0x4200);
    const FONTS_TRAM_GLYPH *const tram = &text.tram.glyphs[0];
    CHECK_EQ_INT(tram->full.advance, 8);
    CHECK_EQ_INT(tram->full.rows[13], 0x8100);
    CHECK_EQ_INT(tram->partial.advance, 8);
    CHECK_EQ_INT(tram->source_end, 2);
    Arena_Free(&arena);
    FontAssets_Free(&font);
    FontRegistry_Reset(false);
}
