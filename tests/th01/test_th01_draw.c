#include "tests/test.h"
#include "tests/test_fonts.h"
#include "tests/th01/fakes/program.h"
#include "tests/th01/th01_video.h"
#include "th01/assets/loaders/font_assets.h"
#include "th01/assets/loaders/route_select.h"
#include "th01/display/draw.h"
#include "th01/hud.h"
#include "th01/item_pool.h"
#include "th01/stage_bonus.h"
#include "th01/strings.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/io/reader.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

// あ, 0x2422, and Ａ, 0x2341.
static const char m_BdfFull[] =
    "STARTFONT 2.1\n"
    "STARTPROPERTIES 4\n"
    "PIXEL_SIZE 16\n"
    "FONT_ASCENT 14\n"
    "FONT_DESCENT 2\n"
    "CHARSET_REGISTRY \"JISX0208.1990\"\n"
    "ENDPROPERTIES\n"
    "CHARS 2\n"
    "STARTCHAR 2422\n"
    "ENCODING 9250\n"
    "BBX 16 16 0 -2\n"
    "BITMAP\n"
    "8001\n0550\n0000\n0000\n0000\n0000\n0000\n0000\n"
    "0000\n0000\n0000\n0000\n0000\n0000\n0000\nFFFF\n"
    "ENDCHAR\n"
    "STARTCHAR 2341\n"
    "ENCODING 9025\n"
    "BBX 16 1 0 12\n"
    "BITMAP\n"
    "4002\n"
    "ENDCHAR\n"
    "ENDFONT\n";

// A, 0x41, and ｱ, 0xB1.
static const char m_BdfHalf[] =
    "STARTFONT 2.1\n"
    "STARTPROPERTIES 4\n"
    "PIXEL_SIZE 16\n"
    "FONT_ASCENT 14\n"
    "FONT_DESCENT 2\n"
    "CHARSET_REGISTRY \"JISX0201.1976\"\n"
    "ENDPROPERTIES\n"
    "CHARS 2\n"
    "STARTCHAR A\n"
    "ENCODING 65\n"
    "BBX 8 1 0 12\n"
    "BITMAP\n"
    "45\n"
    "ENDCHAR\n"
    "STARTCHAR a\n"
    "ENCODING 177\n"
    "BBX 8 1 0 -2\n"
    "BITMAP\n"
    "81\n"
    "ENDCHAR\n"
    "ENDFONT\n";

// Code points that th01 draws besides those of the HUD, item, bonus and
// route loaders: the title and options menus, the pause and continue menus,
// the ending and the high score list.
static const char *const m_Drawn[] = {
    "th01/opening_strings.h",
    "   ＳＴＡＲＴ   ",
    "ＣＯＮＴＩＮＵＥ",
    "　ＯＰＴＩＯＮ　",
    "　　ＱＵＩＴ　　",
    "　ＲＡＮＫ　 ",
    " ＭＵＳＩＣ  ",
    "ＰＬＡＹＥＲ ",
    "Ｍ．ＴＥＳＴ ",
    "　ＱＵＩＴ　 ",
    "ＭＵＳＩＣ　Ｎｏ．",
    "　　Ｑｕｉｔ      ",
    " EASY ",
    "NORMAL",
    " HARD ",
    "LUNATIC",
    "  OFF ",
    "  FM  ",
    "   3  ",
    "   4  ",
    "   5  ",
    "   6  ",
    "   7  ",
    " ＨＩＴ　ＫＥＹ",
    "    A Sacret Lot",
    "      風の神社     ",
    "     永遠の巫女    ",
    "  Highly Responsive",
    "     東方怪奇談    ",
    "  Oriental Magician",
    "　  破邪の小太刀　 ",
    " The Legend of KAGE",
    "Positive and Negative",
    "　　  天使伝説　　 ",
    "　　　  魔鏡　　　 ",
    "いざ倒れ逝くその時まで",
    "　　死なばもろとも　　",
    "　　  星幽剣士",
    "　　　アイリス",
    "0123456789０１２３４５６７８９ "
    "STAGEHARRYUP東方★靈異伝ＰＡＵＳＥ再開終了本当にしちゃうの？　うそ"
    "ですぅはいっ●ｃｏｎｔｉｎｕｅＹｅｓＮｏ",
    " !\"#$%&'()*+,-./"
    "0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`"
    "abcdefghijklmnopqrstuvwxyz{|}~"
    "★　あおかたちっなのみるをんアィイエキクゲコサザスタッテトドナニハ"
    "パピホマミムモュラリルンヴー世丹九人今伝似号合回地堕墟子実帝度廃得"
    "数断方易最東林様樹檎殿炎点猿獄界異社神祠禁称終経総腐葉超越難靈静非"
    "面類高魔黄鼎（）０１２５６～",
    "東方靈異伝　強者の記録イージーノーマルハードルナティック"
    "霊位名前得点ステージ・ルート靈神太元帥明王天仙地人女陰陽師媒修業者"
    "＿＿＿＿＿＿＿＿魔界地獄－社無完 "
    "ａｂｃｄｅｆｇｈｉｊｋｌｍｎｏｐｑｒｓｔｕｖｗｘｙｚ"
    "ＡＢＣＤＥＦＧＨＩＪＫＬＭＮＯＰＱＲＳＴＵＶＷＸＹＺ"
    "０１２３４５６７８９！？＃＆＊§☆◆∞∴♂♀…“”／．・SP←→終",
};

