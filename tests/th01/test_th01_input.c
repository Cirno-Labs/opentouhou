#include "tests/input_backend_fake.h"
#include "tests/test.h"
#include "th01/input.h"

#include "core/base/memory.h"

static INPUT_BINDING M_Binding(const char *const name)
{
    INPUT_BINDING result = {};
    CHECK(Input_BindingFromName(name, &result));
    return result;
}

// Presses shot, then strike, once each in a fresh bomb window.
static void M_PressEachOnce(void)
{
    GameInput_OpenBombWindow();
    GameInput_SenseGame(&(INPUT_SAMPLE) { .shot = true }, false);
    GameInput_SenseGame(&(INPUT_SAMPLE) {}, false);
    GameInput_SenseGame(&(INPUT_SAMPLE) { .strike = true }, false);
    GameInput_SenseGame(&(INPUT_SAMPLE) {}, false);
}

static void M_DoubleTapPair(void)
{
    const INPUT_SAMPLE pressed = {
        .shot = true,
        .strike = true,
    };
    GameInput_SenseGame(&pressed, false);
    GameInput_SenseGame(&(INPUT_SAMPLE) {}, false);
    GameInput_SenseGame(&pressed, false);
}

TEST(schema_keeps_arrow_and_keypad_sources_separate)
{
    INPUT_STATE *const input = Input_Create(&g_InputSchema, &g_HeapAllocator);
    INPUT_SAMPLE raw;
    FakeInput_SetKey(0x52, true);
    Input_Update(input, &raw);
    CHECK(raw.up);
    CHECK(!raw.keypad_up);
    FakeInput_SetKey(0x60, true);
    FakeInput_SetKey(0x52, false);
    FakeInput_SetKey(0x1d, true);
    FakeInput_SetKey(0x28, true);
    Input_Update(input, &raw);
    CHECK(!raw.up);
    CHECK(raw.keypad_up && raw.shot && raw.ok);
    CHECK(!raw.strike && !raw.cancel);
    Input_Destroy(input);
}

TEST(schema_reads_pad_and_joystick_actions)
{
    INPUT_STATE *const input = Input_Create(&g_InputSchema, &g_HeapAllocator);
    INPUT_SAMPLE raw;
    FakeInput_Connect(1, INPUT_DEVICE_GAMEPAD, "pad", "01");
    FakeInput_SetButton(1, 0, true);
    FakeInput_SetAxis(1, 0, -1.0f);
    Input_Update(input, &raw);
    CHECK(raw.shot && raw.left);
    CHECK(!raw.keypad_left);
    FakeInput_Disconnect(1);
    FakeInput_Connect(2, INPUT_DEVICE_JOYSTICK, "stick", "02");
    FakeInput_SetAxis(2, 1, 1.0f);
    FakeInput_SetButton(2, 1, true);
    Input_Update(input, &raw);
    CHECK(raw.down && raw.strike);
    CHECK(!raw.shot && !raw.left);
    Input_Destroy(input);
}

TEST(held_actions_do_not_reassert_consumed_flags)
{
    GameInput_Init();
    INPUT_SAMPLE raw = { .shot = true, .strike = true, .ok = true };
    CHECK(!GameInput_SenseGame(&raw, false));
    CHECK(g_GameInput->shot && g_GameInput->strike && g_GameInput->ok);
    GameInput_Consume(GAME_INPUT_PRESS_SHOT);
    GameInput_Consume(GAME_INPUT_PRESS_STRIKE);
    GameInput_Consume(GAME_INPUT_PRESS_OK);
    GameInput_SenseGame(&raw, false);
    CHECK(!g_GameInput->shot && !g_GameInput->strike && !g_GameInput->ok);
    raw = (INPUT_SAMPLE) {};
    GameInput_SenseGame(&raw, false);
    raw.shot = true;
    GameInput_SenseGame(&raw, false);
    CHECK(g_GameInput->shot);
    CHECK(!g_GameInput->strike && !g_GameInput->ok);
}

