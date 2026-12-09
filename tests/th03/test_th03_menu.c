#include "tests/test.h"
#include "th03/input.h"
#include "th03/session.h"

#include "pc98/zun/menu.h"

static bool M_LockConfirm(void)
{
    return g_Session->options.fix_debouncing;
}

// The keys and rules of the title's menus.
static const MENU_STRATEGY m_Strategy = {
    .up = GAME_KEY_UP,
    .down = GAME_KEY_DOWN,
    .left = GAME_KEY_LEFT,
    .right = GAME_KEY_RIGHT,
    .confirm = GAME_KEY_OK | GAME_KEY_SHOT,
    .cancel = GAME_KEY_CANCEL,
    .lock_confirm = M_LockConfirm,
};

static MENU_EVENTS M_Press(const uint16_t keys)
{
    Menu_Update(0);
    return Menu_Update(keys);
}

TEST(gate_admits_held_input_only_when_begun_open)
{
    Menu_SetStrategy(&m_Strategy);
    Settings_Set(&(const SETTINGS) {});
    Session_Init();
    Menu_End();
    Menu_Begin(MENU_PAGE_MAIN, 6, 0, 0, true);
    MENU_EVENTS events = Menu_Update(GAME_KEY_DOWN);
    CHECK(events.redraw);
    CHECK_EQ_INT(events.moved_from, 0);
    CHECK_EQ_INT(g_Menu->selection, 1);
    CHECK(!g_Menu->gates[MENU_PAGE_MAIN].input_allowed);
    CHECK_EQ_INT(Menu_Update(GAME_KEY_DOWN).moved_from, -1);
    CHECK_EQ_INT(g_Menu->selection, 1);
    M_Press(GAME_KEY_UP);
    M_Press(GAME_KEY_UP);
    CHECK_EQ_INT(g_Menu->selection, 5);
    Menu_Begin(MENU_PAGE_OPTIONS, 3, 0, 0, false);
    CHECK_EQ_INT(Menu_Update(GAME_KEY_DOWN).moved_from, -1);
    CHECK_EQ_INT(M_Press(GAME_KEY_DOWN).moved_from, 0);
    CHECK_EQ_INT(g_Menu->page, MENU_PAGE_OPTIONS);
}

TEST(update_reports_choice_cancel_and_both_adjust_keys)
{
    Menu_SetStrategy(&m_Strategy);
    Settings_Set(&(const SETTINGS) {});
    Session_Init();
    Menu_End();
    Menu_Begin(MENU_PAGE_OPTIONS, 3, 1, 0, true);
    MENU_EVENTS events = Menu_Update(GAME_KEY_DOWN | GAME_KEY_OK);
    CHECK_EQ_INT(events.chosen, 2);
    CHECK(!events.cancel);
    CHECK_EQ_INT(M_Press(GAME_KEY_RIGHT).adjust, 1);
    CHECK_EQ_INT(M_Press(GAME_KEY_LEFT).adjust, -1);
    CHECK_EQ_INT(
        M_Press(GAME_KEY_LEFT | GAME_KEY_RIGHT).adjust, MENU_ADJUST_BOTH);
    events = M_Press(GAME_KEY_CANCEL);
    CHECK(events.cancel);
    CHECK_EQ_INT(events.chosen, -1);
    CHECK_EQ_INT(M_Press(GAME_KEY_UP | GAME_KEY_DOWN).moved_from, -1);
}

TEST(skip_rows_and_idle_frame)
{
    Menu_SetStrategy(&m_Strategy);
    Settings_Set(&(const SETTINGS) {});
    Session_Init();
    Menu_End();
    Menu_Begin(MENU_PAGE_MAIN, 6, 0, 1u << 1, true);
    Menu_Update(GAME_KEY_DOWN);
    CHECK_EQ_INT(g_Menu->selection, 2);
    CHECK_EQ_INT(g_Menu->idle_frame, 1);
    Menu_Update(0);
    Menu_Update(0);
    CHECK_EQ_INT(g_Menu->idle_frame, 3);
    Menu_Update(GAME_KEY_UP);
    CHECK_EQ_INT(g_Menu->selection, 0);
    CHECK_EQ_INT(g_Menu->idle_frame, 1);
    Menu_End();
    CHECK_EQ_INT(g_Menu->page, MENU_PAGE_NONE);
    CHECK_EQ_INT(g_Menu->selection, 0);
}

