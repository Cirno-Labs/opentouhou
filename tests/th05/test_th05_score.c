#include "tests/test.h"
#include "th05/high_scores.h"
#include "th05/hud.h"
#include "th05/performance.h"
#include "th05/score.h"
#include "th05/transition.h"

static const uint16_t m_Rewards[] = { 25, 50, 100, 200, 500 };
static uint8_t m_Stored[8];
static uint8_t m_Best[8];
static uint8_t m_Rank;
static unsigned m_Loads;
static unsigned m_Draws;
static unsigned m_Popups;
static unsigned m_Raises;
static unsigned m_Phase;

void HighScores_LoadTop(
    const CHARACTER character, const uint8_t rank, uint8_t out[8])
{
    CHECK_EQ_INT(character, CHARACTER_REIMU);
    CHECK_EQ_INT(rank, m_Rank);
    m_Loads++;
    memcpy(out, m_Stored, 8);
}

void Hud_DrawScores(const uint8_t score[8], const uint8_t high_score[8])
{
    CHECK(m_Phase <= 1);
    CHECK_EQ_INT(memcmp(score, g_Score->digits, 8), 0);
    CHECK_EQ_INT(memcmp(high_score, g_Score->high_score, 8), 0);
    m_Phase = 2;
    m_Draws++;
}

void Transition_ShowPopup(const TRANSITION_POPUP popup)
{
    CHECK_EQ_INT(popup, TRANSITION_POPUP_HISCORE);
    CHECK_EQ_INT(m_Phase, 0);
    m_Phase = 1;
    m_Popups++;
}

void Performance_Raise(const int8_t amount)
{
    CHECK_EQ_INT(amount, 4);
    m_Raises++;
}

static void M_Begin(const uint8_t rank)
{
    memset(m_Stored, 0, sizeof(m_Stored));
    memset(m_Best, 0, sizeof(m_Best));
    m_Rank = rank;
    m_Loads = 0;
    m_Draws = 0;
    m_Popups = 0;
    m_Raises = 0;
    m_Phase = 0;
    CHECK(Result_Ignore(Score_Begin(CHARACTER_REIMU, rank, m_Best)));
    CHECK_EQ_INT(m_Loads, 1);
}

static void M_Update(void)
{
    m_Phase = 0;
    Score_UpdateAndDraw();
    CHECK(m_Phase == 0 || m_Phase == 2);
}

static void M_Drain(void)
{
    for (unsigned frame = 0; frame < 10000; frame++) {
        const unsigned before = m_Draws;
        M_Update();
        if (m_Draws == before) {
            return;
        }
    }
    TEST_FAIL("Score did not drain within the authored fixture limit");
}

static uint32_t M_Units(void)
{
    uint32_t value = 0;
    for (size_t i = 8; --i != 0;) {
        value = value * 10 + g_Score->digits[i];
    }
    return value;
}

TEST(pending_points_drain_and_continue_preserves_the_high_score)
{
    M_Begin(1);
    M_Update();
    CHECK_EQ_INT(m_Draws, 0);
    Score_Add(3200);
    M_Update();
    CHECK_EQ_INT(M_Units(), 100);
    CHECK_EQ_INT(m_Popups, 1);
    M_Drain();
    CHECK_EQ_INT(M_Units(), 3200);
    CHECK_EQ_INT(m_Popups, 1);
    Score_Continue();
    CHECK_EQ_INT(g_Score->digits[0], 1);
    CHECK_EQ_INT(M_Units(), 0);
    CHECK_EQ_INT(g_Score->high_score[0], 0);
    CHECK_EQ_INT(g_Score->high_score[4], 3);
    M_Update();
    Score_Add(3200);
    M_Drain();
    CHECK_EQ_INT(M_Units(), 3200);
    CHECK_EQ_INT(g_Score->high_score[0], 1);
    CHECK_EQ_INT(m_Popups, 2);
    CHECK_EQ_INT(m_Loads, 1);
    Score_End();
}

