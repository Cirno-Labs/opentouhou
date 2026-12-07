#include "tests/test.h"
#include "th04/high_scores.h"
#include "th04/hud.h"
#include "th04/performance.h"
#include "th04/score.h"
#include "th04/transition.h"

static const uint16_t m_Rewards[] = { 100, 250, 400, 500, 2560 };
static uint8_t m_Stored[8];
static uint8_t m_Rank;
static bool m_FailLoad;
static unsigned m_Loads;
static unsigned m_Draws;
static unsigned m_Popups;
static unsigned m_Raises;
static unsigned m_Phase;

RESULT HighScores_LoadTop(
    const CHARACTER character, const uint8_t rank, uint8_t out[8])
{
    CHECK_EQ_INT(character, CHARACTER_REIMU);
    CHECK_EQ_INT(rank, m_Rank);
    m_Loads++;
    FAIL_IF(m_FailLoad, "Authored score-store failure");
    memcpy(out, m_Stored, 8);
    return OK;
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
    CHECK_EQ_INT(m_Phase, 2);
    m_Phase = 3;
    m_Raises++;
}

static void M_Begin(const uint8_t rank)
{
    memset(m_Stored, 0, sizeof(m_Stored));
    m_Rank = rank;
    m_FailLoad = false;
    m_Loads = 0;
    m_Draws = 0;
    m_Popups = 0;
    m_Raises = 0;
    m_Phase = 0;
    CHECK(Result_Ignore(Score_Begin(CHARACTER_REIMU, rank)));
    CHECK_EQ_INT(m_Loads, 1);
}

static SCORE_EXTEND_RESULT M_Update(void)
{
    m_Phase = 0;
    const SCORE_EXTEND_RESULT result = Score_UpdateAndDraw();
    CHECK(
        result == SCORE_EXTEND_REACHED //
            ? m_Phase == 3
            : m_Phase == 0 || m_Phase == 2);
    return result;
}

static unsigned M_Drain(void)
{
    unsigned extends = 0;
    for (unsigned frame = 0; frame < 10000; frame++) {
        const unsigned before = m_Draws;
        extends += M_Update() == SCORE_EXTEND_REACHED;
        if (m_Draws == before) {
            return extends;
        }
    }
    TEST_FAIL("Score did not drain within the authored fixture limit");
    return extends;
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
    CHECK_EQ_INT(M_Update(), SCORE_EXTEND_NONE);
    CHECK_EQ_INT(m_Draws, 0);
    Score_Add(3200);
    CHECK_EQ_INT(M_Update(), SCORE_EXTEND_NONE);
    CHECK_EQ_INT(M_Units(), 100);
    CHECK_EQ_INT(m_Popups, 1);
    CHECK_EQ_INT(M_Drain(), 0);
    CHECK_EQ_INT(M_Units(), 3200);
    CHECK_EQ_INT(m_Popups, 1);
    Score_Continue();
    CHECK_EQ_INT(g_Score->digits[0], 1);
    CHECK_EQ_INT(M_Units(), 0);
    CHECK_EQ_INT(g_Score->high_score[0], 0);
    CHECK_EQ_INT(g_Score->high_score[4], 3);
    CHECK_EQ_INT(M_Update(), SCORE_EXTEND_NONE);
    Score_Add(3200);
    M_Drain();
    CHECK_EQ_INT(M_Units(), 3200);
    CHECK_EQ_INT(g_Score->high_score[0], 1);
    CHECK_EQ_INT(m_Popups, 2);
    CHECK_EQ_INT(m_Loads, 1);
    Score_End();
}

TEST(all_five_extend_thresholds_are_consumed_after_score_drawing)
{
    M_Begin(1);
    Score_Add(3000001);
    CHECK_EQ_INT(M_Drain(), 5);
    CHECK_EQ_INT(m_Raises, 5);
    CHECK_EQ_INT(M_Units(), 3000001);
    CHECK_EQ_INT(M_Update(), SCORE_EXTEND_NONE);
    CHECK_EQ_INT(m_Raises, 5);
    Score_End();
}

TEST(all_clear_disables_extends_until_continue_resets_score)
{
    M_Begin(1);
    Score_DisableExtends();
    Score_Add(300000);
    CHECK_EQ_INT(M_Drain(), 0);
    CHECK_EQ_INT(m_Raises, 0);
    Score_Continue();
    Score_Add(300000);
    CHECK_EQ_INT(M_Drain(), 1);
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
    m_FailLoad = true;
    CHECK(!Result_Ignore(Score_Begin(CHARACTER_REIMU, 1)));
    CHECK_EQ_INT(m_Loads, 2);
    Score_End();
    Score_End();
    CHECK_EQ_INT(m_Loads, 2);
}
