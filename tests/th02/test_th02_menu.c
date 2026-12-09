#include "tests/test.h"
#include "th02/input.h"

#include "pc98/zun/menu.h"

// The keys and rules of the title's menus.
static const MENU_STRATEGY m_Strategy = {
    .up = GAME_KEY_UP,
    .down = GAME_KEY_DOWN,
    .left = GAME_KEY_LEFT,
    .right = GAME_KEY_RIGHT,
    .confirm = GAME_KEY_OK | GAME_KEY_SHOT,
    .cancel = GAME_KEY_CANCEL,
    .keep_idle = MENU_PAGE_OPTIONS,
};

static MENU_EVENTS M_Press(const uint16_t keys)
{
    Menu_Update(0);
    return Menu_Update(keys);
}

TEST(first_update_closes_the_gate_and_skip_jumps_rows)
{
    Menu_SetStrategy(&m_Strategy);
    Menu_End();
    Menu_Begin(MENU_PAGE_MAIN, 6, 0, 1u << 1, false);
    MENU_EVENTS events = Menu_Update(GAME_KEY_DOWN);
    CHECK(events.redraw && events.moved_from == -1);
    CHECK(!g_Menu->gates[MENU_PAGE_MAIN].input_allowed);
    CHECK_EQ_INT(M_Press(GAME_KEY_DOWN).moved_from, 0);
    CHECK_EQ_INT(g_Menu->selection, 2);
    M_Press(GAME_KEY_UP);
    CHECK_EQ_INT(g_Menu->selection, 0);
    M_Press(GAME_KEY_UP);
    CHECK_EQ_INT(g_Menu->selection, 5);
    CHECK_EQ_INT(g_Menu->idle_frame, 1);
}

TEST(up_and_down_together_report_the_turn)
{
    Menu_SetStrategy(&m_Strategy);
    Menu_End();
    Menu_Begin(MENU_PAGE_MAIN, 6, 2, 1u << 1, false);
    Menu_Update(0);
    const MENU_EVENTS events = M_Press(GAME_KEY_UP | GAME_KEY_DOWN);
    CHECK_EQ_INT(events.turned_at, 0);
    CHECK_EQ_INT(events.moved_from, -1);
    CHECK_EQ_INT(g_Menu->selection, 2);
    CHECK_EQ_INT(M_Press(GAME_KEY_DOWN).turned_at, -1);
}

TEST(options_keep_the_idle_frame)
{
    Menu_SetStrategy(&m_Strategy);
    Menu_End();
    Menu_Begin(MENU_PAGE_MAIN, 6, 0, 0, false);
    M_Press(0);
    M_Press(0);
    CHECK_EQ_INT(g_Menu->idle_frame, 4);
    Menu_Begin(MENU_PAGE_OPTIONS, 7, 0, 0, false);
    CHECK(Menu_Update(0).redraw);
    CHECK_EQ_INT(g_Menu->idle_frame, 5);
    MENU_EVENTS events = M_Press(GAME_KEY_RIGHT | GAME_KEY_LEFT);
    CHECK_EQ_INT(events.adjust, MENU_ADJUST_BOTH);
    CHECK_EQ_INT(g_Menu->idle_frame, 7);
    CHECK(!g_Menu->gates[MENU_PAGE_OPTIONS].input_allowed);
    CHECK(M_Press(GAME_KEY_CANCEL).cancel);
}

TEST(suspend_takes_back_the_frame_and_resume_carries_it_on)
{
    Menu_SetStrategy(&m_Strategy);
    Menu_End();
    Menu_Begin(MENU_PAGE_MAIN, 6, 0, 0, false);
    Menu_Update(0);
    Menu_Update(0);
    CHECK_EQ_INT(Menu_Update(GAME_KEY_SHOT).chosen, 0);
    Menu_Suspend();
    CHECK_EQ_INT(g_Menu->idle_frame, 2);
    CHECK(g_Menu->gates[MENU_PAGE_MAIN].input_allowed);
    CHECK(g_Menu->gates[MENU_PAGE_MAIN].drawn);
    CHECK_EQ_INT(Menu_Update(GAME_KEY_DOWN).moved_from, -1);
    CHECK_EQ_INT(g_Menu->idle_frame, 2);
    Menu_Resume();
    CHECK(!Menu_Update(0).redraw);
    CHECK_EQ_INT(g_Menu->idle_frame, 3);
    CHECK(!g_Menu->gates[MENU_PAGE_MAIN].drawn);
    CHECK(g_Menu->gates[MENU_PAGE_MAIN].input_allowed);
    CHECK(Menu_Update(GAME_KEY_DOWN).redraw);
    CHECK(!g_Menu->gates[MENU_PAGE_MAIN].input_allowed);
    CHECK_EQ_INT(g_Menu->idle_frame, 1);
    Menu_End();
    CHECK_EQ_INT(g_Menu->page, MENU_PAGE_NONE);
    CHECK_EQ_INT(g_Menu->idle_frame, 0);
}
