#include "tests/test.h"
#include "tests/th095/th095_menu_setup.h"
#include "th095/menu.h"
#include "th095/scenes/help.h"

#define M_ENTRY_HELP 4
#define M_PAGE_SCRIPT 0x90
// Numbers the help's phases.
#define M_PHASE_TOPICS 1
#define M_PHASE_LOADED 3
#define M_PHASE_PAGE 4

static const BUTTONS_SAMPLE m_Photo = { .photo = true };
static const BUTTONS_SAMPLE m_Aim = { .aim = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Left = { .left = true };
static const BUTTONS_SAMPLE m_Right = { .right = true };

static void M_OpenHelp(const char *const case_name)
{
    MenuSetup_Start(case_name);
    MenuSetup_Choose(M_ENTRY_HELP);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_HELP);
    CHECK_EQ_INT(g_Menu->phase, M_PHASE_TOPICS);
}

// Moves the cursor down to topic and opens its page.
static void M_OpenPage(const int32_t topic)
{
    while (g_Menu->cursor.selection != topic) {
        MenuSetup_Press(m_Down);
    }
    MenuSetup_PressTo(m_Photo, MENU_SCREEN_HELP);
    CHECK_EQ_INT(g_Menu->phase, M_PHASE_PAGE);
    CHECK_EQ_INT(g_Menu->cursor.selection, topic);
}

TEST(help_opens_its_topics_and_cancel_goes_back)
{
    M_OpenHelp("help");
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
    MenuSetup_PressTo(m_Aim, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_HELP);
    MenuSetup_Stop();
}

TEST(confirm_loads_the_page_in_the_next_calc)
{
    M_OpenHelp("page");
    MenuSetup_Press(m_Down);
    MenuSetup_Tick(m_Photo);
    CHECK_EQ_INT(g_Menu->phase, M_PHASE_LOADED);
    CHECK(Menu_Find(M_PAGE_SCRIPT) == nullptr);
    MenuSetup_Tick(g_MenuNoInput);
    CHECK_EQ_INT(g_Menu->phase, M_PHASE_PAGE);
    CHECK(Menu_Find(M_PAGE_SCRIPT) != nullptr);
    MenuSetup_Stop();
}

TEST(left_and_right_turn_the_pages_between_the_first_and_the_last)
{
    M_OpenHelp("turn");
    M_OpenPage(0);
    MenuSetup_Press(m_Left);
    CHECK_EQ_INT(g_Menu->phase, M_PHASE_PAGE);
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
    MenuSetup_PressTo(m_Right, MENU_SCREEN_HELP);
    CHECK_EQ_INT(g_Menu->phase, M_PHASE_PAGE);
    CHECK_EQ_INT(g_Menu->cursor.selection, 1);
    MenuSetup_PressTo(m_Aim, MENU_SCREEN_HELP);
    M_OpenPage(HELP_PAGE_COUNT - 1);
    MenuSetup_Press(m_Right);
    CHECK_EQ_INT(g_Menu->phase, M_PHASE_PAGE);
    CHECK_EQ_INT(g_Menu->cursor.selection, HELP_PAGE_COUNT - 1);
    MenuSetup_Stop();
}

TEST(confirm_or_cancel_on_a_page_goes_back_to_its_topic)
{
    M_OpenHelp("back");
    M_OpenPage(2);
    MenuSetup_PressTo(m_Photo, MENU_SCREEN_HELP);
    CHECK_EQ_INT(g_Menu->phase, M_PHASE_TOPICS);
    CHECK_EQ_INT(g_Menu->cursor.selection, 2);
    M_OpenPage(2);
    MenuSetup_PressTo(m_Aim, MENU_SCREEN_HELP);
    CHECK_EQ_INT(g_Menu->phase, M_PHASE_TOPICS);
    CHECK_EQ_INT(g_Menu->cursor.selection, 2);
    MenuSetup_Stop();
}
