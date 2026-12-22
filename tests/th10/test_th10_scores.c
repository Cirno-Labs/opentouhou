#include "tests/test.h"
#include "tests/th10/th10_menu_setup.h"
#include "th10/menu.h"
#include "th10/saves.h"

#define M_ENTRY_PLAYER_DATA 4

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Left = { .left = true };
static const BUTTONS_SAMPLE m_Right = { .right = true };

static void M_OpenScores(const char *const case_name)
{
    MenuSetup_Start(case_name);
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_PLAYER_DATA);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_SPELL_RECORD);
}

TEST(left_and_right_pick_each_shot_and_wrap)
{
    M_OpenScores("shots");
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
    MenuSetup_Press(m_Left);
    CHECK_EQ_INT(g_Menu->cursor.selection, SCORE_SHOT_COUNT - 1);
    MenuSetup_Press(m_Right);
    MenuSetup_Press(m_Right);
    CHECK_EQ_INT(g_Menu->cursor.selection, 1);
    MenuSetup_Stop();
}

TEST(the_difficulty_and_page_keep_the_shot_and_cancel_returns_to_the_title)
{
    M_OpenScores("leave");
    MenuSetup_Press(m_Right);
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_SPELL_RECORD);
    CHECK_EQ_INT(g_Menu->cursor.selection, 1);
    MenuSetup_PressTo(m_Bomb, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_PLAYER_DATA);
    MenuSetup_Stop();
}