static FONT_ROM *M_Rom(
    const char *const full, const size_t full_size, const char *const half,
    const size_t half_size)
{
    READER full_reader;
    READER half_reader;
    Reader_OpenBuffer(&full_reader, full, full_size, "full");
    Reader_OpenBuffer(&half_reader, half, half_size, "half");
    FONT_ROM *rom = nullptr;
    CHECK(IS_OK(FontRom_ReadBdf(&full_reader, &half_reader, &rom)));
    Reader_Close(&full_reader);
    Reader_Close(&half_reader);
    return rom;
}

static FONT_ROM *M_TestRom(void)
{
    return M_Rom(
        m_BdfFull, sizeof(m_BdfFull) - 1, m_BdfHalf, sizeof(m_BdfHalf) - 1);
}

static void M_CheckInked(const FONTS_TEXT *const font)
{
    for (int32_t i = 0; i < font->count; i++) {
        const TEXT_GLYPH *const glyph = &font->glyphs[i];
        uint16_t ink = 0;
        for (int32_t y = 0; y < 16; y++) {
            ink |= glyph->rows[y];
        }
        if (glyph->code_point != 0x20 && glyph->code_point != 0x3000
            && ink == 0) {
            fprintf(stderr, "U+%04X has no ink\n", glyph->code_point);
            CHECK(ink != 0);
        }
    }
}