TEST(changing_an_alias_reasserts_a_consumed_direction)
{
    GameInput_Init();
    INPUT_SAMPLE raw = {
        .up = true,
        .left = true,
        .down = true,
        .right = true,
    };
    GameInput_SenseGame(&raw, false);
    CHECK(g_GameInput->up && g_GameInput->down);
    CHECK_EQ_INT(g_GameInput->horizontal, GAME_INPUT_BOTH);
    GameInput_Consume(GAME_INPUT_PRESS_UP);
    GameInput_Consume(GAME_INPUT_PRESS_DOWN);
    GameInput_Consume(GAME_INPUT_PRESS_HORIZONTAL);
    GameInput_SenseGame(&raw, false);
    CHECK(!g_GameInput->up && !g_GameInput->down);
    CHECK_EQ_INT(g_GameInput->horizontal, GAME_INPUT_NONE);
    raw.keypad_up = raw.keypad_down = true;
    raw.keypad_left = raw.keypad_right = true;
    GameInput_SenseGame(&raw, false);
    CHECK(g_GameInput->up && g_GameInput->down);
    CHECK_EQ_INT(g_GameInput->horizontal, GAME_INPUT_BOTH);
    GameInput_Consume(GAME_INPUT_PRESS_UP);
    GameInput_Consume(GAME_INPUT_PRESS_HORIZONTAL);
    raw.up = raw.left = raw.down = raw.right = false;
    GameInput_SenseGame(&raw, false);
    CHECK(g_GameInput->up && g_GameInput->down);
    CHECK_EQ_INT(g_GameInput->horizontal, GAME_INPUT_BOTH);
    GameInput_SenseGame(&(INPUT_SAMPLE) {}, false);
    CHECK(!g_GameInput->up && !g_GameInput->down);
    CHECK_EQ_INT(g_GameInput->horizontal, GAME_INPUT_NONE);
}

TEST(bomb_needs_two_presses_of_both_buttons)
{
    GameInput_Init();
    GameInput_OpenBombWindow();
    M_DoubleTapPair();
    CHECK(g_GameInput->bomb);
    CHECK_EQ_INT(g_GameInput->shot_presses, 0);
    CHECK_EQ_INT(g_GameInput->strike_presses, 0);
    CHECK_EQ_INT(g_GameInput->bomb_frame, 0);
    GameInput_SenseGame(&(INPUT_SAMPLE) {}, false);
    CHECK(g_GameInput->bomb);
    GameInput_ResetGame();
    CHECK(!g_GameInput->bomb);
}

TEST(only_one_button_double_tapped_does_not_bomb)
{
    GameInput_Init();
    for (int32_t i = 0; i < 3; i++) {
        GameInput_SenseGame(&(INPUT_SAMPLE) { .shot = true }, false);
        GameInput_SenseGame(&(INPUT_SAMPLE) {}, false);
    }
    CHECK_EQ_INT(g_GameInput->shot_presses, 3);
    CHECK_EQ_INT(g_GameInput->strike_presses, 0);
    CHECK(!g_GameInput->bomb);
}

TEST(bomb_window_boundary_and_simultaneous_order_match)
{
    GameInput_Init();
    M_PressEachOnce();
    GameInput_DisableBomb(19);
    GameInput_SenseGame(
        &(INPUT_SAMPLE) {
            .shot = true,
            .strike = true,
        },
        false);
    CHECK(g_GameInput->bomb);
    GameInput_Init();
    M_PressEachOnce();
    GameInput_DisableBomb(20);
    GameInput_SenseGame(
        &(INPUT_SAMPLE) {
            .shot = true,
            .strike = true,
        },
        false);
    CHECK(!g_GameInput->bomb);
    CHECK_EQ_INT(g_GameInput->shot_presses, 1);
    CHECK_EQ_INT(g_GameInput->strike_presses, 1);
    CHECK_EQ_INT(g_GameInput->bomb_frame, 0);
    GameInput_Init();
    GameInput_OpenBombWindow();
    for (int32_t i = 0; i < 5; i++) {
        GameInput_SenseGame(&(INPUT_SAMPLE) { .shot = true }, false);
        GameInput_SenseGame(&(INPUT_SAMPLE) {}, false);
    }
    CHECK_EQ_INT(g_GameInput->shot_presses, 5);
    GameInput_DisableBomb(20);
    GameInput_SenseGame(
        &(INPUT_SAMPLE) {
            .strike = true,
        },
        false);
    CHECK_EQ_INT(g_GameInput->shot_presses, 0);
    CHECK_EQ_INT(g_GameInput->strike_presses, 1);
}

