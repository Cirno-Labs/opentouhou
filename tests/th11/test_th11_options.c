#include "tests/gfx_recorder.h"
#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_loading.h"
#include "th11/buttons.h"
#include "th11/game.h"
#include "th11/game_time.h"
#include "th11/loading.h"
#include "th11/menu.h"
#include "th11/scenes/options.h"
#include "th11/scenes/title.h"
#include "th11/settings.h"
#include "th11/sound.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host/null.h"
#include "core/input/names.h"

#define M_KEY_DIGITS_CHILD 59

static char *m_Directory;
static ANM_BUILDER m_Builder;

static void M_WriteTitle(void)
{
    AnmBuilder_Init(&m_Builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&m_Builder, 16, 16, "@");
    for (int32_t i = 0; i < 80; i++) {
        AnmBuilder_AddSprite(anm, i, 0, 0, 1, 1);
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        AnmBuilder_Instr(anm, script, 63, 0, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&m_Builder, m_Directory, "options.anm");
}

static void M_Tick(const uint32_t word)
{
    const BUTTONS_SAMPLE sample = Buttons_DecodeWord(word);
    Buttons_Latch(&sample);
    Buttons_Update();
    Menu_BeginCalc();
    Sound_Reset();
    CHECK_EQ_INT(g_SceneOptions.update(), CHAIN_CONTINUE);
}

static void M_Frames(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        M_Tick(0);
    }
}

static void M_Press(const uint32_t word)
{
    M_Tick(0);
    M_Tick(word);
}

static void M_Begin(void)
{
    m_Directory = TestDir_Prepare("options");
    const TH11_DATA_FILE version = { "th11_0100a.ver", "0100a" };
    Th11Data_WriteArchive(m_Directory, &version, 1);
    M_WriteTitle();
    GfxRecorder_Start();
    CHECK(Result_Ignore(Th11Data_Mount(m_Directory)));
    FakeHost_Reset();
    Settings_Reset();
    GameTime_Resume();
    const BUTTONS_SAMPLE empty = {};
    Buttons_Latch(&empty);
    Buttons_Update();
    Buttons_Update();
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Ignore(Anm_Load(MENU_ANM_SLOT, "options.anm")));
    CHECK(Result_Ignore(Menu_Init()));
    CHECK(Result_Ignore(g_SceneOptions.begin(SCENE_TITLE)));
    Menu_SetCount(MENU_CURSOR_PRIMARY, 8);
    Menu_Select(MENU_CURSOR_PRIMARY, 6);
    Menu_Push(MENU_CURSOR_PRIMARY);
    Menu_SetScreen(MENU_SCREEN_OPTIONS);
    M_Tick(0);
}

static void M_End(void)
{
    Menu_Shutdown();
    Anm_Shutdown();
    Th11Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Active(void)
{
    for (int32_t i = 0; i < 16 && g_Menu->phase != 2; i++) {
        M_Tick(0);
    }
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK_EQ_INT(g_Menu->timer.current, 1);
}

static void M_OpenKeys(void)
{
    M_Active();
    Menu_Select(MENU_CURSOR_PRIMARY, 2);
    M_Press(BUTTONS_MASK_ok);
    M_Frames(12);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_KEY_CONFIG);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].count, 7);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 0);
    M_Active();
}

static void M_Digits(
    const int32_t script, const int32_t first, const int32_t last)
{
    ANM_VM *const parent = Menu_FindChild(script, script);
    CHECK(parent != nullptr);
    for (int32_t child = first; child <= last; child++) {
        CHECK(Anm_SpawnChild(parent, ANM_SPAWN_PRIMARY_BACK, child) != 0);
    }
}

TEST(audio_has_five_rows_and_exact_open_close_boundaries)
{
    M_Begin();
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].count, 5);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 0);
    CHECK_EQ_INT(g_Menu->phase, 1);
    CHECK_EQ_INT(g_Menu->timer.current, 1);
    M_Frames(6);
    CHECK_EQ_INT(g_Menu->phase, 1);
    CHECK_EQ_INT(g_Menu->timer.current, 7);
    M_Tick(0);
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK_EQ_INT(Menu_FindChild(1, 1)->pending_interrupt, 17);
    M_Press(BUTTONS_MASK_cancel | BUTTONS_MASK_ok | BUTTONS_MASK_left);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 4);
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK_EQ_INT(g_Settings->bgm_volume, 100);
    M_Press(BUTTONS_MASK_cancel);
    CHECK_EQ_INT(g_Menu->phase, 4);
    CHECK_EQ_INT(Menu_FindChild(1, 1)->pending_interrupt, 6);
    M_Frames(9);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_OPTIONS);
    M_Tick(0);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 6);
    M_End();
}

