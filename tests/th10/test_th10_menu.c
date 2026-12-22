#include "tests/host_fake.h"
#include "tests/test.h"
#include "th10/buttons.h"
#include "th10/game_time.h"
#include "th10/menu.h"

static void M_Update(const BUTTONS_SAMPLE input)
{
    Buttons_Latch(&input);
    Buttons_Update();
}

TEST(the_cursor_wraps_at_the_ends_until_clamp_is_set)
{
    Menu_Clear();
    Menu_SetCount(3);
    Menu_MoveCursorBy(-1);
    CHECK_EQ_INT(g_Menu->cursor.selection, 2);
    Menu_MoveCursorBy(1);
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
    Menu_SetClamp(true);
    Menu_MoveCursorBy(-1);
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
    Menu_MoveCursorBy(5);
    CHECK_EQ_INT(g_Menu->cursor.selection, 2);
}

TEST(the_cursor_skips_disabled_entries_until_a_push)
{
    Menu_Clear();
    Menu_SetCount(4);
    Menu_Disable(1);
    Menu_MoveCursorBy(1);
    CHECK_EQ_INT(g_Menu->cursor.selection, 2);
    Menu_MoveCursorBy(-1);
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
    // Every entry disabled stops after one round.
    Menu_Disable(0);
    Menu_Disable(2);
    Menu_Disable(3);
    Menu_MoveCursorBy(1);
    CHECK(g_Menu->cursor.selection >= 0 && g_Menu->cursor.selection < 4);
    Menu_Push();
    CHECK_EQ_INT(g_Menu->cursor.disabled_count, 0);
}

TEST(a_pop_takes_back_the_pushed_selection_and_count)
{
    Menu_Clear();
    Menu_SetCount(8);
    Menu_Select(5);
    Menu_Push();
    Menu_SetCount(4);
    Menu_Select(9);
    CHECK_EQ_INT(g_Menu->cursor.selection, 3);
    Menu_Pop();
    CHECK_EQ_INT(g_Menu->cursor.selection, 5);
    CHECK_EQ_INT(g_Menu->cursor.count, 8);
    Menu_Pop();
    CHECK_EQ_INT(g_Menu->cursor.depth, 0);
}

TEST(the_buttons_move_the_cursor_and_report_it)
{
    Menu_Clear();
    Menu_SetCount(3);
    M_Update((BUTTONS_SAMPLE) { .down = true });
    CHECK(Menu_MoveCursor());
    CHECK_EQ_INT(g_Menu->cursor.previous, 0);
    CHECK_EQ_INT(g_Menu->cursor.selection, 1);
    M_Update((BUTTONS_SAMPLE) { .down = true });
    CHECK(!Menu_MoveCursor());
    M_Update((BUTTONS_SAMPLE) {});
    M_Update((BUTTONS_SAMPLE) { .left = true });
    CHECK(!Menu_MoveCursor());
    CHECK(Menu_MoveCursorLR());
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
    M_Update((BUTTONS_SAMPLE) {});
}

TEST(a_screen_resets_its_phase_and_timer)
{
    GameTime_Resume();
    Menu_Clear();
    Menu_SetScreen(MENU_SCREEN_MAIN);
    Menu_SetPhase(2);
    Menu_EndScreen();
    Menu_EndScreen();
    CHECK_EQ_INT(g_Menu->timer.current, 2);
    CHECK(g_Menu->ran);
    Menu_BeginCalc();
    CHECK(!g_Menu->ran);
    Menu_SetScreen(MENU_SCREEN_OPTIONS);
    CHECK_EQ_INT(g_Menu->phase, 0);
    CHECK_EQ_INT(g_Menu->timer.current, 0);
}