TEST(sensing_does_not_age_the_window_and_advancement_wraps)
{
    GameInput_Init();
    GameInput_DisableBomb(19);
    for (int32_t i = 0; i < 100; i++) {
        GameInput_SenseGame(&(INPUT_SAMPLE) {}, false);
    }
    CHECK_EQ_INT(g_GameInput->bomb_frame, 19);
    GameInput_AdvanceBombFrame();
    CHECK_EQ_INT(g_GameInput->bomb_frame, 20);
    GameInput_DisableBomb(INT16_MAX);
    GameInput_AdvanceBombFrame();
    CHECK_EQ_INT(g_GameInput->bomb_frame, INT16_MIN);
    for (int32_t i = 0; i < UINT8_MAX; i++) {
        GameInput_SenseGame(&(INPUT_SAMPLE) { .shot = true }, false);
        GameInput_SenseGame(&(INPUT_SAMPLE) {}, false);
    }
    CHECK_EQ_INT(g_GameInput->shot_presses, UINT8_MAX);
    GameInput_SenseGame(&(INPUT_SAMPLE) { .shot = true }, false);
    CHECK_EQ_INT(g_GameInput->shot_presses, 0);
}

TEST(opposing_directions_and_held_shot_trigger_a_persistent_bomb)
{
    GameInput_Init();
    const INPUT_SAMPLE raw = { .left = true, .right = true, .shot = true };
    GameInput_SenseGame(&raw, false);
    CHECK(g_GameInput->bomb);
    GameInput_Consume(GAME_INPUT_PRESS_BOMB);
    GameInput_SenseGame(&raw, false);
    CHECK(g_GameInput->bomb);
    GameInput_Consume(GAME_INPUT_PRESS_BOMB);
    GameInput_Consume(GAME_INPUT_PRESS_SHOT);
    GameInput_SenseGame(&raw, false);
    CHECK(!g_GameInput->bomb);
}

TEST(pause_precedes_return_and_uses_the_consumed_shot_flag)
{
    GameInput_Init();
    INPUT_SAMPLE raw = { .cancel = true, .ok = true, .shot = true };
    CHECK(GameInput_SenseGame(&raw, false));
    CHECK(g_GameInput->paused && g_GameInput->ok);
    CHECK(!GameInput_SenseGame(&raw, false));
    CHECK(g_GameInput->paused);
    raw.ok = false;
    GameInput_SenseGame(&raw, false);
    GameInput_Consume(GAME_INPUT_PRESS_SHOT);
    raw.ok = true;
    CHECK(!GameInput_SenseGame(&raw, false));
    raw.cancel = false;
    GameInput_SenseGame(&raw, false);
    raw.cancel = true;
    GameInput_SenseGame(&raw, false);
    CHECK(!g_GameInput->paused);
}

TEST(game_reset_keeps_bomb_frame_and_debug_key_history)
{
    GameInput_Init();
    GameInput_SenseGame(
        &(INPUT_SAMPLE) { .left = true, .right = true, .shot = true }, false);
    GameInput_SenseGame(&(INPUT_SAMPLE) {}, false);
    GameInput_SenseGame(
        &(INPUT_SAMPLE) {
            .shot = true,
            .strike = true,
            .cancel = true,
            .memory_enter = true,
            .memory_leave = true,
        },
        true);
    GameInput_DisableBomb(17);
    CHECK(g_GameInput->bomb && g_GameInput->paused);
    CHECK(g_GameInput->shot && g_GameInput->strike);
    CHECK_EQ_INT(g_GameInput->shot_presses, 1);
    CHECK_EQ_INT(g_GameInput->strike_presses, 1);
    CHECK(g_GameInput->memory_enter && g_GameInput->memory_leave);
    GameInput_ResetGame();
    CHECK(!g_GameInput->previous.shot);
    CHECK(!g_GameInput->bomb);
    CHECK_EQ_INT(g_GameInput->shot_presses, 0);
    CHECK_EQ_INT(g_GameInput->strike_presses, 0);
    CHECK(!g_GameInput->shot && !g_GameInput->strike && !g_GameInput->paused);
    CHECK(!g_GameInput->memory_enter && !g_GameInput->memory_leave);
    CHECK(
        g_GameInput->previous.memory_enter
        && g_GameInput->previous.memory_leave);
    CHECK_EQ_INT(g_GameInput->bomb_frame, 17);
    GameInput_SenseGame(&(INPUT_SAMPLE) { .shot = true }, false);
    CHECK(g_GameInput->shot);
}