static void M_Setup(ARENA *const arena)
{
    Arena_Create(arena, "text test", 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    Th01Test_Fill(3);
}

static FONTS_TEXT M_Font(const ALLOCATOR *const allocator)
{
    const TEXT_GLYPH glyphs[] = {
        { .code_point = 0x3042, .rows = { 0x8001, 0x0550 }, .width = 16 },
        { .code_point = 'A', .rows = { 0x4500, 0x8100 }, .width = 8 },
        { .code_point = 0x20, .width = 8 },
        { .code_point = 0xff21, .rows = { 0x8001, 0x0550 }, .width = 16 },
        { .code_point = 0xff71, .rows = { 0x8100, 0x1800 }, .width = 8 },
        { .code_point = 0x3000, .width = 16 },
    };
    FONTS_TEXT font;
    CHECK(IS_OK(
        FontAssets_LoadGlyphs(glyphs, ARRAY_SIZE(glyphs), allocator, &font)));
    return font;
}

static void M_Row(
    const int32_t page, const int32_t x, const int32_t y, const int32_t width,
    const uint16_t mask, const uint8_t color, const uint8_t background)
{
    for (int32_t i = 0; i < width; i++) {
        CHECK_EQ_INT(
            Th01Test_Pixel(page, x + i, y),
            (mask & (0x8000u >> i)) != 0 ? color : background);
    }
}

// Returns the width that Draw_Text underlines for text, leaving video
// unchanged.
static int32_t M_Measure(
    const FONTS_TEXT *const font, const char *const text, const int32_t spacing)
{
    uint8_t *const saved = Mem_Alloc(VIDEO_PAGE_SIZE);
    memcpy(saved, g_Video->pages[0], VIDEO_PAGE_SIZE);
    memset(g_Video->pages[0], 0, VIDEO_WIDTH * 18);
    const DRAW_TEXT_STYLE style = { .spacing = spacing, .underline = true };
    Draw_Text(font, text, 0, 0, 1, &style, false);
    int32_t width = 0;
    while (width < VIDEO_WIDTH && Th01Test_Pixel(0, width, 17) == 7) {
        width++;
    }
    memcpy(g_Video->pages[0], saved, VIDEO_PAGE_SIZE);
    Mem_Free(saved);
    return width;
}

TEST(bitmap_loading_sorts_copies_and_preserves_caller_storage)
{
    ARENA arena;
    Arena_Create(&arena, "glyphs", 4096);
    TEXT_GLYPH glyphs[] = {
        { .code_point = 0x3042, .rows = { 0x8001 }, .width = 16 },
        { .code_point = 'A', .rows = { 0x8100 }, .width = 8 },
    };
    FONTS_TEXT font;
    CHECK(IS_OK(
        FontAssets_LoadGlyphs(glyphs, 2, Arena_Allocator(&arena), &font)));
    CHECK_EQ_INT(font.count, 2);
    CHECK_EQ_INT(font.glyphs[0].code_point, 'A');
    CHECK_EQ_INT(glyphs[0].code_point, 0x3042);
    glyphs[1].rows[0] = 0;
    CHECK_EQ_INT(FontAssets_FindGlyph(&font, 'A')->rows[0], 0x8100);
    CHECK_EQ_INT(FontAssets_FindGlyph(&font, 0x3042)->width, 16);
    CHECK(FontAssets_FindGlyph(&font, 'B') == nullptr);
    CHECK((const uint8_t *)font.glyphs >= arena.base);
    CHECK(
        (const uint8_t *)(font.glyphs + font.count) <= arena.base + arena.used);
    Arena_Free(&arena);
}

TEST(invalid_bitmap_records_leave_no_caller_allocations)
{
    ARENA arena;
    Arena_Create(&arena, "invalid glyphs", 4096);
    FONTS_TEXT font;
    TEXT_GLYPH glyphs[2] = {
        { .code_point = 'A', .width = 8 },
        { .code_point = 'A', .width = 8 },
    };
    CHECK(!Result_Ignore(
        FontAssets_LoadGlyphs(glyphs, 2, Arena_Allocator(&arena), &font)));
    CHECK(font.glyphs == nullptr && font.count == 0);
    CHECK_EQ_INT(arena.used, 0);
    glyphs[0].code_point = 0xd800;
    CHECK(!Result_Ignore(
        FontAssets_LoadGlyphs(glyphs, 1, Arena_Allocator(&arena), &font)));
    glyphs[0].code_point = 0x110000;
    CHECK(!Result_Ignore(
        FontAssets_LoadGlyphs(glyphs, 1, Arena_Allocator(&arena), &font)));
    glyphs[0].code_point = 'A';
    glyphs[0].width = 16;
    CHECK(!Result_Ignore(
        FontAssets_LoadGlyphs(glyphs, 1, Arena_Allocator(&arena), &font)));
    glyphs[0].width = 8;
    glyphs[0].rows[0] = 1;
    CHECK(!Result_Ignore(
        FontAssets_LoadGlyphs(glyphs, 1, Arena_Allocator(&arena), &font)));
    glyphs[0].rows[0] = 0;
    glyphs[0].code_point = '\n';
    CHECK(!Result_Ignore(
        FontAssets_LoadGlyphs(glyphs, 1, Arena_Allocator(&arena), &font)));
    CHECK(!Result_Ignore(
        FontAssets_LoadGlyphs(nullptr, 1, Arena_Allocator(&arena), &font)));
    CHECK(!Result_Ignore(
        FontAssets_LoadGlyphs(glyphs, -1, Arena_Allocator(&arena), &font)));
    CHECK(IS_OK(
        FontAssets_LoadGlyphs(nullptr, 0, Arena_Allocator(&arena), &font)));
    CHECK(font.glyphs == nullptr && font.count == 0);
    CHECK_EQ_INT(arena.used, 0);
    Arena_Free(&arena);
}

TEST(measurement_uses_source_cells_and_excludes_the_final_gap)
{
    ARENA arena;
    M_Setup(&arena);
    const FONTS_TEXT font = M_Font(Arena_Allocator(&arena));
    for (int32_t spacing = 0; spacing <= 7; spacing++) {
        const DRAW_TEXT_STYLE style = { .spacing = spacing };
        CHECK_EQ_INT(
            Draw_MeasureText(&font, "AあＡｱ　", &style), 64 + 4 * spacing);
        CHECK_EQ_INT(Draw_MeasureText(&font, "", &style), 0);
        CHECK_EQ_INT(Draw_MeasureText(&font, "A", &style), 8);
        CHECK_EQ_INT(M_Measure(&font, "AあＡｱ　", spacing), 64 + 4 * spacing);
    }
    Arena_Free(&arena);
}

TEST(controls_map_to_halfwidth_space_and_unknown_scalars_keep_their_cells)
{
    ARENA arena;
    M_Setup(&arena);
    const FONTS_TEXT font = M_Font(Arena_Allocator(&arena));
    const DRAW_TEXT_STYLE style = {};
    CHECK_EQ_INT(
        M_Measure(
            &font,
            "A\n\t\x7f\xc2\x85"
            "B東",
            0),
        64);
    CHECK(
        FontAssets_FindGlyph(&font, '\n') == FontAssets_FindGlyph(&font, ' '));
    Draw_Text(&font, "\nB東", 10, 10, 10, &style, false);
    for (int32_t y = 10; y < 26; y++) {
        for (int32_t x = 10; x < 42; x++) {
            CHECK_EQ_INT(Th01Test_Pixel(0, x, y), 3);
        }
    }
    Arena_Free(&arena);
}

TEST(weights_clip_left_overflow_and_preserve_source_holes)
{
    ARENA arena;
    M_Setup(&arena);
    const FONTS_TEXT font = M_Font(Arena_Allocator(&arena));
    const uint16_t masks[] = { 0x4500, 0xcf00, 0xcb00, 0xdf00 };
    const uint16_t second[] = { 0x8100, 0x8300, 0x8300, 0x8700 };
    for (int32_t weight = DRAW_TEXT_NORMAL; weight <= DRAW_TEXT_BLACK;
         weight++) {
        DRAW_TEXT_STYLE style = { .weight = weight };
        Draw_Text(&font, "A", 10, 10 + weight * 20, 10, &style, false);
        M_Row(0, 10, 10 + weight * 20, 8, masks[weight], 10, 3);
        M_Row(0, 10, 11 + weight * 20, 8, second[weight], 10, 3);
        CHECK_EQ_INT(Th01Test_Pixel(0, 9, 10 + weight * 20), 3);
        CHECK_EQ_INT(Th01Test_Pixel(0, 18, 10 + weight * 20), 3);
    }
    Arena_Free(&arena);
}

TEST(bold_fix_draws_the_left_dots_of_a_glyph)
{
    ARENA arena;
    M_Setup(&arena);
    const FONTS_TEXT font = M_Font(Arena_Allocator(&arena));
    const DRAW_TEXT_STYLE bold = { .weight = DRAW_TEXT_BOLD };
    const DRAW_TEXT_STYLE black = { .weight = DRAW_TEXT_BLACK };
    Draw_Text(&font, "A", 10, 10, 10, &bold, false);
    CHECK_EQ_INT(Th01Test_Pixel(0, 9, 11), 3);
    Draw_Text(&font, "A", 10, 30, 10, &bold, true);
    M_Row(0, 8, 31, 10, 0x60c0, 10, 3);
    Draw_Text(&font, "A", 10, 50, 10, &black, true);
    M_Row(0, 8, 51, 10, 0xe1c0, 10, 3);
    const DRAW_TEXT_STYLE reverse = {
        .weight = DRAW_TEXT_BOLD,
        .reverse = true,
    };
    Draw_Text(&font, "A", 10, 70, 10, &reverse, true);
    M_Row(0, 8, 71, 2, 0, 10, 3);
    Arena_Free(&arena);
}

TEST(reverse_follows_weight_and_uses_the_full_or_half_cell_mask)
{
    ARENA arena;
    M_Setup(&arena);
    const FONTS_TEXT font = M_Font(Arena_Allocator(&arena));
    const DRAW_TEXT_STYLE style = { .weight = DRAW_TEXT_BOLD, .reverse = true };
    Draw_Text(&font, "Aあ", 10, 10, 26, &style, false);
    M_Row(0, 10, 10, 8, 0x3400, 10, 3);
    M_Row(0, 18, 10, 16, 0x7ffc, 10, 3);
    CHECK_EQ_INT(Th01Test_Pixel(0, 34, 10), 3);
    Arena_Free(&arena);
}

TEST(fullwidth_and_halfwidth_glyphs_advance_with_spacing)
{
    ARENA arena;
    M_Setup(&arena);
    const FONTS_TEXT font = M_Font(Arena_Allocator(&arena));
    const DRAW_TEXT_STYLE style = { .spacing = 3 };
    Draw_Text(&font, "AあｱＡ", 10, 10, 5, &style, false);
    M_Row(0, 10, 10, 8, 0x4500, 5, 3);
    M_Row(0, 21, 10, 16, 0x8001, 5, 3);
    M_Row(0, 40, 10, 8, 0x8100, 5, 3);
    M_Row(0, 51, 10, 16, 0x8001, 5, 3);
    for (int32_t x = 18; x < 21; x++) {
        CHECK_EQ_INT(Th01Test_Pixel(0, x, 10), 3);
    }
    Arena_Free(&arena);
}

TEST(background_and_underline_cover_the_measured_extent_only)
{
    ARENA arena;
    M_Setup(&arena);
    const FONTS_TEXT font = M_Font(Arena_Allocator(&arena));
    const DRAW_TEXT_STYLE style = {
        .spacing = 2,
        .clear_background = true,
        .underline = true,
    };
    Draw_Text(&font, "Aあ", 10, 10, 10, &style, false);
    for (int32_t y = 10; y <= 27; y++) {
        for (int32_t x = 10; x < 36; x++) {
            const uint8_t pixel = Th01Test_Pixel(0, x, y);
            if (y == 27) {
                CHECK_EQ_INT(pixel, 7);
            } else if (y >= 12) {
                CHECK_EQ_INT(pixel, 0);
            } else {
                CHECK(pixel == 0 || pixel == 10);
            }
        }
        CHECK_EQ_INT(Th01Test_Pixel(0, 9, y), 3);
        CHECK_EQ_INT(Th01Test_Pixel(0, 36, y), 3);
    }
    CHECK_EQ_INT(Th01Test_Pixel(0, 10, 28), 3);
    Arena_Free(&arena);
}

TEST(underline_without_background_keeps_the_gap_and_uncovered_pixels)
{
    ARENA arena;
    M_Setup(&arena);
    const FONTS_TEXT font = M_Font(Arena_Allocator(&arena));
    const DRAW_TEXT_STYLE style = { .underline = true };
    Draw_Text(&font, "A", 10, 10, 5, &style, false);
    CHECK_EQ_INT(Th01Test_Pixel(0, 10, 26), 3);
    for (int32_t x = 10; x < 18; x++) {
        CHECK_EQ_INT(Th01Test_Pixel(0, x, 27), 7);
    }
    Arena_Free(&arena);
}

TEST(edge_clipping_is_safe_and_right_edge_requires_a_complete_cell)
{
    ARENA arena;
    M_Setup(&arena);
    const FONTS_TEXT font = M_Font(Arena_Allocator(&arena));
    const DRAW_TEXT_STYLE style = {};
    Draw_Text(&font, "A", -7, -1, 10, &style, false);
    CHECK_EQ_INT(Th01Test_Pixel(0, 0, 0), 10);
    Draw_Text(&font, "A", 632, 390, 10, &style, false);
    M_Row(0, 632, 390, 8, 0x4500, 10, 3);
    Draw_Text(&font, "A", 633, 370, 10, &style, false);
    Draw_Text(&font, "あ", 625, 350, 10, &style, false);
    for (int32_t x = 625; x < 640; x++) {
        CHECK_EQ_INT(Th01Test_Pixel(0, x, 350), 3);
        CHECK_EQ_INT(Th01Test_Pixel(0, x, 370), 3);
    }
    const DRAW_TEXT_STYLE background = {
        .clear_background = true,
        .underline = true,
    };
    Draw_Text(&font, "A", INT32_MAX, INT32_MAX, 1, &background, false);
    Draw_Text(&font, "A", INT32_MIN, INT32_MIN, 1, &background, false);
    Arena_Free(&arena);
}

TEST(drawing_preserves_other_page_selectors_palette_and_cache)
{
    ARENA arena;
    M_Setup(&arena);
    Video_AccessPage(1);
    Video_ShowPage(0);
    Th01Test_Fill(4);
    Video_SetDac(0, 3, 7, 10);
    GFX_COLOR palette[16];
    memcpy(palette, g_Video->palette, sizeof(palette));
    const FONTS_TEXT font = M_Font(Arena_Allocator(&arena));
    const TEXT_GLYPH before = *FontAssets_FindGlyph(&font, 'A');
    const size_t used = arena.used;
    const DRAW_TEXT_STYLE style = {};
    Draw_Text(&font, "A", 10, 10, 5, &style, false);
    M_Row(1, 10, 10, 8, 0x4500, 5, 4);
    CHECK_EQ_INT(Th01Test_Pixel(0, 10, 10), 3);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK(memcmp(palette, g_Video->palette, sizeof(palette)) == 0);
    CHECK(
        memcmp(&before, FontAssets_FindGlyph(&font, 'A'), sizeof(before)) == 0);
    CHECK_EQ_INT(arena.used, used);
    Arena_Free(&arena);
}

TEST(empty_text_is_a_noop_with_every_background_effect)
{
    ARENA arena;
    M_Setup(&arena);
    const FONTS_TEXT font = {};
    const DRAW_TEXT_STYLE style = {
        .weight = DRAW_TEXT_BLACK,
        .spacing = 7,
        .clear_background = true,
        .underline = true,
        .reverse = true,
    };
    Draw_Text(&font, "", 10, 10, 10, &style, false);
    for (int32_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], 3);
    }
    Arena_Free(&arena);
}

