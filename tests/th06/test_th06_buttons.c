#include "tests/shell_fake.h"
#include "tests/test.h"
#include "th06/buttons.h"

#include "core/base/utils.h"

#include <stdint.h>
#include <string.h>

typedef struct {
    size_t offset;
    uint16_t bit;
} BIT_CASE;

// Starts a test from cleared buttons without a shared focus binding, which
// Buttons_Clear keeps.
static void M_Clear(void)
{
    Buttons_Clear();
    Buttons_SetSharedFocus(false);
}

// Holds the buttons of word for count calcs in a row, so that held_frames
// ends at count - 1.
static void M_HoldFor(const uint16_t word, const int32_t count)
{
    const BUTTONS_SAMPLE held = Buttons_DecodeWord(word);
    for (int32_t i = 0; i < count; i++) {
        Buttons_Latch(&held);
        Buttons_Update();
    }
}

TEST(word_round_trips_each_bit)
{
    static const BIT_CASE cases[] = {
        { offsetof(BUTTONS_SAMPLE, shoot), 0x1 },
        { offsetof(BUTTONS_SAMPLE, bomb), 0x2 },
        { offsetof(BUTTONS_SAMPLE, focus), 0x4 },
        { offsetof(BUTTONS_SAMPLE, menu), 0x8 },
        { offsetof(BUTTONS_SAMPLE, up), 0x10 },
        { offsetof(BUTTONS_SAMPLE, down), 0x20 },
        { offsetof(BUTTONS_SAMPLE, left), 0x40 },
        { offsetof(BUTTONS_SAMPLE, right), 0x80 },
        { offsetof(BUTTONS_SAMPLE, skip), 0x100 },
        { offsetof(BUTTONS_SAMPLE, quit), 0x200 },
        { offsetof(BUTTONS_SAMPLE, unlock_end), 0x400 },
        { offsetof(BUTTONS_SAMPLE, unlock_start), 0x800 },
        { offsetof(BUTTONS_SAMPLE, confirm), 0x1000 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
        BUTTONS_SAMPLE input = {};
        *(bool *)((uint8_t *)&input + cases[i].offset) = true;
        const uint16_t word = Buttons_EncodeWord(&input);
        CHECK_EQ_INT(word, cases[i].bit);

        const BUTTONS_SAMPLE back = Buttons_DecodeWord(word);
        CHECK(*(const bool *)((const uint8_t *)&back + cases[i].offset));
        CHECK_EQ_INT(Buttons_EncodeWord(&back), cases[i].bit);
    }
}

// The INI keys and the pad configuration rows follow this order.
TEST(schema_keeps_the_action_order)
{
    CHECK_EQ_INT(g_InputSchema.count, 14);
    CHECK_EQ_INT(BUTTONS_ACTION_shoot, 0);
    CHECK_EQ_INT(BUTTONS_ACTION_focus, 2);
    CHECK_EQ_INT(BUTTONS_ACTION_skip, 8);
    CHECK_EQ_INT(BUTTONS_ACTION_confirm, 12);
    CHECK_EQ_INT(BUTTONS_ACTION_move, 13);
    CHECK_EQ_STR(g_InputSchema.actions[0].name, "shoot");
    CHECK_EQ_STR(g_InputSchema.actions[2].name, "focus");
    CHECK_EQ_STR(g_InputSchema.actions[8].name, "skip");
    CHECK_EQ_STR(g_InputSchema.actions[12].name, "confirm");
    CHECK_EQ_STR(g_InputSchema.actions[13].name, "move");
    CHECK_EQ_STR(
        g_InputSchema.actions[2].defaults[INPUT_DEVICE_KEYBOARD],
        "left_shift, right_shift");
    CHECK_EQ_STR(
        g_InputSchema.actions[8].defaults[INPUT_DEVICE_GAMEPAD], "north");
}

TEST(from_word_leaves_the_stick_at_zero)
{
    const BUTTONS_SAMPLE input = Buttons_DecodeWord(0x1fff);
    CHECK_EQ_INT(input.move_x, 0);
    CHECK_EQ_INT(input.move_y, 0);
}

TEST(update_reports_pressed_on_the_first_calc_down)
{
    M_Clear();
    BUTTONS_SAMPLE input = {};
    input.shoot = true;
    Buttons_Latch(&input);
    Buttons_Update();
    CHECK(g_Buttons->held.shoot);
    CHECK(g_Buttons->pressed.shoot);
    CHECK(g_Buttons->repeated.shoot);
    CHECK_EQ_INT(g_Buttons->held_frames, 0);

    Buttons_Latch(&input);
    Buttons_Update();
    CHECK(g_Buttons->held.shoot);
    CHECK(!g_Buttons->pressed.shoot);
    CHECK_EQ_INT(g_Buttons->held_frames, 1);
}

TEST(update_releases_and_presses_again)
{
    M_Clear();
    BUTTONS_SAMPLE down = {};
    down.shoot = true;
    const BUTTONS_SAMPLE up = {};
    Buttons_Latch(&down);
    Buttons_Update();
    Buttons_Latch(&up);
    Buttons_Update();
    CHECK(!g_Buttons->held.shoot);
    CHECK(!g_Buttons->pressed.shoot);
    Buttons_Latch(&down);
    Buttons_Update();
    CHECK(g_Buttons->pressed.shoot);
}

TEST(update_repeats_every_8_calcs_once_held_30)
{
    M_Clear();
    BUTTONS_SAMPLE input = {};
    input.shoot = true;
    for (int calc = 0; calc <= 73; calc++) {
        Buttons_Latch(&input);
        Buttons_Update();
        const bool should_repeat = calc == 0 || calc == 33 || calc == 41
            || calc == 49 || calc == 57 || calc == 65 || calc == 73;
        CHECK_EQ_INT(g_Buttons->repeated.shoot, should_repeat);
    }
    CHECK_EQ_INT(g_Buttons->held_frames, 33);
}

TEST(update_caps_held_frames_at_30_once_repeating)
{
    M_Clear();
    BUTTONS_SAMPLE input = {};
    input.shoot = true;
    for (int calc = 0; calc < 60; calc++) {
        Buttons_Latch(&input);
        Buttons_Update();
    }
    CHECK(g_Buttons->held_frames >= 30);
    CHECK(g_Buttons->held_frames <= 38);
}

TEST(clear_keeps_held_frames_and_counts_as_pressed_next)
{
    M_Clear();
    BUTTONS_SAMPLE input = {};
    input.shoot = true;
    for (int calc = 0; calc < 5; calc++) {
        Buttons_Latch(&input);
        Buttons_Update();
    }
    const int32_t held_frames = g_Buttons->held_frames;
    Buttons_Clear();
    CHECK_EQ_INT(g_Buttons->held_frames, held_frames);
    CHECK(!g_Buttons->held.shoot);
    CHECK_EQ_INT(g_Buttons->word, 0);

    Buttons_Latch(&input);
    Buttons_Update();
    CHECK(g_Buttons->pressed.shoot);
}

TEST(replay_uses_the_saved_previous_word_after_live_input)
{
    M_Clear();
    M_HoldFor(1, 32);
    const BUTTONS_SAMPLE live = { .menu = true };
    Buttons_Latch(&live);
    Buttons_Update();
    CHECK_EQ_INT(g_Buttons->previous_word, 1);
    CHECK_EQ_INT(g_Buttons->held_frames, 0);
    Buttons_Play(1);
    CHECK_EQ_INT(g_Buttons->previous_word, 1);
    CHECK_EQ_INT(g_Buttons->word, 9);
    CHECK(g_Buttons->pressed.menu);
    CHECK(!g_Buttons->pressed.shoot);
}

TEST(replay_updates_the_repeat_counter_against_the_same_snapshot)
{
    M_Clear();
    M_HoldFor(1, 32);
    const BUTTONS_SAMPLE input = { .shoot = true };
    Buttons_Latch(&input);
    Buttons_Update();
    CHECK_EQ_INT(g_Buttons->held_frames, 32);
    CHECK(!g_Buttons->repeated.shoot);
    Buttons_Play(1);
    CHECK_EQ_INT(g_Buttons->held_frames, 33);
    CHECK(g_Buttons->repeated.shoot);
    CHECK(!g_Buttons->pressed.shoot);
}

TEST(masked_press_counts_partial_release_while_another_bit_stays_down)
{
    M_Clear();
    M_HoldFor(3, 1);
    const BUTTONS_SAMPLE input = { .shoot = true };
    Buttons_Latch(&input);
    Buttons_Update();
    CHECK(Buttons_IsPressed(3));
    CHECK(!Buttons_IsPressed(1));
    CHECK(!Buttons_IsPressed(2));
    CHECK(!g_Buttons->pressed.shoot);
    Buttons_Clear();
    CHECK_EQ_INT(g_Buttons->previous_word, 0);
}

TEST(pressed_or_repeated_counts_a_partial_release)
{
    M_Clear();
    M_HoldFor(0x1001, 1);
    const BUTTONS_SAMPLE input = { .confirm = true };
    Buttons_Latch(&input);
    Buttons_Update();
    CHECK(Buttons_IsRepeated(0x1001));
    CHECK(!Buttons_IsRepeated(0x1000));
}

TEST(pressed_or_repeated_counts_a_held_bit_on_a_repeat)
{
    M_Clear();
    const BUTTONS_SAMPLE input = { .up = true };
    int32_t count = 0;
    for (int calc = 0; calc <= 33; calc++) {
        Buttons_Latch(&input);
        Buttons_Update();
        if (Buttons_IsRepeated(0x10)) {
            count++;
        }
        CHECK(!Buttons_IsRepeated(0x20));
    }
    CHECK_EQ_INT(count, 2);
}

static void M_SetDevice(const INPUT_DEVICE device, const BUTTONS_SAMPLE input)
{
    FakeShell_SetDeviceInput(device, &input, sizeof(input));
}

// Resets the fake shell with no device down.
static void M_Reset(void)
{
    FakeShell_Reset();
    M_SetDevice(INPUT_DEVICE_KEYBOARD, (BUTTONS_SAMPLE) {});
    M_SetDevice(INPUT_DEVICE_GAMEPAD, (BUTTONS_SAMPLE) {});
    M_SetDevice(INPUT_DEVICE_JOYSTICK, (BUTTONS_SAMPLE) {});
}

static void M_HoldPadShoot(const bool held)
{
    M_SetDevice(INPUT_DEVICE_GAMEPAD, (BUTTONS_SAMPLE) { .shoot = held });
    const BUTTONS_SAMPLE input = { .shoot = held, .focus = held };
    Buttons_Latch(&input);
    Buttons_Update();
}

// Counts the pad's shoot as held for frames calcs in a row, from none.
static void M_HoldPadShootFor(const int32_t frames)
{
    M_HoldPadShoot(false);
    M_HoldPadShoot(false);
    for (int32_t i = 0; i < frames; i++) {
        M_HoldPadShoot(true);
    }
    M_SetDevice(INPUT_DEVICE_GAMEPAD, (BUTTONS_SAMPLE) {});
}

// Clears the buttons, the shared focus and the shoot count.
static void M_ResetButtons(void)
{
    Buttons_SetSharedFocus(true);
    M_HoldPadShootFor(0);
    Buttons_SetSharedFocus(false);
    Buttons_Clear();
}

static void M_Bind(const size_t action, const char *const name)
{
    INPUT_BINDING *const binding =
        &g_FakeShell.bindings[action][g_FakeShell.binding_counts[action]++];
    CHECK(Input_BindingFromName(name, binding));
}

TEST(shared_pad_shoot_focuses_from_the_8th_calc)
{
    M_Reset();
    M_ResetButtons();
    Buttons_SetSharedFocus(true);
    for (int calc = 1; calc <= 7; calc++) {
        M_HoldPadShoot(true);
        CHECK(g_Buttons->held.shoot);
        CHECK(!g_Buttons->held.focus);
    }
    M_HoldPadShoot(true);
    CHECK(g_Buttons->held.focus);
}

TEST(shared_pad_shoot_counts_up_to_16)
{
    M_Reset();
    M_ResetButtons();
    Buttons_SetSharedFocus(true);
    for (int calc = 0; calc < 20; calc++) {
        M_HoldPadShoot(true);
    }
    CHECK_EQ_INT(g_Buttons->shot_held_frames, 16);
}

TEST(shared_pad_release_above_8_takes_8_off_without_focus)
{
    M_Reset();
    M_ResetButtons();
    Buttons_SetSharedFocus(true);
    M_HoldPadShootFor(16);
    M_HoldPadShoot(false);
    CHECK(!g_Buttons->held.focus);
    CHECK_EQ_INT(g_Buttons->shot_held_frames, 8);
    M_HoldPadShoot(false);
    CHECK_EQ_INT(g_Buttons->shot_held_frames, 0);
}

TEST(shared_pad_quick_repress_focuses_at_once)
{
    M_Reset();
    M_ResetButtons();
    Buttons_SetSharedFocus(true);
    M_HoldPadShootFor(16);
    M_HoldPadShoot(false);
    M_HoldPadShoot(true);
    CHECK(g_Buttons->held.focus);
    CHECK_EQ_INT(g_Buttons->shot_held_frames, 9);
}

TEST(shared_joystick_shoot_counts_like_the_gamepad)
{
    M_Reset();
    M_ResetButtons();
    Buttons_SetSharedFocus(true);
    M_HoldPadShootFor(7);
    M_SetDevice(INPUT_DEVICE_JOYSTICK, (BUTTONS_SAMPLE) { .shoot = true });
    const BUTTONS_SAMPLE input = { .shoot = true, .focus = true };
    Buttons_Latch(&input);
    Buttons_Update();
    CHECK(g_Buttons->held.focus);
}

TEST(shared_keyboard_focus_is_immediate)
{
    M_Reset();
    M_ResetButtons();
    Buttons_SetSharedFocus(true);
    M_SetDevice(INPUT_DEVICE_KEYBOARD, (BUTTONS_SAMPLE) { .focus = true });
    const BUTTONS_SAMPLE input = { .focus = true };
    Buttons_Latch(&input);
    Buttons_Update();
    CHECK(g_Buttons->held.focus);
}

TEST(unshared_focus_is_the_inputs)
{
    M_Reset();
    M_ResetButtons();
    M_HoldPadShoot(true);
    CHECK(g_Buttons->held.focus);
    CHECK_EQ_INT(g_Buttons->shot_held_frames, 0);
}

TEST(read_shared_focus_finds_a_pad_binding_of_shoot_and_focus)
{
    FakeShell_Reset();
    M_Bind(BUTTONS_ACTION_shoot, "z");
    M_Bind(BUTTONS_ACTION_shoot, "joy_button_3");
    M_Bind(BUTTONS_ACTION_focus, "z");
    Buttons_Clear();
    Buttons_SetSharedFocus(true);
    Buttons_ReadSharedFocus();
    CHECK(!g_Buttons->shared_focus);
    M_Bind(BUTTONS_ACTION_focus, "joy_button_3");
    Buttons_ReadSharedFocus();
    CHECK(g_Buttons->shared_focus);
    FakeShell_Reset();
}