TEST(audio_volumes_clamp_and_both_directions_refresh_in_order)
{
    M_Begin();
    M_Active();
    M_Press(BUTTONS_MASK_left);
    CHECK_EQ_INT(g_Settings->bgm_volume, 95);
    M_Press(BUTTONS_MASK_right);
    CHECK_EQ_INT(g_Settings->bgm_volume, 100);
    M_Press(BUTTONS_MASK_left | BUTTONS_MASK_right);
    CHECK_EQ_INT(g_Settings->bgm_volume, 100);
    CHECK_EQ_INT(g_SoundEvents->command_count, 2);
    CHECK_EQ_INT(g_SoundEvents->commands[0].kind, SOUND_MUSIC_VOLUME);
    CHECK_EQ_INT(g_SoundEvents->commands[1].kind, SOUND_MUSIC_VOLUME);
    SETTINGS settings = *g_Settings;
    settings.bgm_volume = 0;
    Settings_Set(&settings);
    M_Press(BUTTONS_MASK_left | BUTTONS_MASK_right);
    CHECK_EQ_INT(g_Settings->bgm_volume, 5);
    CHECK_EQ_INT(g_SoundEvents->commands[0].kind, SOUND_MUSIC_VOLUME);
    CHECK_EQ_INT(g_SoundEvents->commands[1].kind, SOUND_MUSIC_VOLUME);
    CHECK_EQ_INT(g_FakeHost.save_settings_requests, 0);
    M_End();
}

TEST(audio_defaults_reset_hidden_hint_and_keep_the_screen_open)
{
    M_Begin();
    M_Active();
    SETTINGS settings = *g_Settings;
    settings.bgm_volume = 0;
    settings.se_volume = 5;
    settings.hints = SETTINGS_HINTS_RECORD;
    Settings_Set(&settings);
    Menu_Select(MENU_CURSOR_PRIMARY, 3);
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(g_Settings->bgm_volume, 100);
    CHECK_EQ_INT(g_Settings->se_volume, 80);
    CHECK_EQ_INT(g_Settings->hints, SETTINGS_HINTS_OFF);
    CHECK_EQ_INT(g_Menu->phase, 2);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].count, 5);
    CHECK_EQ_INT(g_SoundEvents->queue[1], -1);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 10);
    M_End();
}

TEST(audio_navigation_is_ordered_and_se_preview_uses_phase_timer)
{
    M_Begin();
    M_Active();
    Menu_SetClamp(MENU_CURSOR_PRIMARY, true);
    M_Press(BUTTONS_MASK_up | BUTTONS_MASK_down);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 1);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 12);
    Menu_SetTimer(60);
    M_Tick(0);
    CHECK_EQ_INT(g_SoundEvents->queue[1], -1);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 4);
    M_Tick(0);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    Menu_SetTimer(120);
    M_Tick(BUTTONS_MASK_cancel);
    CHECK_EQ_INT(g_SoundEvents->queue[1], -1);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 11);
    M_End();
}

TEST(audio_digits_use_source_children_and_hide_leading_zeros)
{
    M_Begin();
    M_Active();
    M_Digits(1, 29, 43);
    M_Press(BUTTONS_MASK_left);
    CHECK(!Menu_FindChild(1, 29)->shown);
    CHECK(Menu_FindChild(1, 30)->shown);
    CHECK_EQ_INT(Menu_FindChild(1, 30)->sprite, 51);
    CHECK_EQ_INT(Menu_FindChild(1, 31)->sprite, 47);
    CHECK_EQ_INT(Menu_FindChild(1, 34)->sprite, 61);
    Menu_Select(MENU_CURSOR_PRIMARY, 1);
    SETTINGS settings = *g_Settings;
    settings.se_volume = 5;
    Settings_Set(&settings);
    M_Press(BUTTONS_MASK_left);
    CHECK(!Menu_FindChild(1, 37)->shown);
    CHECK(!Menu_FindChild(1, 38)->shown);
    CHECK_EQ_INT(Menu_FindChild(1, 39)->sprite, 42);
    CHECK_EQ_INT(Menu_FindChild(1, 43)->sprite, 52);
    M_End();
}

TEST(keys_has_seven_rows_and_returns_through_source_delays)
{
    M_Begin();
    M_OpenKeys();
    Menu_Select(MENU_CURSOR_PRIMARY, 6);
    M_Press(BUTTONS_MASK_cancel | BUTTONS_MASK_ok);
    CHECK_EQ_INT(g_Menu->phase, 4);
    M_Frames(9);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_KEY_CONFIG);
    M_Tick(0);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_OPTIONS);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 2);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].count, 5);
    CHECK_EQ_INT(g_FakeHost.request_count, 0);
    M_End();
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

