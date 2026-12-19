#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/th09/th09_menu_setup.h"
#include "th09/menu.h"
#include "th09/scene.h"
#include "th09/scenes/title.h"
#include "th09/settings.h"
#include "th09/sound.h"

#include "core/base/color.h"

// Brings the title from its first calc to its menu.
#define M_OPEN_FRAMES 18
// Counts the downs from the title menu's first entry to Option, past the
// locked Extra entry.
#define M_OPTION_DOWNS 5
#define M_DIM_COLOR COLOR_ARGB(0xff, 0x60, 0x60, 0x60)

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

// Opens the options from the title, 30 calcs after Option, and waits out
// their first four calcs.
static void M_OpenOptions(void)
{
    MenuSetup_Run(M_OPEN_FRAMES);
    CHECK(Title_IsIdle());
    M_PressTimes(m_Down, M_OPTION_DOWNS);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(28);
    CHECK(!Scene_IsOpen(SCENE_OPTIONS));
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_OPTIONS));
    MenuSetup_Run(4);
}

// Returns the entry of count from first that shows as chosen.
static int32_t M_Chosen(const int32_t first, const int32_t count)
{
    int32_t chosen = -1;
    for (int32_t i = 0; i < count; i++) {
        const ANM_VM *const vm = &g_Menu->sprites[first + i];
        if (vm->sprite == vm->base_sprite) {
            CHECK_EQ_INT(chosen, -1);
            chosen = i;
        }
    }
    return chosen;
}

TEST(the_options_change_the_choices_and_the_window_mode)
{
    MenuSetup_Start("options");
    M_OpenOptions();
    CHECK_EQ_INT(M_Chosen(0x09, 9), 0);
    CHECK_EQ_INT(g_Menu->help, 0);
    MenuSetup_Press(m_Left);
    CHECK_EQ_INT(g_Settings->lives, 2);
    CHECK_EQ_INT(M_Chosen(0x12, 3), 2);
    MenuSetup_Press(m_Right);
    CHECK_EQ_INT(g_Settings->lives, 0);
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Right);
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
    MenuSetup_Press(m_Down);
    MenuSetup_Tick(m_Left);
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_PLAY);
    CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_OFF);
    MenuSetup_Tick(g_MenuNoInput);
    M_PressTimes(m_Down, 3);
    MenuSetup_Press(m_Right);
    CHECK_EQ_INT(M_Chosen(0x22, 2), 0);
    CHECK_EQ_INT(g_FakeHost.request_count, 0);
    MenuSetup_Press(m_Bomb);
    CHECK_EQ_INT(M_Chosen(0x09, 9), 8);
    MenuSetup_Tick(m_Bomb);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_CANCEL);
    CHECK_EQ_INT(g_FakeHost.request_count, 1);
    CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'f');
    CHECK_EQ_INT(g_FakeHost.requests[0].action, 1);
    MenuSetup_Run(1);
    CHECK(!Scene_IsOpen(SCENE_OPTIONS));
    MenuSetup_Stop();
}

TEST(the_reset_row_puts_back_the_lives_and_the_music)
{
    MenuSetup_Start("options_reset");
    M_OpenOptions();
    MenuSetup_Press(m_Right);
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Left);
    CHECK_EQ_INT(g_Settings->lives, 1);
    CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_OFF);
    M_PressTimes(m_Down, 4);
    MenuSetup_Tick(m_Shoot);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_OK);
    CHECK_EQ_INT(g_Settings->lives, 0);
    CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_WAVE);
    CHECK_EQ_INT(M_Chosen(0x12, 3), 0);
    CHECK_EQ_INT(M_Chosen(0x17, 3), 1);
    MenuSetup_Stop();
}

TEST(a_volume_press_steps_by_five_and_a_hold_by_nothing)
{
    MenuSetup_Start("options_volume");
    M_OpenOptions();
    M_PressTimes(m_Down, 3);
    MenuSetup_Press(m_Left);
    CHECK_EQ_INT(g_Settings->bgm_volume, 95);
    for (int32_t i = 0; i < 40; i++) {
        MenuSetup_Tick(m_Left);
    }
    CHECK_EQ_INT(g_Settings->bgm_volume, 90);
    MenuSetup_Tick(g_MenuNoInput);
    CHECK_EQ_INT(g_Menu->sprites[0x1a].color >> 24, 0);
    CHECK(!g_Menu->sprites[0x1a].visible);
    M_PressTimes(m_Right, 2);
    CHECK_EQ_INT(g_Settings->bgm_volume, 100);
    CHECK_EQ_INT(g_Menu->sprites[0x1a].color >> 24, 0xff);
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Right);
    CHECK_EQ_INT(g_Settings->se_volume, 85);
    int32_t previews = 0;
    for (int32_t i = 0; i < 100; i++) {
        MenuSetup_Tick(g_MenuNoInput);
        previews += g_SoundEvents->queue[0] == SOUND_EFFECT_UNUSED_29;
    }
    CHECK_EQ_INT(previews, 2);
    MenuSetup_Stop();
}

TEST(leaving_the_options_runs_the_title_menu_in_the_same_calc)
{
    MenuSetup_Start("options_leave");
    M_OpenOptions();
    M_PressTimes(m_Down, 8);
    MenuSetup_Tick(m_Shoot);
    // The title rendered its first help text in the calc that left.
    MenuSetup_Run(7);
    CHECK(!Title_IsIdle());
    MenuSetup_Run(1);
    CHECK(Title_IsIdle());
    CHECK_EQ_INT(g_Menu->help, 6);
    MenuSetup_Stop();
}

