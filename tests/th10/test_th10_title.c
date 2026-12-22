#include "tests/test.h"
#include "tests/th10/th10_menu_setup.h"
#include "th10/menu.h"

// Names the title menu's entries as the cursor counts them.
#define M_ENTRY_START 0
#define M_ENTRY_PRACTICE 2
#define M_ENTRY_QUIT 7

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };

TEST(the_opening_waits_for_a_button_then_opens_the_menu)
{
    MenuSetup_Start("opening");
    MenuSetup_Run(60);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_OPENING);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(20);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_OPENING);
    MenuSetup_Run(15);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_START);
    MenuSetup_Stop();
}

TEST(the_cursor_skips_the_locked_extra_entry_and_wraps)
{
    MenuSetup_Start("cursor");
    MenuSetup_OpenMenu();
    MenuSetup_Press(m_Down);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_PRACTICE);
    MenuSetup_Press(m_Up);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_START);
    MenuSetup_Press(m_Up);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_QUIT);
    MenuSetup_Press(m_Down);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_START);
    MenuSetup_Stop();
}

TEST(cancel_moves_to_quit_and_quit_ends_the_game)
{
    MenuSetup_Start("quit");
    MenuSetup_OpenMenu();
    MenuSetup_Press(m_Bomb);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_QUIT);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_MAIN);
    MenuSetup_Press(m_Bomb);
    bool running = true;
    for (int32_t i = 0; i < 60 && running; i++) {
        running = MenuSetup_TickRunning(g_MenuNoInput);
    }
    CHECK(!running);
    MenuSetup_Stop();
}
