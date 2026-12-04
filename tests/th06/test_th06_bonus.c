#include "tests/test.h"
#include "th06/ascii.h"
#include "th06/game_manager.h"
#include "th06/scenes/bonus.h"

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
    g_GameManager.run.stage = 1;
    g_GameManager.run.difficulty = 1;
}

// Begins the bonus and runs its first calc; returns the bonus added.
static int32_t M_Bonus(void)
{
    g_GameManager.score.value = 100;
    CHECK(Result_Log(g_SceneBonus.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_SceneBonus.update(), CHAIN_CONTINUE);
    return (int32_t)g_GameManager.score.value - 100;
}

TEST(the_bonus_is_added_once_on_the_first_calc_that_is_not_frozen)
{
    M_Reset();
    g_GameManager.player.point_items = 1;
    g_GameManager.score.value = 100;
    CHECK(Result_Log(g_SceneBonus.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    g_GameManager.mode.frozen = true;
    g_SceneBonus.update();
    CHECK_EQ_INT(g_GameManager.score.value, 100);
    g_GameManager.mode.frozen = false;
    g_SceneBonus.update();
    CHECK_EQ_INT(g_GameManager.score.value, 1100);
    g_SceneBonus.update();
    CHECK_EQ_INT(g_GameManager.score.value, 1100);
}

TEST(the_bonus_scales_by_difficulty)
{
    M_Reset();
    g_GameManager.player.graze = 3;
    g_GameManager.player.power = 1;
    g_GameManager.player.point_items = 7;
    g_GameManager.run.start_lives = 2;
    const int32_t base = (1000 + 30 + 100) * 7;
    g_GameManager.run.difficulty = 0;
    CHECK_EQ_INT(M_Bonus(), 3950);
    g_GameManager.run.difficulty = 1;
    CHECK_EQ_INT(M_Bonus(), base);
    g_GameManager.run.difficulty = 2;
    CHECK_EQ_INT(M_Bonus(), 9490);
    g_GameManager.run.difficulty = 3;
    CHECK_EQ_INT(M_Bonus(), 11860);
    g_GameManager.run.difficulty = 4;
    CHECK_EQ_INT(M_Bonus(), 15820);
}

TEST(the_bonus_counts_lives_and_bombs_from_stage_6)
{
    M_Reset();
    g_GameManager.run.stage = 6;
    g_GameManager.player.graze = 3;
    g_GameManager.player.point_items = 2;
    g_GameManager.player.lives = 2;
    g_GameManager.player.bombs = 1;
    CHECK_EQ_INT(M_Bonus(), (6000 + 30) * 2 + 6000000 + 1000000);
}

TEST(the_starting_lives_cut_the_bonus_everywhere)
{
    M_Reset();
    g_GameManager.player.graze = 3;
    g_GameManager.player.power = 1;
    g_GameManager.player.point_items = 7;
    g_GameManager.run.difficulty = 2;
    g_GameManager.run.start_lives = 3;
    CHECK_EQ_INT(M_Bonus(), 4740);
    g_GameManager.run.start_lives = 4;
    CHECK_EQ_INT(M_Bonus(), 1890);
    g_GameManager.mode.in_practice = true;
    CHECK_EQ_INT(M_Bonus(), 1890);
    g_GameManager.mode.in_practice = false;
    g_GameManager.run.difficulty = 4;
    CHECK_EQ_INT(M_Bonus(), 3160);
}

TEST(the_push_calc_shows_the_last_total_only_in_the_next_stage)
{
    M_Reset();
    g_GameManager.player.point_items = 1;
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
