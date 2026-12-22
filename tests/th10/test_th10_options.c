#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/th10/th10_menu_setup.h"
#include "th10/menu.h"
#include "th10/settings.h"

#include "core/input/names.h"

#define M_ENTRY_OPTIONS 6
// Counts the rows of the option menu above the key configuration's, and
// the rows of the key configuration above its defaults and quit rows.
#define M_KEY_CONFIG_ROW 3
#define M_DEFAULTS_KEY_ROW 5
#define M_QUIT_KEY_ROW 6

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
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
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_OPTIONS);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_OPTIONS);
}

// Binds shoot to south and bomb to east, opens the key configuration and
// gives its shoot row the pressed east.
static void M_SwapShootAndBomb(const char *const case_name)
{
    M_OpenOptions(case_name);
    M_Bind(BUTTONS_ACTION_shoot, "south");
    M_Bind(BUTTONS_ACTION_bomb, "east");
    M_PressTimes(m_Down, M_KEY_CONFIG_ROW);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_KEY_CONFIG);
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
    g_FakeHost.pad_pending = true;
    g_FakeHost.pad_press = M_Binding("east");
    MenuSetup_Tick(g_MenuNoInput);
}

TEST(option_opens_the_option_menu)
{
    MenuSetup_Start("option");
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_OPTIONS);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_OPTIONS);
    MenuSetup_Stop();
}

TEST(the_volumes_step_by_five_and_the_defaults_restore_them)
{
    M_OpenOptions("volumes");
    const int32_t bgm = g_Settings->bgm_volume;
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Left);
    CHECK_EQ_INT(g_Settings->bgm_volume, bgm - 5);
    MenuSetup_Press(m_Right);
    MenuSetup_Press(m_Right);
    CHECK_EQ_INT(g_Settings->bgm_volume, bgm + 5 > 100 ? 100 : bgm + 5);
    M_PressTimes(m_Down, 3);
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(g_Settings->bgm_volume, 100);
    CHECK_EQ_INT(g_Settings->se_volume, 80);
    MenuSetup_Stop();
}

TEST(the_key_config_commits_the_changed_rows_on_quit)
{
    M_SwapShootAndBomb("keys_commit");
    CHECK_EQ_INT(g_FakeHost.request_count, 0);
    M_PressTimes(m_Down, M_QUIT_KEY_ROW);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_OPTIONS);
    CHECK_EQ_INT(g_FakeHost.request_count, 4);
    CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'u');
    CHECK_EQ_INT(g_FakeHost.requests[0].action, BUTTONS_ACTION_shoot);
    CHECK_EQ_INT(g_FakeHost.requests[1].kind, 'b');
    CHECK_EQ_INT(g_FakeHost.requests[1].action, BUTTONS_ACTION_shoot);
    CHECK(
        g_FakeHost.requests[1].binding.codes[0] == M_Binding("east").codes[0]);
    CHECK_EQ_INT(g_FakeHost.requests[2].kind, 'u');
    CHECK_EQ_INT(g_FakeHost.requests[2].action, BUTTONS_ACTION_bomb);
    CHECK_EQ_INT(g_FakeHost.requests[3].kind, 'b');
    CHECK_EQ_INT(g_FakeHost.requests[3].action, BUTTONS_ACTION_bomb);
    CHECK(
        g_FakeHost.requests[3].binding.codes[0] == M_Binding("south").codes[0]);
    MenuSetup_Stop();
}

TEST(the_key_config_defaults_row_reverts_and_cancel_drops_the_changes)
{
    M_SwapShootAndBomb("keys_revert");
    M_PressTimes(m_Down, M_DEFAULTS_KEY_ROW);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Press(m_Down);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_OPTIONS);
    CHECK_EQ_INT(g_FakeHost.request_count, 0);
    MenuSetup_Stop();
    M_SwapShootAndBomb("keys_cancel");
    M_PressTimes(m_Down, M_QUIT_KEY_ROW);
    MenuSetup_PressTo(m_Bomb, MENU_SCREEN_OPTIONS);
    CHECK_EQ_INT(g_FakeHost.request_count, 0);
    MenuSetup_Stop();
}