TEST(debouncing_requires_a_fresh_confirmation_and_keeps_directions)
{
    Menu_SetStrategy(&m_Strategy);
    for (size_t fix = 0; fix < 2; fix++) {
        Settings_Set(&(const SETTINGS) { .fix_debouncing = fix != 0 });
        Session_Init();
        Menu_End();
        Menu_Begin(MENU_PAGE_MAIN, 6, 0, 0, true);
        CHECK_EQ_INT(Menu_Update(GAME_KEY_SHOT).chosen, fix != 0 ? -1 : 0);
        CHECK_EQ_INT(Menu_Update(GAME_KEY_SHOT).chosen, -1);
        CHECK_EQ_INT(M_Press(GAME_KEY_SHOT).chosen, 0);
        CHECK_EQ_INT(Menu_Update(GAME_KEY_SHOT).chosen, -1);
    }
    Settings_Set(&(const SETTINGS) { .fix_debouncing = true });
    Session_Init();
    Menu_End();
    Menu_Begin(MENU_PAGE_MAIN, 6, 0, 0, true);
    CHECK_EQ_INT(Menu_Update(GAME_KEY_SHOT | GAME_KEY_DOWN).chosen, -1);
    CHECK_EQ_INT(g_Menu->selection, 1);
}

TEST(a_following_page_keeps_the_confirm_lock)
{
    Menu_SetStrategy(&m_Strategy);
    Settings_Set(&(const SETTINGS) { .fix_debouncing = true });
    Session_Init();
    Menu_End();
    Menu_Begin(MENU_PAGE_MAIN, 6, 4, 0, true);
    CHECK_EQ_INT(M_Press(GAME_KEY_OK).chosen, 4);
    Menu_Begin(MENU_PAGE_OPTIONS, 3, 0, 0, true);
    CHECK_EQ_INT(Menu_Update(GAME_KEY_OK).chosen, 0);
    Menu_End();
    Menu_Begin(MENU_PAGE_SUB, 3, 0, 0, true);
    CHECK_EQ_INT(Menu_Update(GAME_KEY_OK).chosen, -1);
}

TEST(suspend_takes_back_the_frame_and_resume_carries_it_on)
{
    Menu_SetStrategy(&m_Strategy);
    Settings_Set(&(const SETTINGS) {});
    Session_Init();
    Menu_End();
    Menu_Begin(MENU_PAGE_MAIN, 6, 0, 0, false);
    Menu_Update(0);
    Menu_Update(0);
    CHECK_EQ_INT(g_Menu->idle_frame, 2);
    CHECK_EQ_INT(Menu_Update(GAME_KEY_DOWN | GAME_KEY_OK).chosen, 1);
    Menu_Suspend();
    CHECK_EQ_INT(g_Menu->selection, 1);
    CHECK_EQ_INT(g_Menu->idle_frame, 2);
    CHECK(g_Menu->gates[MENU_PAGE_MAIN].input_allowed);
    CHECK_EQ_INT(Menu_Update(GAME_KEY_DOWN).moved_from, -1);
    CHECK_EQ_INT(g_Menu->idle_frame, 2);
    Menu_Resume();
    MENU_EVENTS events = Menu_Update(GAME_KEY_CANCEL);
    CHECK(events.cancel && events.moved_from == -1 && !events.redraw);
    CHECK_EQ_INT(g_Menu->idle_frame, 1);
    CHECK(!g_Menu->gates[MENU_PAGE_MAIN].drawn);
    events = Menu_Update(GAME_KEY_DOWN);
    CHECK(events.redraw && events.moved_from == -1);
    CHECK(!g_Menu->gates[MENU_PAGE_MAIN].input_allowed);
    CHECK_EQ_INT(M_Press(GAME_KEY_DOWN).moved_from, 1);
}
