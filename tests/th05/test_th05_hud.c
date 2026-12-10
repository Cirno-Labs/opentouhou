#include "tests/test.h"
#include "th05/display/text.h"
#include "th05/hud.h"

#include "core/base/arena.h"

static TEXT_FONT m_Font;
static HUD_ASSETS m_Assets;
static ARENA m_Memory;

static void M_Begin(void)
{
    Arena_Create(&m_Memory, "TH05 test", 64 * 1024 * 1024);
    uint8_t *const bytes = Mem_AllocZ(288768);
    READER reader;
    Reader_OpenBuffer(&reader, bytes, 288768, nullptr);
    CHECK(Result_Ignore(FontRom_ReadT98(&reader, &m_Font.rom)));
    Reader_Close(&reader);
    Mem_Free(bytes);
    CHECK(Result_Ignore(
        Hud_Load(&m_Font, Arena_Allocator(&m_Memory), &m_Assets)));
    CHECK_EQ_INT(m_Assets.high_count.count, 5);
    CHECK_EQ_INT(m_Assets.high_count.glyphs[0].selector, 0x2121);
    CHECK_EQ_INT(m_Assets.high_count.glyphs[2].selector, 0x215f);
    Text_InitRam();
    Hud_Begin(&m_Assets);
}

static void M_End(void)
{
    Hud_End();
    Hud_End();
    FontAssets_Free(&m_Font);
    Arena_Free(&m_Memory);
    Text_ShutdownRam();
}

static void M_CheckGaiji(
    const int row, const int column, const uint8_t glyph,
    const uint16_t attribute)
{
    const uint16_t code =
        (uint16_t)(((glyph & 127) << 8) | (0x56 + (glyph >> 7)));
    CHECK_EQ_INT(g_Text->codes[row][column], code);
    CHECK_EQ_INT(g_Text->codes[row][column + 1], code | 0x8000);
    CHECK_EQ_INT(g_Text->attributes[row][column], attribute);
    CHECK_EQ_INT(g_Text->attributes[row][column + 1], attribute);
}

TEST(resources_keep_signed_byte_branches_and_full_width_high_count_text)
{
    M_Begin();
    Hud_DrawLives(6);
    M_CheckGaiji(13, 70, 0xd4, TEXT_WHITE);
    Hud_DrawLives(129);
    M_CheckGaiji(13, 62, 2, TEXT_WHITE);
    M_CheckGaiji(13, 70, 2, TEXT_WHITE);
    Hud_DrawLives(0);
    M_CheckGaiji(13, 62, 2, TEXT_WHITE);
    Hud_DrawLives(100);
    CHECK_EQ_INT(g_Text->codes[13][62], 0x2101);
    CHECK_EQ_INT(g_Text->codes[13][66], 0x5f01);
    M_CheckGaiji(13, 68, 0xa9, TEXT_WHITE);
    M_CheckGaiji(13, 70, 0xa9, TEXT_WHITE);
    Hud_DrawBombs(5);
    M_CheckGaiji(11, 70, 0xd3, TEXT_WHITE);
    Hud_DrawBombs(128);
    CHECK_EQ_INT(g_Text->codes[11][66], 0x5f01);
    M_CheckGaiji(11, 70, 0x20, TEXT_WHITE);
    M_End();
}

TEST(counters_wrap_and_score_strings_stop_on_wrapped_zero_glyphs)
{
    M_Begin();
    Hud_DrawPointItems(255, 65535);
    M_CheckGaiji(16, 62, 2, TEXT_WHITE);
    M_CheckGaiji(16, 66, 0xa2, TEXT_WHITE);
    M_CheckGaiji(16, 70, 0xa5, TEXT_WHITE);
    M_CheckGaiji(15, 62, 0xa6, TEXT_CYAN);
    M_CheckGaiji(15, 70, 0xa5, TEXT_CYAN);
    Hud_DrawGraze(65535);
    M_CheckGaiji(18, 70, 0xa5, TEXT_WHITE);
    uint8_t score[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };
    uint8_t high_score[8] = { 0, 0, 0, 0, 0, 0, 0x60, 9 };
    Text_Clear(TEXT_BLUE);
    Hud_DrawScores(score, high_score);
    M_CheckGaiji(4, 56, 0xa9, TEXT_WHITE);
    CHECK_EQ_INT(g_Text->codes[4][58], 0);
    CHECK_EQ_INT(g_Text->attributes[4][58], TEXT_BLUE);
    M_CheckGaiji(6, 56, 0xa7, TEXT_WHITE);
    M_CheckGaiji(6, 70, 0xa0, TEXT_WHITE);
    M_End();
}