TEST(rom_cache_is_unique_and_survives_the_rom)
{
    FONT_ROM *const rom = M_TestRom();
    const TEXT_FONT text_font = { rom };
    ARENA arena;
    M_Setup(&arena);
    FONTS_TEXT font;
    CHECK(IS_OK(FontAssets_LoadText(
        &text_font, "AあＡｱ　 A\n", Arena_Allocator(&arena), &font)));
    FontRom_Free(rom);
    CHECK_EQ_INT(font.count, 6);
    const TEXT_GLYPH *const a = FontAssets_FindGlyph(&font, 'A');
    const TEXT_GLYPH *const hiragana = FontAssets_FindGlyph(&font, 0x3042);
    const TEXT_GLYPH *const latin = FontAssets_FindGlyph(&font, 0xff21);
    const TEXT_GLYPH *const katakana = FontAssets_FindGlyph(&font, 0xff71);
    CHECK_EQ_INT(a->width, 8);
    CHECK_EQ_INT(a->rows[1], 0x4500);
    CHECK_EQ_INT(hiragana->width, 16);
    CHECK_EQ_INT(hiragana->rows[0], 0x8001);
    CHECK_EQ_INT(hiragana->rows[1], 0x0550);
    CHECK_EQ_INT(hiragana->rows[15], 0xffff);
    CHECK_EQ_INT(latin->width, 16);
    CHECK_EQ_INT(latin->rows[1], 0x4002);
    CHECK_EQ_INT(katakana->width, 8);
    CHECK_EQ_INT(katakana->rows[15], 0x8100);
    for (int32_t y = 0; y < 16; y++) {
        CHECK_EQ_INT(FontAssets_FindGlyph(&font, ' ')->rows[y], 0);
        CHECK_EQ_INT(FontAssets_FindGlyph(&font, 0x3000)->rows[y], 0);
    }
    const size_t used = arena.used;
    const DRAW_TEXT_STYLE style = { .weight = DRAW_TEXT_BOLD };
    Draw_Text(&font, "AあＡｱ", 10, 10, 10, &style, false);
    CHECK_EQ_INT(arena.used, used);
    bool drawn = false;
    for (int32_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        drawn |= g_Video->pages[0][i] == 10;
    }
    CHECK(drawn);
    Arena_Free(&arena);
}

