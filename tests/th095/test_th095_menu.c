#include "tests/host_fake.h"
#include "tests/test.h"
#include "th095/buttons.h"
#include "th095/game_time.h"
#include "th095/menu.h"

#include "core/base/memory.h"

static void M_Update(const BUTTONS_SAMPLE input)
{
    Buttons_Latch(&input);
    Buttons_Update();
}

TEST(the_cursor_wraps_at_both_ends)
{
    Menu_Clear();
    Menu_SetCount(3);
    Menu_MoveCursorBy(-1);
    CHECK_EQ_INT(g_Menu->cursor.selection, 2);
    Menu_MoveCursorBy(1);
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
}

TEST(a_selection_is_held_inside_the_entries)
{
    Menu_Clear();
    Menu_SetCount(4);
    Menu_Select(9);
    CHECK_EQ_INT(g_Menu->cursor.selection, 3);
    Menu_Select(-2);
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
}

TEST(a_pop_takes_back_the_pushed_selection_and_count)
{
    Menu_Clear();
    Menu_SetCount(6);
    Menu_Select(5);
    Menu_Push();
    Menu_SetCount(4);
    Menu_Select(9);
    CHECK_EQ_INT(g_Menu->cursor.selection, 3);
    Menu_Pop();
    CHECK_EQ_INT(g_Menu->cursor.selection, 5);
    CHECK_EQ_INT(g_Menu->cursor.count, 6);
    Menu_Pop();
    CHECK_EQ_INT(g_Menu->cursor.depth, 0);
}

TEST(a_held_button_moves_the_cursor_and_a_press_only_once)
{
    Menu_Clear();
    Menu_SetCount(3);
    M_Update((BUTTONS_SAMPLE) { .down = true });
    CHECK(Menu_MoveCursorOnPress());
    CHECK_EQ_INT(g_Menu->cursor.previous, 0);
    CHECK_EQ_INT(g_Menu->cursor.selection, 1);
    // The 26th calc held repeats.
    for (int32_t i = 1; i < 25; i++) {
        M_Update((BUTTONS_SAMPLE) { .down = true });
        CHECK(!Menu_MoveCursor());
    }
    M_Update((BUTTONS_SAMPLE) { .down = true });
    CHECK(!Menu_MoveCursorOnPress());
    CHECK(Menu_MoveCursor());
    CHECK_EQ_INT(g_Menu->cursor.selection, 2);
    M_Update((BUTTONS_SAMPLE) {});
}

TEST(each_screen_ends_by_stepping_both_timers)
{
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    Menu_Clear();
    Menu_SetScreen(MENU_SCREEN_MAIN);
    Menu_EndScreen();
    Menu_EndScreen();
    CHECK_EQ_INT(g_Menu->timer.current, 2);
    CHECK_EQ_INT(g_Menu->title_timer.current, 2);
    Menu_SetScreen(MENU_SCREEN_OPTIONS);
    CHECK_EQ_INT(g_Menu->phase, 0);
    CHECK_EQ_INT(g_Menu->timer.current, 0);
    CHECK_EQ_INT(g_Menu->title_timer.current, 2);
    Menu_EndScreen();
    Menu_ContinuePhase(3);
    CHECK_EQ_INT(g_Menu->phase, 3);
    CHECK_EQ_INT(g_Menu->timer.current, 1);
    Anm_Shutdown();
}
