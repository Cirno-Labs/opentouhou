#include "tests/test.h"
#include "th04/display/text.h"
#include "th04/display/video.h"

static TEXT_FONT M_Font(void)
{
    uint8_t *const bytes = Mem_AllocZ(288768);
    bytes[0x800 + 'A' * 16] = 0x81;
    const size_t jis = 0x1800 + (0x24 - 0x21) * 96 * 32 + (0x22 - 0x20) * 32;
    bytes[jis + 2] = 0x84;
    bytes[jis + 16 + 2] = 0x21;
    READER reader;
    Reader_OpenBuffer(&reader, bytes, 288768, nullptr);
    TEXT_FONT font;
    CHECK(Result_Ignore(FontRom_ReadT98(&reader, &font.rom)));
    Reader_Close(&reader);
    Mem_Free(bytes);
    return font;
}

TEST(native_selectors_pair_halves_and_independent_attributes)
{
    TEXT_FONT font = M_Font();
    TEXT_GLYPH glyph;
    CHECK(Result_Ignore(FontAssets_LoadGlyph(&font, "あ", &glyph)));
    CHECK_EQ_INT(glyph.selector, 0x2422);
    Text_InitRam();
    Text_SetFont(&font);
    Text_SetGaiji(nullptr);
    Text_PutGlyph(0, 0, &glyph, TEXT_RED);
    CHECK_EQ_INT(g_Text->codes[0][0], 0x2204);
    CHECK_EQ_INT(g_Text->codes[0][1], 0x2284);
    Text_FillAttributes(1, 0, 1, 0, TEXT_CYAN);
    uint8_t *const pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    Text_Scanout(pixels, 640);
    CHECK_EQ_INT(pixels[2 * 640], 3);
    CHECK_EQ_INT(pixels[2 * 640 + 5], 3);
    CHECK_EQ_INT(pixels[2 * 640 + 10], 6);
    CHECK_EQ_INT(pixels[2 * 640 + 15], 6);
    Text_PutGlyph(1, 0, &glyph, TEXT_BLUE);
    Text_Scanout(pixels, 640);
    CHECK_EQ_INT(pixels[2 * 640 + 10], 2);
    CHECK_EQ_INT(pixels[2 * 640 + 16], 2);
    CHECK_EQ_INT(pixels[2 * 640 + 21], 2);
    CHECK_EQ_INT(pixels[2 * 640 + 23], 0);
    Text_PutGlyph(79, 1, &glyph, TEXT_WHITE);
    CHECK_EQ_INT(g_Text->codes[1][79], 0x2204);
    CHECK_EQ_INT(g_Text->codes[2][0], 0x2284);
    Mem_Free(pixels);
    Text_ShutdownRam();
    FontAssets_Free(&font);
}

TEST(gaiji_selectors_and_reverse_blink)
{
    TEXT_GLYPH *const gaiji = Mem_AllocZ(256 * sizeof(*gaiji));
    for (size_t y = 0; y < 16; y++) {
        gaiji[1].rows[y] = 0x8001;
    }
    Text_InitRam();
    Text_SetFont(nullptr);
    Text_SetGaiji(gaiji);
    Text_PutGaiji(4, 2, 1, TEXT_RED | TEXT_BLINK);
    CHECK_EQ_INT(g_Text->codes[2][4], 0x0156);
    CHECK_EQ_INT(g_Text->codes[2][5], 0x8156);
    uint8_t *const pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    Text_Scanout(pixels, 640);
    CHECK_EQ_INT(pixels[32 * 640 + 32], 0);
    for (size_t i = 0; i < 32; i++) {
        Text_AdvanceBlink();
    }
    const TEXT_DISPLAY before = *g_Text;
    Text_Scanout(pixels, 640);
    CHECK_EQ_INT(pixels[32 * 640 + 32], 3);
    CHECK_EQ_INT(pixels[32 * 640 + 47], 3);
    CHECK(memcmp(g_Text, &before, sizeof(before)) == 0);
    Text_FillAttributes(4, 2, 4, 2, TEXT_CYAN | TEXT_BLINK | TEXT_REVERSE);
    for (size_t i = 0; i < 96; i++) {
        Text_AdvanceBlink();
    }
    CHECK_EQ_INT(g_Text->blink_frame, 0);
    Text_Scanout(pixels, 640);
    CHECK_EQ_INT(pixels[32 * 640 + 32], 6);
    CHECK_EQ_INT(pixels[32 * 640 + 39], 6);
    Text_SetVisible(false);
    Text_Scanout(pixels, 640);
    CHECK_EQ_INT(pixels[32 * 640 + 32], 0);
    Mem_Free(pixels);
    Text_ShutdownRam();
    Mem_Free(gaiji);
}