TEST(continues_raise_the_session_best_only_when_the_score_beats_it)
{
    M_Begin(1);
    memcpy(m_Best, (const uint8_t[8]) { 9, 5, 0, 0, 2, 0, 0, 0 }, 8);
    Score_End();
    CHECK(Result_Ignore(Score_Begin(CHARACTER_REIMU, 1, m_Best)));
    Score_Add(1999);
    M_Drain();
    Score_Continue();
    CHECK_EQ_INT(g_Score->best[4], 2);
    CHECK_EQ_INT(g_Score->best[1], 5);
    CHECK_EQ_INT(g_Score->best[0], 9);
    CHECK_EQ_INT(M_Units(), 0);
    Score_Add(2001);
    M_Drain();
    Score_Continue();
    CHECK_EQ_INT(g_Score->best[1], 5);
    Score_Add(2010);
    M_Drain();
    Score_Continue();
    CHECK_EQ_INT(g_Score->digits[0], 3);
    CHECK_EQ_INT(g_Score->best[4], 2);
    CHECK_EQ_INT(g_Score->best[2], 1);
    CHECK_EQ_INT(g_Score->best[1], 0);
    CHECK_EQ_INT(g_Score->best[0], 9);
    Score_Add(2010);
    M_Drain();
    Score_Reset();
    CHECK_EQ_INT(g_Score->best[2], 1);
    CHECK_EQ_INT(g_Score->best[1], 0);
    CHECK_EQ_INT(g_Score->digits[0], 3);
    CHECK_EQ_INT(M_Units(), 0);
    Score_End();
}

TEST(every_hundred_extend_point_items_earn_one_extend)
{
    M_Begin(1);
    CHECK_EQ_INT(Score_CheckExtend(99), SCORE_EXTEND_NONE);
    CHECK_EQ_INT(Score_CheckExtend(100), SCORE_EXTEND_REACHED);
    CHECK_EQ_INT(Score_CheckExtend(100), SCORE_EXTEND_NONE);
    CHECK_EQ_INT(Score_CheckExtend(199), SCORE_EXTEND_NONE);
    CHECK_EQ_INT(Score_CheckExtend(450), SCORE_EXTEND_REACHED);
    CHECK_EQ_INT(Score_CheckExtend(450), SCORE_EXTEND_REACHED);
    CHECK_EQ_INT(Score_CheckExtend(450), SCORE_EXTEND_REACHED);
    CHECK_EQ_INT(Score_CheckExtend(450), SCORE_EXTEND_NONE);
    CHECK_EQ_INT(m_Raises, 4);
    Score_Add(10000000);
    M_Drain();
    CHECK_EQ_INT(Score_CheckExtend(450), SCORE_EXTEND_NONE);
    Score_End();
}

TEST(all_clear_moves_the_next_extend_to_1100_items_across_continues)
{
    M_Begin(1);
    Score_DisableExtends();
    CHECK_EQ_INT(Score_CheckExtend(1099), SCORE_EXTEND_NONE);
    Score_Continue();
    CHECK_EQ_INT(Score_CheckExtend(1099), SCORE_EXTEND_NONE);
    CHECK_EQ_INT(Score_CheckExtend(1100), SCORE_EXTEND_REACHED);
    CHECK_EQ_INT(m_Raises, 1);
    Score_End();
}

TEST(graze_rewards_follow_rank_and_pending_additions_wrap_as_dwords)
{
    for (uint8_t rank = 0; rank < ARRAY_SIZE(m_Rewards); rank++) {
        M_Begin(rank);
        Score_Add(UINT32_MAX);
        Score_Add(1);
        M_Update();
        CHECK_EQ_INT(m_Draws, 0);
        Score_AddGraze();
        M_Drain();
        CHECK_EQ_INT(M_Units(), m_Rewards[rank]);
        Score_End();
    }
}

TEST(process_replacement_discards_pending_delta_and_failed_begin_can_end)
{
    M_Begin(1);
    Score_Add(1234567);
    Score_End();
    CHECK_EQ_INT(m_Draws, 0);
    M_Begin(1);
    CHECK_EQ_INT(M_Units(), 0);
    M_Update();
    CHECK_EQ_INT(m_Draws, 0);
    Score_End();
    Score_End();
    CHECK_EQ_INT(m_Loads, 1);
}
