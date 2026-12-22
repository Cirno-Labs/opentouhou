#include "tests/test.h"
#include "tests/th10/th10_menu_setup.h"
#include "th10/menu.h"
#include "th10/saves.h"

#define M_ENTRY_REPLAY 3
// Names the replay menu's phase that lists the slots.
#define M_PHASE_SLOTS 2

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };

static void M_OpenReplays(const char *const case_name)
{
    MenuSetup_Start(case_name);
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_REPLAY);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_REPLAYS);
}

TEST(the_slots_wrap_and_an_empty_slot_ignores_confirm)
{
    M_OpenReplays("empty");
    CHECK(!Saves_GetSlot(0)->valid);
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
    MenuSetup_Press(m_Up);
    CHECK_EQ_INT(g_Menu->cursor.selection, SAVED_REPLAY_SLOT_COUNT - 1);
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Down);
    CHECK_EQ_INT(g_Menu->cursor.selection, 1);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(20);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_REPLAYS);
    CHECK_EQ_INT(g_Menu->phase, M_PHASE_SLOTS);
    MenuSetup_Stop();
}

TEST(cancel_returns_to_the_replay_entry)
{
    M_OpenReplays("cancel");
    MenuSetup_PressTo(m_Bomb, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_REPLAY);
    MenuSetup_Stop();
}
