#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/th10/th10_menu_setup.h"
#include "th10/menu.h"
#include "th10/progress.h"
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

// Types the letters of word on the keyboard, a calc each, with a calc
// without input after each.
static void M_Type(const char *const word)
{
    for (const char *c = word; *c != '\0'; c++) {
        g_FakeHost.key_pending = true;
        g_FakeHost.key_press = (INPUT_BINDING) {
            .device = INPUT_DEVICE_KEYBOARD,
            .count = 1,
            .codes = { (uint16_t)(0x04 + (*c - 'a')) },
        };
        MenuSetup_Press(g_MenuNoInput);
    }
}

// Opens the spell record of Extra and the shot at shot.
static void M_OpenExtra(const char *const case_name, const int32_t shot)
{
    M_OpenScores(case_name);
    for (int32_t i = 0; i < 3; i++) {
        MenuSetup_Press(m_Down);
    }
    for (int32_t i = 0; i < shot; i++) {
        MenuSetup_Press(m_Right);
    }
}

static bool M_AllStagesOpen(void)
{
    const PROGRESS *const progress = g_Progress;
    return progress->records[0].practice[0][0].open
        && progress->records[SCORE_SHOT_COUNT - 1].practice[3][5].open
        && progress->settings.cleared[1][2];
}

TEST(the_key_sequence_on_extras_third_shot_opens_every_stage)
{
    M_OpenExtra("unlock", 2);
    CHECK(!M_AllStagesOpen());
    M_Type("idontdrinkbeertoending");
    CHECK(M_AllStagesOpen());
    MenuSetup_Stop();
}

TEST(a_wrong_key_or_another_shot_starts_the_key_sequence_over)
{
    M_OpenExtra("unlock_wrong", 2);
    M_Type("idontdrinkbeerx");
    M_Type("toending");
    CHECK(!M_AllStagesOpen());
    MenuSetup_Stop();
    M_OpenExtra("unlock_shot", 1);
    M_Type("idontdrinkbeertoending");
    CHECK(!M_AllStagesOpen());
    MenuSetup_Stop();
}