TEST(code_points_without_a_cell_are_cached_blank)
{
    FONT_ROM *const rom = M_TestRom();
    const TEXT_FONT text_font = { rom };
    ARENA arena;
    Arena_Create(&arena, "blank glyphs", 4096);
    FONTS_TEXT font;
    CHECK(IS_OK(FontAssets_LoadText(
        &text_font, "ⅰɐ亜", Arena_Allocator(&arena), &font)));
    CHECK_EQ_INT(font.count, 3);
    for (int32_t i = 0; i < font.count; i++) {
        CHECK_EQ_INT(font.glyphs[i].width, 16);
        for (int32_t y = 0; y < 16; y++) {
            CHECK_EQ_INT(font.glyphs[i].rows[y], 0);
        }
    }
    FontRom_Free(rom);
    Arena_Free(&arena);
}

TEST(game_text_cache_holds_every_code_point_of_a_translated_string)
{
    FONT_ROM *const rom = M_TestRom();
    const TEXT_FONT text_font = { rom };
    ARENA arena;
    M_Setup(&arena);
    const char *const original = g_Strings[STRING_HUD_HURRY_UP];
    const char translated[] = "Поспешите, пожалуйста, время уходит!";
    g_Strings[STRING_HUD_HURRY_UP] = translated;
    FONTS_TEXT font;
    const RESULT result = FontAssets_LoadGameText(
        &text_font, "0", Arena_Allocator(&arena), &font);
    g_Strings[STRING_HUD_HURRY_UP] = original;
    FontRom_Free(rom);
    CHECK(IS_OK(result));
    CHECK(FontAssets_FindGlyph(&font, '0') != nullptr);
    const size_t size = strlen(translated);
    for (size_t offset = 0; offset < size;) {
        uint32_t code_point;
        const char *const next = translated + offset;
        const size_t length =
            FontAssets_DecodeChar(next, size - offset, &code_point);
        CHECK(length != 0);
        CHECK(FontAssets_FindGlyph(&font, code_point) != nullptr);
        offset += length;
    }
    Arena_Free(&arena);
}