static INPUT_BINDING M_Binding(const char *const name)
{
    INPUT_BINDING binding;
    CHECK(Input_BindingFromName(name, &binding));
    return binding;
}

static void M_Bind(
    const SIDE_ID side, const BUTTONS_ACTION action, const char *const name)
{
    size_t *const count = &g_FakeHost.binding_counts[side][action];
    g_FakeHost.bindings[side][action][(*count)++] = M_Binding(name);
}

static void M_OpenKeyConfig(void)
{
    M_Bind(SIDE_P1, BUTTONS_ACTION_shoot, "south");
    M_Bind(SIDE_P1, BUTTONS_ACTION_bomb, "east");
    M_Bind(SIDE_P2, BUTTONS_ACTION_shoot, "joy_button_0");
    M_Bind(SIDE_P2, BUTTONS_ACTION_bomb, "joy_button_1");
    M_OpenOptions();
    M_PressTimes(m_Down, 7);
    MenuSetup_Press(m_Shoot);
}

static void M_PressPad(const char *const name)
{
    g_FakeHost.pad_pending = true;
    g_FakeHost.pad_press = M_Binding(name);
    MenuSetup_Tick(g_MenuNoInput);
}

TEST(the_key_config_swaps_a_pressed_button_on_each_side)
{
    MenuSetup_Start("keys");
    M_OpenKeyConfig();
    CHECK_EQ_INT(M_Chosen(0x25, 10), 0);
    M_PressTimes(m_Down, 3);
    M_PressPad("east");
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_OK);
    MenuSetup_Tick(g_MenuNoInput);
    // The bomb row took the shoot row's south, which shows as 00.
    const ANM_VM *const ones = &g_Menu->sprites[0x35];
    CHECK_EQ_INT(ones->sprite, ones->base_sprite);
    M_PressTimes(m_Down, 7);
    CHECK_EQ_INT(M_Chosen(0x25, 10), 0);
    MenuSetup_Press(m_Right);
    const ANM_VM *const side = &g_Menu->sprites[0x2f];
    CHECK_EQ_INT(side->sprite, side->base_sprite + 2);
    M_PressTimes(m_Down, 3);
    M_PressPad("joy_button_7");
    M_PressTimes(m_Down, 6);
    MenuSetup_Press(m_Shoot);
    CHECK(Scene_IsOpen(SCENE_OPTIONS));
    CHECK_EQ_INT(g_FakeHost.request_count, 6);
    CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'u');
    CHECK_EQ_INT(g_FakeHost.requests[0].player, 0);
    CHECK_EQ_INT(g_FakeHost.requests[0].action, BUTTONS_ACTION_shoot);
    CHECK_EQ_INT(g_FakeHost.requests[1].kind, 'b');
    CHECK(
        g_FakeHost.requests[1].binding.codes[0] == M_Binding("east").codes[0]);
    CHECK_EQ_INT(g_FakeHost.requests[4].kind, 'u');
    CHECK_EQ_INT(g_FakeHost.requests[4].player, 1);
    CHECK_EQ_INT(g_FakeHost.requests[5].kind, 'b');
    CHECK_EQ_INT(g_FakeHost.requests[5].player, 1);
    CHECK_EQ_INT(g_FakeHost.requests[5].action, BUTTONS_ACTION_shoot);
    CHECK_EQ_INT(M_Chosen(0x09, 9), 7);
    MenuSetup_Stop();
}

TEST(a_joystick_button_swaps_with_the_row_of_its_number)
{
    // joy_button_1 shows as 1, the number of the default east.
    MenuSetup_Start("keys_joystick");
    M_OpenKeyConfig();
    M_PressTimes(m_Down, 3);
    M_PressPad("joy_button_1");
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_OK);
    MenuSetup_Tick(g_MenuNoInput);
    // The bomb row took the shoot row's south, which shows as 00.
    const ANM_VM *const ones = &g_Menu->sprites[0x35];
    CHECK_EQ_INT(ones->sprite, ones->base_sprite);
    MenuSetup_Stop();
}

TEST(a_side_on_a_keyboard_dims_and_skips_the_button_rows)
{
    MenuSetup_Start("keys_device");
    M_OpenKeyConfig();
    MenuSetup_Press(m_Down);
    // Pad 2 is P2's, so P1 goes on to the whole keyboard.
    MenuSetup_Press(m_Right);
    CHECK_EQ_INT(g_Settings->devices[SIDE_P1], SETTINGS_DEVICE_KEYBOARD);
    CHECK_EQ_INT(g_Menu->sprites[0x28].color, M_DIM_COLOR);
    CHECK_EQ_INT(g_Menu->sprites[0x32].color, M_DIM_COLOR);
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Left);
    CHECK_EQ_INT(g_Settings->charges[SIDE_P1], SETTINGS_CHARGE_CHARGE);
    MenuSetup_Press(m_Down);
    CHECK_EQ_INT(M_Chosen(0x25, 10), 8);
    MenuSetup_Tick(m_Shoot);
    CHECK_EQ_INT(g_Settings->devices[SIDE_P1], SETTINGS_DEVICE_PAD1);
    CHECK_EQ_INT(g_Settings->charges[SIDE_P1], SETTINGS_CHARGE_SLOW);
    CHECK_EQ_INT(g_Menu->sprites[0x28].color, COLOR_WHITE);
    MenuSetup_Stop();
}
