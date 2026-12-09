#include "tests/test.h"

#include "pc98/zun/menu.h"

enum {
    M_UP = 1,
    M_DOWN = 2,
    M_LEFT = 4,
    M_RIGHT = 8,
    M_CONFIRM = 16,
    M_CANCEL = 32,
};

static const MENU_STRATEGY m_Held = {
    .up = M_UP,
    .down = M_DOWN,
    .left = M_LEFT,
    .right = M_RIGHT,
    .confirm = M_CONFIRM,
    .cancel = M_CANCEL,
};

static const MENU_STRATEGY m_Edges = {
    .up = M_UP,
    .down = M_DOWN,
    .left = M_LEFT,
    .right = M_RIGHT,
    .confirm = M_CONFIRM,
    .cancel = M_CANCEL,
    .edge_keys = true,
};

static void M_Begin(
    const MENU_STRATEGY *const strategy, const int8_t count, const uint8_t skip)
{
    Menu_SetStrategy(strategy);
    Menu_End();
    Menu_Begin(MENU_PAGE_MAIN, count, 0, skip, true);
}

static MENU_EVENTS M_Press(const uint16_t keys)
{
    Menu_Update(0);
    return Menu_Update(keys);
}

TEST(held_keys_move_wrap_choose_and_cancel)
{
    M_Begin(&m_Held, 3, 0);
    MENU_EVENTS events = Menu_Update(M_DOWN);
    CHECK(events.redraw);
    CHECK_EQ_INT(events.moved_from, 0);
    CHECK_EQ_INT(g_Menu->selection, 1);
    Menu_Update(M_DOWN);
    CHECK_EQ_INT(g_Menu->selection, 1);
    M_Press(M_UP);
    events = M_Press(M_UP);
    CHECK_EQ_INT(events.moved_from, 0);
    CHECK_EQ_INT(g_Menu->selection, 2);
    CHECK_EQ_INT(M_Press(M_CONFIRM).chosen, 2);
    CHECK(M_Press(M_CANCEL).cancel);
    Menu_End();
    CHECK_EQ_INT(g_Menu->page, MENU_PAGE_NONE);
    CHECK_EQ_INT(g_Menu->selection, 0);
}

TEST(skipped_rows_are_jumped_over)
{
    M_Begin(&m_Held, 4, 1u << 1);
    Menu_Update(M_DOWN);
    CHECK_EQ_INT(g_Menu->selection, 2);
}

TEST(left_and_right_together_adjust_both)
{
    M_Begin(&m_Held, 2, 0);
    CHECK_EQ_INT(Menu_Update(M_LEFT | M_RIGHT).adjust, MENU_ADJUST_BOTH);
    CHECK_EQ_INT(M_Press(M_RIGHT).adjust, 1);
    CHECK_EQ_INT(M_Press(M_LEFT).adjust, -1);
}

TEST(edge_keys_count_only_on_the_press)
{
    M_Begin(&m_Edges, 3, 0);
    Menu_Update(M_DOWN);
    CHECK_EQ_INT(g_Menu->selection, 1);
    Menu_Update(M_DOWN);
    CHECK_EQ_INT(g_Menu->selection, 1);
    M_Press(M_DOWN);
    CHECK_EQ_INT(g_Menu->selection, 2);
}

TEST(resume_takes_the_keys_then_redraws_with_the_gate_closed)
{
    M_Begin(&m_Held, 3, 0);
    Menu_Update(0);
    Menu_Update(M_DOWN);
    Menu_Suspend();
    CHECK(g_Menu->suspended);
    Menu_Update(M_DOWN);
    CHECK_EQ_INT(g_Menu->selection, 1);
    Menu_Resume();
    MENU_EVENTS events = Menu_Update(M_CANCEL | M_DOWN);
    CHECK(events.cancel);
    CHECK_EQ_INT(events.moved_from, -1);
    events = Menu_Update(M_DOWN);
    CHECK(events.redraw);
    CHECK_EQ_INT(events.moved_from, -1);
    CHECK_EQ_INT(g_Menu->selection, 1);
}