TEST(menu_reset_keeps_held_history_and_other_flags)
{
    GameInput_Init();
    INPUT_SAMPLE raw = {
        .left = true,
        .shot = true,
        .ok = true,
        .up = true,
        .strike = true,
    };
    GameInput_SenseGame(&raw, false);
    GameInput_ResetMenu();
    CHECK(!g_GameInput->shot && !g_GameInput->ok);
    CHECK_EQ_INT(g_GameInput->horizontal, GAME_INPUT_NONE);
    CHECK(g_GameInput->up && g_GameInput->strike);
    GameInput_SenseGame(&raw, false);
    CHECK(!g_GameInput->shot && !g_GameInput->ok);
    CHECK_EQ_INT(g_GameInput->horizontal, GAME_INPUT_NONE);
    raw.keypad_left = true;
    GameInput_SenseGame(&raw, false);
    CHECK_EQ_INT(g_GameInput->horizontal, GAME_INPUT_LEFT);
}

TEST(debug_history_survives_reset_and_is_ignored_outside_debug)
{
    GameInput_Init();
    INPUT_SAMPLE raw = { .memory_enter = true, .memory_leave = true };
    GameInput_SenseGame(&raw, false);
    CHECK(!g_GameInput->memory_enter && !g_GameInput->previous.memory_enter);
    GameInput_SenseGame(&raw, true);
    CHECK(g_GameInput->memory_enter && g_GameInput->memory_leave);
    GameInput_ResetGame();
    GameInput_SenseGame(&raw, true);
    CHECK(!g_GameInput->memory_enter && !g_GameInput->memory_leave);
    GameInput_SenseGame(&(INPUT_SAMPLE) {}, true);
    GameInput_SenseGame(&raw, true);
    CHECK(g_GameInput->memory_enter && g_GameInput->memory_leave);
}

TEST(menu_keys_join_the_keypad_and_keep_confirm_and_cancel)
{
    const INPUT_SAMPLE arrows = {
        .up = true,
        .keypad_down = true,
        .keypad_left = true,
        .right = true,
    };
    CHECK_EQ_INT(
        GameInput_SenseMenu(&arrows),
        GAME_KEY_UP | GAME_KEY_DOWN | GAME_KEY_LEFT | GAME_KEY_RIGHT);
    const INPUT_SAMPLE buttons = {
        .shot = true,
        .ok = true,
        .cancel = true,
        .strike = true,
    };
    CHECK_EQ_INT(
        GameInput_SenseMenu(&buttons),
        GAME_KEY_SHOT | GAME_KEY_OK | GAME_KEY_CANCEL);
    CHECK_EQ_INT(GameInput_SenseMenu(&(INPUT_SAMPLE) {}), 0);
}

TEST(intro_latches_unbound_keys_and_keeps_pending_presses)
{
    bool pending = false;
    INPUT_BINDING key = M_Binding("a");
    GameInput_LatchIntro(&pending, &(INPUT_SAMPLE) {}, &key);
    CHECK(pending);
    GameInput_LatchIntro(&pending, &(INPUT_SAMPLE) {}, nullptr);
    CHECK(pending);
    pending = false;
    key = M_Binding("f1");
    GameInput_LatchIntro(&pending, &(INPUT_SAMPLE) {}, &key);
    CHECK(pending);
    pending = false;
    key = M_Binding("ctrl+z");
    GameInput_LatchIntro(&pending, &(INPUT_SAMPLE) {}, &key);
    CHECK(pending);
    pending = false;
    GameInput_LatchIntro(
        &pending,
        &(INPUT_SAMPLE) {
            .strike = true,
        },
        nullptr);
    CHECK(pending);
}

TEST(intro_ignores_modifier_and_lock_only_presses)
{
    static const uint16_t codes[] = {
        0,    0x39, 0x47, 0x53, 0xe0, 0xe1,  0xe2,
        0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0x100, 0x101,
    };
    for (size_t i = 0; i < sizeof(codes) / sizeof(*codes); i++) {
        bool pending = false;
        const INPUT_BINDING key = {
            .device = INPUT_DEVICE_KEYBOARD,
            .count = 1,
            .codes = { codes[i] },
        };
        GameInput_LatchIntro(&pending, &(INPUT_SAMPLE) {}, &key);
        CHECK(!pending);
    }
    bool pending = false;
    INPUT_BINDING invalid = {
        .device = INPUT_DEVICE_GAMEPAD,
        .count = 1,
        .codes = { 4 },
    };
    GameInput_LatchIntro(&pending, &(INPUT_SAMPLE) {}, &invalid);
    CHECK(!pending);
    invalid = (INPUT_BINDING) {
        .device = INPUT_DEVICE_KEYBOARD,
        .count = INPUT_CHORD_MAX + 1,
    };
    GameInput_LatchIntro(&pending, &(INPUT_SAMPLE) {}, &invalid);
    CHECK(!pending);
}