TEST(keys_digits_show_zero_based_mapping_and_hide_unbound_rows)
{
    M_Begin();
    M_Bind(BUTTONS_ACTION_shoot, "z");
    M_Bind(BUTTONS_ACTION_shoot, "south");
    M_Bind(BUTTONS_ACTION_bomb, "joy_button_30");
    M_Bind(BUTTONS_ACTION_focus, "left_stick_up");
    M_Bind(BUTTONS_ACTION_menu, "start");
    M_OpenKeys();
    M_Digits(2, 59, 78);
    Menu_Select(MENU_CURSOR_PRIMARY, 5);
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(Menu_FindChild(2, 59)->sprite, 42);
    CHECK_EQ_INT(Menu_FindChild(2, 60)->sprite, 42);
    CHECK_EQ_INT(Menu_FindChild(2, 61)->sprite, 45);
    CHECK_EQ_INT(Menu_FindChild(2, 62)->sprite, 42);
    CHECK(!Menu_FindChild(2, 63)->shown);
    CHECK(!Menu_FindChild(2, 64)->shown);
    CHECK_EQ_INT(Menu_FindChild(2, 66)->sprite, 45);
    CHECK_EQ_INT(Menu_FindChild(2, 76)->sprite, 45);
    CHECK_EQ_INT(g_FakeHost.request_count, 0);
    CHECK_EQ_INT(g_FakeHost.save_settings_requests, 0);
    M_End();
}

static const char *const m_ExtraKeys[] = { "a", "b", "c", "d", "e", "f", "g" };
static const char *const m_NonButtonPads[] = {
    "left_trigger",    "right_trigger",    "left_stick_up",  "left_stick_down",
    "left_stick_left", "left_stick_right", "right_stick_up", "right_stick_down",
};

TEST(keys_loads_a_pad_mapping_after_sixteen_unrepresentable_bindings)
{
    M_Begin();
    NullHost_SetInputSchema(&g_InputSchema);
    g_NullHost.request_unbind(0, BUTTONS_ACTION_shoot, M_Binding("south"));
    g_NullHost.request_unbind(
        0, BUTTONS_ACTION_shoot, M_Binding("joy_button_0"));
    for (size_t i = 0; i < ARRAY_SIZE(m_ExtraKeys); i++) {
        g_NullHost.request_bind(
            0, BUTTONS_ACTION_shoot, M_Binding(m_ExtraKeys[i]));
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_NonButtonPads); i++) {
        g_NullHost.request_bind(
            0, BUTTONS_ACTION_shoot, M_Binding(m_NonButtonPads[i]));
    }
    g_NullHost.request_bind(
        0, BUTTONS_ACTION_shoot, M_Binding("joy_button_30"));
    NullHost_EndTick();
    HOST *const host = FakeHost_Edit();
    const HOST saved = *host;
    host->get_bindings = g_NullHost.get_bindings;
    CHECK_EQ_INT(Host_GetBindings(0, BUTTONS_ACTION_shoot, nullptr, 0), 17);
    M_OpenKeys();
    M_Digits(2, 59, 78);
    Menu_Select(MENU_CURSOR_PRIMARY, 5);
    M_Press(BUTTONS_MASK_ok);
    CHECK_EQ_INT(Menu_FindChild(2, 59)->sprite, 45);
    CHECK_EQ_INT(Menu_FindChild(2, 60)->sprite, 42);
    *host = saved;
    NullHost_SetInputSchema(nullptr);
    M_End();
}

static void M_CheckButton(const int32_t row, const int32_t number)
{
    const int32_t child = M_KEY_DIGITS_CHILD + row * 2;
    CHECK_EQ_INT(Menu_FindChild(2, child)->sprite, 42 + number / 10);
    CHECK_EQ_INT(Menu_FindChild(2, child + 1)->sprite, 42 + number % 10);
}

TEST(keys_held_pad_button_assigns_the_row_once_and_swaps_its_holder)
{
    M_Begin();
    M_Bind(BUTTONS_ACTION_shoot, "joy_button_0");
    M_Bind(BUTTONS_ACTION_bomb, "joy_button_1");
    M_OpenKeys();
    M_Digits(2, 59, 78);
    g_FakeHost.joystick_held[0] = 1u << 1;
    M_Tick(0);
    M_CheckButton(0, 1);
    M_CheckButton(1, 0);
    CHECK_EQ_INT(g_SoundEvents->queue[0], 10);
    M_Tick(0);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_Tick(BUTTONS_MASK_down);
    CHECK_EQ_INT(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection, 1);
    M_CheckButton(0, 0);
    M_CheckButton(1, 1);
    CHECK_EQ_INT(g_FakeHost.request_count, 0);
    M_End();
}

TEST(keys_take_the_lowest_held_pad_button_below_thirty_one)
{
    M_Begin();
    M_Bind(BUTTONS_ACTION_shoot, "joy_button_0");
    M_OpenKeys();
    M_Digits(2, 59, 78);
    g_FakeHost.joystick_held[0] = 1u << 31;
    g_FakeHost.gamepad_held[0] = 1u << GAMEPAD_DPAD_UP;
    M_Tick(0);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    g_FakeHost.joystick_held[0] |= 1u << 5;
    g_FakeHost.gamepad_held[0] |= 1u << GAMEPAD_WEST;
    M_Tick(0);
    M_CheckButton(0, 2);
    Menu_Select(MENU_CURSOR_PRIMARY, 5);
    g_FakeHost.gamepad_held[0] = 0;
    M_Tick(0);
    M_CheckButton(0, 2);
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    M_End();
}