TEST(rom_load_validation_does_not_allocate_from_the_caller)
{
    ARENA arena;
    Arena_Create(&arena, "failed font", 4096);
    FONTS_TEXT font;
    CHECK(!Result_Ignore(
        FontAssets_LoadText(nullptr, "A", Arena_Allocator(&arena), &font)));
    CHECK(font.glyphs == nullptr && font.count == 0);
    CHECK_EQ_INT(arena.used, 0);
    FONT_ROM *const rom = M_TestRom();
    const TEXT_FONT text_font = { rom };
    CHECK(!Result_Ignore(FontAssets_LoadText(
        &text_font, "A\xe3\x81", Arena_Allocator(&arena), &font)));
    CHECK(font.glyphs == nullptr && font.count == 0);
    CHECK_EQ_INT(arena.used, 0);
    CHECK(IS_OK(
        FontAssets_LoadText(&text_font, "", Arena_Allocator(&arena), &font)));
    CHECK(font.glyphs == nullptr && font.count == 0);
    CHECK_EQ_INT(arena.used, 0);
    FontRom_Free(rom);
    Arena_Free(&arena);
}

TEST(fallback_letters_are_half_width)
{
    CHECK_EQ_INT(FontAssets_GetCellWidth(U'é'), 8);
    CHECK_EQ_INT(FontAssets_GetCellWidth(U'ș'), 8);
    CHECK_EQ_INT(FontAssets_GetCellWidth(U'§'), 16);
    CHECK_EQ_INT(FontAssets_GetCellWidth(U'ɐ'), 16);
}

