#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/th095/th095_menu_setup.h"
#include "th095/menu.h"
#include "th095/settings.h"

#include "core/input/names.h"

#define M_ENTRY_OPTIONS 3
// Numbers the option menu's rows.
#define M_PHOTO_ROW 0
#define M_WINDOW_ROW 3
#define M_BGM_ROW 4
#define M_SE_ROW 5
#define M_EXIT_ROW 6

static const BUTTONS_SAMPLE m_Photo = { .photo = true };
static const BUTTONS_SAMPLE m_Aim = { .aim = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Left = { .left = true };
static const BUTTONS_SAMPLE m_Right = { .right = true };

static void M_PressTimes(const BUTTONS_SAMPLE input, const int32_t times)
{
    for (int32_t i = 0; i < times; i++) {
        MenuSetup_Press(input);
    }
}

static INPUT_BINDING M_Binding(const char *const name)
{
    INPUT_BINDING binding;
    CHECK(Input_BindingFromName(name, &binding));
    return binding;
}

static void M_Bind(const BUTTONS_ACTION action, const char *const name)
{
    size_t *const count = &g_FakeHost.binding_counts[0][action];
    g_FakeHost.bindings[0][action][(*count)++] = M_Binding(name);
}

static void M_OpenOptions(const char *const case_name)
{
    MenuSetup_Start(case_name);
    MenuSetup_Choose(M_ENTRY_OPTIONS);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_OPTIONS);
}

// Moves the cursor from the first row down to row.
static void M_SelectRow(const int32_t row)
{
    CHECK_EQ_INT(g_Menu->cursor.selection, M_PHOTO_ROW);
    M_PressTimes(m_Down, row);
    CHECK_EQ_INT(g_Menu->cursor.selection, row);
}

TEST(option_opens_the_option_menu_and_exit_goes_back)
{
    M_OpenOptions("option");
    M_SelectRow(M_EXIT_ROW);
    MenuSetup_PressTo(m_Photo, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_OPTIONS);
    CHECK_EQ_INT(g_FakeHost.request_count, 0);
    MenuSetup_Stop();
}

TEST(cancel_backs_out_only_from_the_exit_row)
{
    M_OpenOptions("cancel");
    MenuSetup_Press(m_Aim);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_OPTIONS);
    M_PressTimes(m_Down, M_EXIT_ROW);
    MenuSetup_PressTo(m_Aim, MENU_SCREEN_MAIN);
    MenuSetup_Stop();
}

TEST(the_volumes_step_by_five_between_0_and_100)
{
    M_OpenOptions("volumes");
    CHECK_EQ_INT(g_Settings->bgm_volume, 100);
    CHECK_EQ_INT(g_Settings->se_volume, 80);
    M_SelectRow(M_BGM_ROW);
    MenuSetup_Press(m_Right);
    CHECK_EQ_INT(g_Settings->bgm_volume, 100);
    MenuSetup_Press(m_Left);
    CHECK_EQ_INT(g_Settings->bgm_volume, 95);
    MenuSetup_Press(m_Down);
    M_PressTimes(m_Left, 17);
    CHECK_EQ_INT(g_Settings->se_volume, 0);
    MenuSetup_Press(m_Right);
    CHECK_EQ_INT(g_Settings->se_volume, 5);
    CHECK_EQ_INT(g_Settings->bgm_volume, 95);
    MenuSetup_Stop();
}

TEST(a_changed_window_mode_asks_the_host_on_exit)
{
    M_OpenOptions("window");
    M_SelectRow(M_WINDOW_ROW);
    MenuSetup_Press(m_Right);
    M_PressTimes(m_Down, M_EXIT_ROW - M_WINDOW_ROW);
    CHECK_EQ_INT(g_FakeHost.request_count, 0);
    MenuSetup_PressTo(m_Photo, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_FakeHost.request_count, 1);
    CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'f');
    CHECK_EQ_INT(g_FakeHost.requests[0].action, 1);
    MenuSetup_Stop();
}

// Binds photo to south and aim to east, and gives the photo row the
// pressed east.
TEST(a_pressed_pad_button_swaps_rows_and_commits_on_exit)
{
    MenuSetup_Start("pad");
    M_Bind(BUTTONS_ACTION_photo, "south");
    M_Bind(BUTTONS_ACTION_aim, "east");
    MenuSetup_Choose(M_ENTRY_OPTIONS);
    g_FakeHost.pad_pending = true;
    g_FakeHost.pad_press = M_Binding("east");
    MenuSetup_Tick(g_MenuNoInput);
    CHECK_EQ_INT(g_FakeHost.request_count, 0);
    M_PressTimes(m_Down, M_EXIT_ROW);
    MenuSetup_PressTo(m_Photo, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_FakeHost.request_count, 4);
    CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'u');
    CHECK_EQ_INT(g_FakeHost.requests[0].action, BUTTONS_ACTION_photo);
    CHECK_EQ_INT(g_FakeHost.requests[1].kind, 'b');
    CHECK_EQ_INT(g_FakeHost.requests[1].action, BUTTONS_ACTION_photo);
    CHECK(
        g_FakeHost.requests[1].binding.codes[0] == M_Binding("east").codes[0]);
    CHECK_EQ_INT(g_FakeHost.requests[2].kind, 'u');
    CHECK_EQ_INT(g_FakeHost.requests[2].action, BUTTONS_ACTION_aim);
    CHECK_EQ_INT(g_FakeHost.requests[3].kind, 'b');
    CHECK_EQ_INT(g_FakeHost.requests[3].action, BUTTONS_ACTION_aim);
    CHECK(
        g_FakeHost.requests[3].binding.codes[0] == M_Binding("south").codes[0]);
    MenuSetup_Stop();
}
