#include "tests/test.h"
#include "th06/ascii.h"
#include "th06/game_manager.h"
#include "th06/game_time.h"
#include "th06/scenes/bonus.h"
#include "th06/session.h"

#include "core/base/log.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

GAME_MANAGER g_GameManager;

static char m_LastText[64];

void Ascii_SetColor(const uint32_t color)
{
}

void Ascii_AddString(const VEC3 pos, const char *const text)
{
    snprintf(m_LastText, sizeof(m_LastText), "%s", text);
}

void Ascii_AddFormat(const VEC3 pos, const char *const format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(m_LastText, sizeof(m_LastText), format, args);
    va_end(args);
}

static void M_Reset(void)
{
    memset(&g_GameManager, 0, sizeof(g_GameManager));
    Session_Reset();
    Session_SetStage(1);
    Session_SetDifficulty(1);
}

// Begins the bonus and runs its first calc; returns the bonus added.
static int32_t M_Bonus(void)
{
    SESSION session = *g_Session;
    session.score.value = 100;
    Session_Restore(&session);
    CHECK(Result_Log(g_SceneBonus.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_SceneBonus.update(), CHAIN_CONTINUE);
    return (int32_t)g_Session->score.value - 100;
}

TEST(the_bonus_is_added_once_on_the_first_calc_that_is_not_frozen)
{
    M_Reset();
    SESSION session = *g_Session;
    session.player.point_items = 1;
    session.score.value = 100;
    Session_Restore(&session);
    CHECK(Result_Log(g_SceneBonus.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    GameTime_Freeze(true);
    g_SceneBonus.update();
    CHECK_EQ_INT(g_Session->score.value, 100);
    GameTime_Freeze(false);
    g_SceneBonus.update();
    CHECK_EQ_INT(g_Session->score.value, 1100);
    g_SceneBonus.update();
    CHECK_EQ_INT(g_Session->score.value, 1100);
}

TEST(the_bonus_scales_by_difficulty)
{
    M_Reset();
    SESSION session = *g_Session;
    session.player.graze = 3;
    Session_Restore(&session);
    Session_SetPower(1);
    session = *g_Session;
    session.player.point_items = 7;
    session.run.start_lives = 2;
    Session_Restore(&session);
    const int32_t base = (1000 + 30 + 100) * 7;
    Session_SetDifficulty(0);
    CHECK_EQ_INT(M_Bonus(), 3950);
    Session_SetDifficulty(1);
    CHECK_EQ_INT(M_Bonus(), base);
    Session_SetDifficulty(2);
    CHECK_EQ_INT(M_Bonus(), 9490);
    Session_SetDifficulty(3);
    CHECK_EQ_INT(M_Bonus(), 11860);
    Session_SetDifficulty(4);
    CHECK_EQ_INT(M_Bonus(), 15820);
}

TEST(the_bonus_counts_lives_and_bombs_from_stage_6)
{
    M_Reset();
    Session_SetStage(6);
    SESSION session = *g_Session;
    session.player.graze = 3;
    session.player.point_items = 2;
    Session_Restore(&session);
    Session_SetLives(2);
    Session_SetBombs(1);
    CHECK_EQ_INT(M_Bonus(), (6000 + 30) * 2 + 6000000 + 1000000);
}

TEST(the_starting_lives_cut_the_bonus_everywhere)
{
    M_Reset();
    SESSION session = *g_Session;
    session.player.graze = 3;
    Session_Restore(&session);
    Session_SetPower(1);
    session = *g_Session;
    session.player.point_items = 7;
    Session_Restore(&session);
    Session_SetDifficulty(2);
    session = *g_Session;
    session.run.start_lives = 3;
    Session_Restore(&session);
    CHECK_EQ_INT(M_Bonus(), 4740);
    session = *g_Session;
    session.run.start_lives = 4;
    Session_Restore(&session);
    CHECK_EQ_INT(M_Bonus(), 1890);
    Session_SetPractice(true);
    CHECK_EQ_INT(M_Bonus(), 1890);
    Session_SetPractice(false);
    Session_SetDifficulty(4);
    CHECK_EQ_INT(M_Bonus(), 3160);
}

TEST(the_push_calc_shows_the_last_total_only_in_the_next_stage)
{
    M_Reset();
    SESSION session = *g_Session;
    session.player.point_items = 1;
    Session_Restore(&session);
    M_Bonus();
    CHECK(Result_Log(g_SceneBonus.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    g_SceneBonus.draw();
    CHECK_EQ_STR(m_LastText, "Total     =        0");
    M_Bonus();
    g_GameManager.mode.next_stage = true;
    CHECK(Result_Log(g_SceneBonus.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    g_SceneBonus.draw();
    CHECK_EQ_STR(m_LastText, "Total     =     1000");
}