TEST(dream_bar_reports_reaching_its_maximum_once_from_below)
{
    M_Begin();
    CHECK(!Hud_DrawDream(0));
    M_CheckGaiji(20, 56, 0x2f, TEXT_RED);
    M_CheckGaiji(20, 58, 2, TEXT_RED);
    CHECK(!Hud_DrawDream(40));
    M_CheckGaiji(20, 56, 0x2f, TEXT_MAGENTA);
    M_CheckGaiji(20, 60, 0x27, TEXT_MAGENTA);
    CHECK(!Hud_DrawDream(127));
    M_CheckGaiji(20, 70, 0x2e, TEXT_YELLOW);
    CHECK(Hud_DrawDream(128));
    M_CheckGaiji(20, 56, 0x30, TEXT_WHITE);
    M_CheckGaiji(20, 70, 0x37, TEXT_WHITE);
    CHECK(!Hud_DrawDream(128));
    CHECK(!Hud_DrawDream(80));
    M_CheckGaiji(20, 64, 0x2f, TEXT_GREEN);
    HUD_VALUES values = {};
    values.dream = 128;
    CHECK(Hud_Draw(&values));
    CHECK(!Hud_Draw(&values));
    Hud_End();
    Hud_Begin(&m_Assets);
    CHECK(Hud_DrawDream(128));
    M_End();
}

TEST(full_redraw_places_every_label_and_value)
{
    M_Begin();
    HUD_VALUES values = {};
    values.character = CHARACTER_REIMU;
    values.lives = 3;
    values.bombs = 2;
    values.stage_point_items = 7;
    values.extend_point_items = 120;
    values.graze = 33;
    values.rank = 3;
    values.shot_level = 4;
    values.power = 16;
    CHECK(!Hud_Draw(&values));
    M_CheckGaiji(3, 60, 0xd6, TEXT_YELLOW);
    M_CheckGaiji(5, 61, 0xd7, TEXT_YELLOW);
    M_CheckGaiji(11, 57, 0xda, TEXT_YELLOW);
    M_CheckGaiji(13, 57, 0xdc, TEXT_YELLOW);
    M_CheckGaiji(21, 62, 0xde, TEXT_YELLOW);
    M_CheckGaiji(15, 57, 0xed, TEXT_CYAN);
    M_CheckGaiji(15, 59, 0xee, TEXT_CYAN);
    M_CheckGaiji(15, 66, 0xa1, TEXT_CYAN);
    M_CheckGaiji(15, 70, 0xa0, TEXT_CYAN);
    M_CheckGaiji(16, 58, 0xe6, TEXT_YELLOW);
    M_CheckGaiji(16, 70, 0xa7, TEXT_WHITE);
    M_CheckGaiji(19, 63, 0xe7, TEXT_YELLOW);
    M_CheckGaiji(18, 58, 0xe8, TEXT_YELLOW);
    M_CheckGaiji(18, 68, 0xa3, TEXT_WHITE);
    M_CheckGaiji(11, 62, 0xd3, TEXT_WHITE);
    M_CheckGaiji(11, 66, 2, TEXT_WHITE);
    M_CheckGaiji(13, 64, 0xd4, TEXT_WHITE);
    M_CheckGaiji(13, 66, 2, TEXT_WHITE);
    M_CheckGaiji(22, 56, 0x2f, TEXT_MAGENTA);
    M_CheckGaiji(22, 58, 2, TEXT_MAGENTA);
    M_CheckGaiji(23, 57, 0xb5, TEXT_RED);
    M_CheckGaiji(23, 69, 0xac, TEXT_RED);
    M_End();
}

TEST(hp_survives_full_hud_redraw_and_drops_immediately_after_slow_rise)
{
    M_Begin();
    Hud_DrawPower(0, 0);
    M_CheckGaiji(22, 56, 0x2f, TEXT_RED);
    Hud_DrawPower(17, 9);
    M_CheckGaiji(22, 56, 0x2f, TEXT_WHITE);
    M_CheckGaiji(22, 58, 0x20, TEXT_WHITE);
    for (unsigned frame = 0; frame < 64; frame++) {
        Hud_UpdateHp(100, 100);
    }
    M_CheckGaiji(9, 62, 0x2f, TEXT_CYAN);
    HUD_VALUES values = {};
    values.character = CHARACTER_MARISA;
    values.rank = 4;
    Hud_Draw(&values);
    M_CheckGaiji(9, 62, 2, TEXT_WHITE);
    M_CheckGaiji(11, 57, 0xe0, TEXT_YELLOW);
    M_CheckGaiji(23, 59, 0xc1, TEXT_RED);
    Hud_UpdateHp(100, 100);
    M_CheckGaiji(9, 64, 0x20, TEXT_CYAN);
    Hud_UpdateHp(1, 100);
    M_CheckGaiji(9, 56, 0x21, TEXT_RED);
    M_CheckGaiji(9, 58, 2, TEXT_RED);
    Hud_UpdateHp(0, 100);
    M_CheckGaiji(8, 61, 2, TEXT_WHITE);
    M_CheckGaiji(9, 56, 2, TEXT_WHITE);
    Hud_End();
    Hud_Begin(&m_Assets);
    Hud_UpdateHp(1, 0);
    M_CheckGaiji(9, 56, 0x20, TEXT_RED);
    M_CheckGaiji(9, 58, 2, TEXT_RED);
    M_End();
}

TEST(failed_asset_load_leaves_empty_output_for_cleanup)
{
    ARENA memory;
    Arena_Create(&memory, "TH05 test", 64 * 1024 * 1024);
    const TEXT_FONT font = {};
    HUD_ASSETS assets;
    CHECK(!Result_Ignore(Hud_Load(&font, Arena_Allocator(&memory), &assets)));
    CHECK(assets.high_count.glyphs == nullptr);
    CHECK_EQ_INT(assets.high_count.count, 0);
    Hud_End();
    Arena_Free(&memory);
}
