#include "tests/test.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/score.h"

#include "core/base/arena.h"

static TEXT_GLYPH m_Gaiji[256];

// Starts a story with two lives and three credits, or a two-player
// battle, and its scores.
static void M_Begin(ARENA *const arena, const SESSION_MODE mode)
{
    Arena_Create(arena, "score display", 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    Text_InitRam();
    Text_Clear(TEXT_BLUE);
    for (size_t i = 0; i < 256; i++) {
        m_Gaiji[i].advance = 16;
        for (size_t y = 0; y < 16; y++) {
            m_Gaiji[i].rows[y] = (uint16_t)(0x8000 | i << 4 | y);
        }
    }
    const SETTINGS settings = {};
    Settings_Set(&settings);
    Session_Init();
    if (mode == SESSION_STORY) {
        Session_BeginStory();
        Session_SelectCharacter(0, 1);
        CHECK(Result_Ignore(Session_ChooseOpponents()));
    } else {
        CHECK(Result_Ignore(Session_BeginVersus(1)));
    }
    Score_Begin();
}

static void M_Glyph(
    const uint8_t column, const uint8_t row, const uint8_t index)
{
    for (size_t y = 0; y < 16; y++) {
        CHECK_EQ_INT(
            g_Text->cells[row][column].rows[y], m_Gaiji[index].rows[y] >> 8);
        CHECK_EQ_INT(
            g_Text->cells[row][column + 1].rows[y],
            m_Gaiji[index].rows[y] & 255);
    }
}

TEST(
    score_add_carries_through_seven_decimal_digits_into_the_unclamped_high_byte)
{
    ARENA arena;
    M_Begin(&arena, SESSION_STORY);
    Session_StoreScore(0, (const uint8_t[8]) { 9, 9, 9, 9, 9, 9, 9, 9 });
    Score_Begin();
    Score_Add(0, 1);
    Score_Add(1, 65535);
    CHECK_EQ_INT(Score_GetValue(0), 100000000);
    CHECK_EQ_INT(Score_GetValue(1), 65535);
    CHECK_EQ_INT(Score_GetValue(0), 100000000);
    CHECK_EQ_INT(g_Session->scores[0][0], 9);
    Score_Commit(0);
    for (size_t i = 0; i < 7; i++) {
        CHECK_EQ_INT(g_Session->scores[0][i], 0);
    }
    CHECK_EQ_INT(g_Session->scores[0][7], 10);
    Score_Commit(1);
    const uint8_t expected[8] = { 5, 3, 5, 5, 6, 0, 0, 0 };
    CHECK(memcmp(g_Session->scores[1], expected, 8) == 0);
    for (size_t i = 0; i < 8; i++) {
        CHECK_EQ_INT(g_Session->scores[0][i], 0);
    }
    Arena_Free(&arena);
}

TEST(main_imports_only_the_story_players_score_and_clears_versus_scores)
{
    ARENA arena;
    M_Begin(&arena, SESSION_STORY);
    Session_StoreScore(0, (const uint8_t[8]) { 0, 0, 7 });
    Score_Begin();
    Score_Commit(0);
    CHECK_EQ_INT(g_Session->scores[0][2], 7);
    Score_Commit(1);
    CHECK_EQ_INT(g_Session->scores[1][4], 0);
    CHECK(Result_Ignore(Session_BeginVersus(1)));
    Session_StoreScore(0, (const uint8_t[8]) { 0, 0, 0, 5 });
    Score_Begin();
    Score_Commit(0);
    CHECK_EQ_INT(g_Session->scores[0][3], 0);
    Arena_Free(&arena);
}

TEST(combos_settle_after_eighty_draws_and_keep_the_final_numeric_points)
{
    ARENA arena;
    M_Begin(&arena, SESSION_TWO_PLAYER);
    CHECK_EQ_INT(Score_AddCombo(0, 1, 999), 0);
    CHECK_EQ_INT(Score_AddCombo(0, 7, 1234), 1234);
    CHECK_EQ_INT(Score_AddCombo(1, 42, 2345), 2345);
    Score_DrawCombos(m_Gaiji, 0);
    M_Glyph(4, 2, 0xcf);
    M_Glyph(6, 2, 0xa7);
    M_Glyph(8, 2, 12);
    M_Glyph(10, 2, 13);
    M_Glyph(4, 3, 10);
    M_Glyph(6, 3, 11);
    M_Glyph(8, 3, 14);
    M_Glyph(10, 3, 15);
    M_Glyph(44, 2, 0xa4);
    M_Glyph(46, 2, 0xa2);
    Text_FillAttributes(4, 2, 11, 3, TEXT_CYAN);
    for (uint16_t draw = 1; draw < 79; draw++) {
        Score_DrawCombos(m_Gaiji, draw);
    }
    Score_Commit(0);
    CHECK_EQ_INT(g_Session->scores[0][0], 0);
    Video_Clear();
    Score_DrawCombos(m_Gaiji, 80);
    Score_Commit(0);
    const uint8_t expected[8] = { 4, 3, 2, 1, 0, 0, 0, 0 };
    CHECK(memcmp(g_Session->scores[0], expected, 8) == 0);
    for (size_t row = 2; row <= 3; row++) {
        for (size_t column = 4; column < 12; column++) {
            CHECK_EQ_INT(g_Text->cells[row][column].attribute, TEXT_CYAN);
            for (size_t y = 0; y < 16; y++) {
                CHECK_EQ_INT(g_Text->cells[row][column].rows[y], 0);
            }
        }
    }
    CHECK_EQ_INT(g_Video->pages[0][25 * 640 + 77], 8);
    Score_Commit(1);
    const uint8_t other[8] = { 5, 4, 3, 2, 0, 0, 0, 0 };
    CHECK(memcmp(g_Session->scores[1], other, 8) == 0);
    Video_Clear();
    Score_DrawCombos(m_Gaiji, 81);
    CHECK_EQ_INT(g_Video->pages[0][25 * 640 + 77], 0);
    Arena_Free(&arena);
}

TEST(saturated_bonus_keeps_its_existing_deadline)
{
    ARENA arena;
    M_Begin(&arena, SESSION_TWO_PLAYER);
    CHECK_EQ_INT(Score_AddCombo(0, 3, 60000), 60000);
    for (uint16_t i = 0; i < 79; i++) {
        Score_DrawCombos(m_Gaiji, i);
    }
    CHECK_EQ_INT(Score_AddCombo(0, 255, 10000), 65535);
    Score_DrawCombos(m_Gaiji, 79);
    Score_Commit(0);
    const uint8_t expected[8] = { 5, 3, 5, 5, 6, 0, 0, 0 };
    CHECK(memcmp(g_Session->scores[0], expected, 8) == 0);
    CHECK_EQ_INT(Score_AddCombo(0, 1, 100), 0);
    Arena_Free(&arena);
}

TEST(larger_hit_counts_restart_the_timeout_and_cap_the_label_at_ninety_nine)
{
    ARENA arena;
    M_Begin(&arena, SESSION_TWO_PLAYER);
    Score_AddCombo(0, 3, 100);
    for (uint16_t i = 0; i < 40; i++) {
        Score_DrawCombos(m_Gaiji, i);
    }
    Score_AddCombo(0, 120, 100);
    Score_DrawCombos(m_Gaiji, 40);
    M_Glyph(4, 2, 0xa9);
    M_Glyph(6, 2, 0xa9);
    for (uint16_t i = 0; i < 78; i++) {
        Score_DrawCombos(m_Gaiji, i);
    }
    Score_Commit(0);
    CHECK_EQ_INT(g_Session->scores[0][2], 0);
    Score_DrawCombos(m_Gaiji, 119);
    Score_Commit(0);
    CHECK_EQ_INT(g_Session->scores[0][2], 2);
    Arena_Free(&arena);
}

TEST(extends_award_one_per_draw_and_stop_after_two)
{
    ARENA arena;
    M_Begin(&arena, SESSION_STORY);
    for (size_t i = 0; i < 31; i++) {
        Score_Add(0, 65535);
    }
    CHECK_EQ_INT(g_Session->lives, 2);
    CHECK(Score_Draw(m_Gaiji));
    CHECK_EQ_INT(g_Session->lives, 3);
    M_Glyph(36, 2, 2);
    M_Glyph(32, 2, 2);
    CHECK(Score_Draw(m_Gaiji));
    CHECK_EQ_INT(g_Session->lives, 4);
    CHECK(!Score_Draw(m_Gaiji));
    CHECK_EQ_INT(g_Session->lives, 4);
    Arena_Free(&arena);
}

TEST(combo_settlement_reaches_the_extend_check_on_the_next_draw)
{
    ARENA arena;
    M_Begin(&arena, SESSION_STORY);
    const uint8_t start[8] = { 0, 9, 9, 9, 9, 9, 0, 0 };
    Session_StoreScore(0, start);
    Score_Begin();
    Score_AddCombo(0, 3, 20);
    for (uint16_t i = 0; i < 80; i++) {
        CHECK(!Score_Draw(m_Gaiji));
        Score_DrawCombos(m_Gaiji, i);
    }
    CHECK_EQ_INT(g_Session->lives, 2);
    CHECK(Score_Draw(m_Gaiji));
    CHECK_EQ_INT(g_Session->lives, 3);
    Arena_Free(&arena);
}

TEST(score_digits_and_implicit_zero_use_the_compiled_masks)
{
    ARENA arena;
    M_Begin(&arena, SESSION_TWO_PLAYER);
    Score_Add(1, 1);
    CHECK(!Score_Draw(m_Gaiji));
    CHECK_EQ_INT(g_Video->pages[0][9 * 640 + 603], 15);
    CHECK_EQ_INT(g_Video->pages[0][9 * 640 + 610], 15);
    CHECK_EQ_INT(g_Video->pages[0][9 * 640 + 224], 0);
    CHECK_EQ_INT(g_Video->pages[0][9 * 640 + 288 + 2], 15);
    Arena_Free(&arena);
}

TEST(stage_import_keeps_reached_extend_thresholds_from_awarding_twice)
{
    ARENA arena;
    M_Begin(&arena, SESSION_STORY);
    Session_StoreScore(0, (const uint8_t[8]) { 0, 0, 0, 0, 0, 0, 1 });
    Score_Begin();
    CHECK(!Score_Draw(m_Gaiji));
    for (size_t i = 0; i < 16; i++) {
        Score_Add(0, 65535);
    }
    CHECK(Score_Draw(m_Gaiji));
    CHECK_EQ_INT(g_Session->lives, 3);
    CHECK(!Score_Draw(m_Gaiji));
    Session_StoreScore(0, (const uint8_t[8]) { 0, 0, 0, 0, 0, 0, 2 });
    Score_Begin();
    for (size_t i = 0; i < 16; i++) {
        Score_Add(0, 65535);
    }
    CHECK(!Score_Draw(m_Gaiji));
    Session_StoreScore(0, (const uint8_t[8]) { 0, 0, 0, 0, 0, 0, 0, 1 });
    Score_Begin();
    for (size_t i = 0; i < 16; i++) {
        Score_Add(0, 65535);
    }
    CHECK(!Score_Draw(m_Gaiji));
    CHECK_EQ_INT(g_Session->lives, 3);
    Arena_Free(&arena);
}