TEST(underline_spill_and_vertical_line_are_digital)
{
    Text_InitRam();
    Text_FillAttributes(0, 0, 0, 0, TEXT_WHITE | TEXT_UNDERLINE);
    Text_FillAttributes(1, 0, 1, 0, TEXT_BLUE);
    Text_FillAttributes(2, 0, 2, 0, TEXT_RED | TEXT_VERTICAL_LINE);
    uint8_t *const pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    Text_Scanout(pixels, 640);
    CHECK_EQ_INT(pixels[15 * 640 + 3], 0);
    CHECK_EQ_INT(pixels[15 * 640 + 4], 8);
    CHECK_EQ_INT(pixels[15 * 640 + 7], 8);
    CHECK_EQ_INT(pixels[15 * 640 + 8], 2);
    CHECK_EQ_INT(pixels[15 * 640 + 11], 2);
    CHECK_EQ_INT(pixels[20], 3);
    CHECK_EQ_INT(pixels[15 * 640 + 20], 3);
    Mem_Free(pixels);
    Text_ShutdownRam();
}

TEST(strings_publish_characters_before_the_attribute_span)
{
    Text_InitRam();
    TEXT_GLYPH *const glyphs = Mem_AllocZ(4200 * sizeof(*glyphs));
    for (size_t i = 0; i < 4200; i++) {
        glyphs[i].selector = 'A';
        glyphs[i].advance = 8;
    }
    const FONTS_TEXT text = { .glyphs = glyphs, .count = 4200 };
    Text_PutText(0, 0, &text, TEXT_WHITE);
    CHECK_EQ_INT(g_Text->codes[0][0], 'A');
    CHECK_EQ_INT(g_Text->attributes[0][0], TEXT_WHITE);
    CHECK_EQ_INT(g_Text->attributes[1][23], TEXT_WHITE);
    uint8_t *const indices = Mem_Alloc(4200);
    memset(indices, 49, 4200);
    Text_Clear(0);
    Text_PutGaijiText(0, 0, indices, 4200, TEXT_RED);
    CHECK_EQ_INT(g_Text->codes[0][0], 0x3156);
    CHECK_EQ_INT(g_Text->codes[0][1], 0xb156);
    CHECK_EQ_INT(g_Text->attributes[0][0], TEXT_RED);
    CHECK_EQ_INT(g_Text->attributes[24][79], TEXT_RED);
    Mem_Free(indices);
    Mem_Free(glyphs);
    Text_ShutdownRam();
}

TEST(word_cursor_wrap_preserves_visible_bank_and_vram_aliases)
{
    Video_Init(&g_HeapAllocator);
    Text_InitRam();
    TEXT_GLYPH *const glyphs = Mem_AllocZ(32768 * sizeof(*glyphs));
    for (size_t i = 0; i < 32768; i++) {
        glyphs[i].selector = 'A';
        glyphs[i].advance = 8;
    }
    const FONTS_TEXT text = { .glyphs = glyphs, .count = 32768 };
    Text_PutText(0, 0, &text, TEXT_WHITE);
    CHECK_EQ_INT(g_Text->codes[0][0], 'A');
    CHECK_EQ_INT(g_Text->attributes[0][0], 'A');
    CHECK_EQ_INT(g_Text->attributes[24][79], 'A');
    CHECK_EQ_INT(Video_ReadPlaneByte(0, 0, 0), 'A');
    CHECK_EQ_INT(Video_ReadPlaneByte(0, 0, 1), 0);
    CHECK_EQ_INT(Video_ReadPlaneByte(0, 1, 0), 0);
    Mem_Free(glyphs);
    Text_ShutdownRam();
    Video_Shutdown();
}
