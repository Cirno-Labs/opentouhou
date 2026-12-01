#include "tests/test.h"
#include "th03/display/text.h"

#include "core/base/memory.h"

#include <string.h>

TEST(overlapping_half_cell_writes_preserve_the_other_half_and_attributes)
{
    Text_InitRam();
    Text_Clear(TEXT_WHITE);
    TEXT_GLYPH wide = { .rows = { 0x81a5 }, .advance = 16 };
    TEXT_GLYPH half = { .rows = { 0x4200 }, .advance = 8 };
    Text_PutGlyph(4, 2, &wide, TEXT_RED);
    Text_PutGlyph(5, 2, &half, TEXT_BLUE);
    CHECK_EQ_INT(g_Text->cells[2][4].rows[0], 0x81);
    CHECK_EQ_INT(g_Text->cells[2][5].rows[0], 0x42);
    CHECK_EQ_INT(g_Text->cells[2][4].attribute, TEXT_RED);
    CHECK_EQ_INT(g_Text->cells[2][5].attribute, TEXT_BLUE);
    Text_FillAttributes(4, 2, 4, 2, TEXT_GREEN);
    CHECK_EQ_INT(g_Text->cells[2][4].rows[0], 0x81);
    CHECK_EQ_INT(g_Text->cells[2][5].attribute, TEXT_BLUE);
}

TEST(reversed_black_hud_border_is_opaque_and_dac_independent)
{
    Text_InitRam();
    Text_Clear(TEXT_BLACK | TEXT_REVERSE);
    Text_FillAttributes(2, 1, 37, 24, TEXT_WHITE);
    Text_FillAttributes(42, 1, 77, 24, TEXT_WHITE);
    uint8_t *const pixels = Mem_Alloc(640 * 400);
    Text_Scanout(pixels, 640);
    CHECK_EQ_INT(pixels[0], 1);
    CHECK_EQ_INT(pixels[16 * 640 + 16], 0);
    CHECK_EQ_INT(pixels[399 * 640 + 303], 0);
    CHECK_EQ_INT(pixels[399 * 640 + 304], 1);
    CHECK_EQ_INT(pixels[399 * 640 + 336], 0);
    CHECK_EQ_INT(pixels[399 * 640 + 624], 1);
    Mem_Free(pixels);
}

TEST(blink_advances_only_on_edges_even_while_hidden_and_scanout_is_read_only)
{
    Text_InitRam();
    TEXT_GLYPH glyph = { .rows = { 0x8000 }, .advance = 8 };
    Text_PutGlyph(0, 0, &glyph, TEXT_YELLOW | TEXT_BLINK);
    uint8_t *const pixels = Mem_Alloc(648 * 400);
    memset(pixels, 255, 648 * 400);
    for (size_t edge = 0; edge < 256; edge++) {
        Text_SetVisible(edge >= 16);
        const TEXT_DISPLAY before = *g_Text;
        Text_Scanout(pixels, 648);
        CHECK_EQ_INT(pixels[0], edge % 128 >= 32 ? 7 : 0);
        CHECK_EQ_INT(pixels[640], 255);
        CHECK(memcmp(&before, g_Text, sizeof(before)) == 0);
        Text_AdvanceBlink();
    }
    Mem_Free(pixels);
}

TEST(underline_uses_neighbor_color_and_vertical_line_draws_at_cell_center)
{
    Text_InitRam();
    Text_Clear(TEXT_WHITE);
    Text_FillAttributes(0, 0, 0, 0, TEXT_RED | TEXT_UNDERLINE);
    Text_FillAttributes(1, 0, 1, 0, TEXT_BLUE | TEXT_VERTICAL_LINE);
    uint8_t *const pixels = Mem_Alloc(640 * 400);
    Text_Scanout(pixels, 640);
    CHECK_EQ_INT(pixels[12], 2);
    CHECK_EQ_INT(pixels[15 * 640 + 3], 0);
    CHECK_EQ_INT(pixels[15 * 640 + 4], 3);
    CHECK_EQ_INT(pixels[15 * 640 + 7], 3);
    CHECK_EQ_INT(pixels[15 * 640 + 8], 2);
    CHECK_EQ_INT(pixels[15 * 640 + 11], 2);
    CHECK_EQ_INT(pixels[15 * 640 + 12], 2);
    Mem_Free(pixels);
}