TEST(utf8_scalars_include_two_and_four_byte_code_points)
{
    ARENA arena;
    M_Setup(&arena);
    const TEXT_GLYPH glyphs[] = {
        { .code_point = 0x3b1, .width = 16, .rows = { 0x8001 } },
        { .code_point = 0x1f600, .width = 16, .rows = { 0x4002 } },
        { .code_point = 0x10ffff, .width = 16, .rows = { 0x2004 } },
    };
    FONTS_TEXT font;
    CHECK(IS_OK(
        FontAssets_LoadGlyphs(glyphs, 3, Arena_Allocator(&arena), &font)));
    const DRAW_TEXT_STYLE style = {};
    const char text[] = "\xce\xb1\xf0\x9f\x98\x80\xf4\x8f\xbf\xbf";
    CHECK_EQ_INT(M_Measure(&font, text, 0), 48);
    Draw_Text(&font, text, 10, 10, 10, &style, false);
    M_Row(0, 10, 10, 16, 0x8001, 10, 3);
    M_Row(0, 26, 10, 16, 0x4002, 10, 3);
    M_Row(0, 42, 10, 16, 0x2004, 10, 3);
    Arena_Free(&arena);
}

TEST(built_in_shinonome_inks_every_code_point_that_th01_draws)
{
    size_t full_size;
    size_t half_size;
    uint8_t *const full = TestFonts_Read("shnmk16.bdf", &full_size);
    uint8_t *const half = TestFonts_Read("shnm8x16r.bdf", &half_size);
    FONT_ROM *const rom =
        M_Rom((const char *)full, full_size, (const char *)half, half_size);
    const TEXT_FONT text_font = { rom };
    Mem_Free(full);
    Mem_Free(half);
    ARENA arena;
    Arena_Create(&arena, "drawn glyphs", 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&arena);
    FONTS_TEXT font;
    CHECK(IS_OK(Hud_LoadFont(&text_font, allocator, &font)));
    M_CheckInked(&font);
    CHECK(IS_OK(ItemPool_LoadFont(&text_font, allocator, &font)));
    M_CheckInked(&font);
    CHECK(IS_OK(StageBonus_LoadFont(&text_font, allocator, &font)));
    M_CheckInked(&font);
    CHECK(IS_OK(RouteSelectAssets_LoadFont(&text_font, allocator, &font)));
    M_CheckInked(&font);
    for (size_t i = 0; i < ARRAY_SIZE(m_Drawn); i++) {
        CHECK(IS_OK(
            FontAssets_LoadText(&text_font, m_Drawn[i], allocator, &font)));
        M_CheckInked(&font);
    }
    FontRom_Free(rom);
    Arena_Free(&arena);
}
