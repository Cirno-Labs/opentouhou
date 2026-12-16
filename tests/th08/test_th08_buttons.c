#include "tests/host_fake.h"
#include "tests/test.h"
#include "th08/buttons.h"
#include "th08/settings.h"

#include "core/base/utils.h"

#include <stdint.h>
#include <string.h>

// Sets the shoot_focuses setting.
static void M_SetShootFocuses(const bool shoot_focuses)
{
    SETTINGS settings = *g_Settings;
    settings.shoot_focuses = shoot_focuses;
    Settings_Set(&settings);
}

static void M_Update(const bool shoot_focuses)
{
    M_SetShootFocuses(shoot_focuses);
    Buttons_Update();
}

static void M_Merge(const bool shoot_focuses)
{
    M_SetShootFocuses(shoot_focuses);
    Buttons_Merge();
}

typedef struct {
    size_t offset;
    uint16_t bit;
} BIT_CASE;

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
        { offsetof(BUTTONS_SAMPLE, snapshot), 0x800 },
        { offsetof(BUTTONS_SAMPLE, confirm), 0x1000 },
        { offsetof(BUTTONS_SAMPLE, cheat), 0x2000 },
        { offsetof(BUTTONS_SAMPLE, retry), 0x4000 },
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

// The INI keys follow this order.
TEST(schema_keeps_the_action_order)
{
    CHECK_EQ_INT(g_InputSchema.count, 16);
    CHECK_EQ_INT(BUTTONS_ACTION_shoot, 0);
    CHECK_EQ_INT(BUTTONS_ACTION_focus, 2);
    CHECK_EQ_INT(BUTTONS_ACTION_confirm, 12);
    CHECK_EQ_INT(BUTTONS_ACTION_cheat, 13);
    CHECK_EQ_INT(BUTTONS_ACTION_retry, 14);
    CHECK_EQ_INT(BUTTONS_ACTION_move, 15);
    CHECK_EQ_STR(g_InputSchema.actions[0].name, "shoot");
    CHECK_EQ_STR(g_InputSchema.actions[2].name, "focus");
    CHECK_EQ_STR(g_InputSchema.actions[12].name, "confirm");
    CHECK_EQ_STR(g_InputSchema.actions[13].name, "cheat");
    CHECK_EQ_STR(g_InputSchema.actions[14].name, "retry");
    CHECK_EQ_STR(g_InputSchema.actions[15].name, "move");
    CHECK(g_InputSchema.actions[13].defaults[INPUT_DEVICE_JOYSTICK] == nullptr);
    CHECK_EQ_STR(
        g_InputSchema.actions[11].defaults[INPUT_DEVICE_KEYBOARD], "home, p");
    CHECK_EQ_STR(
        g_InputSchema.actions[2].defaults[INPUT_DEVICE_KEYBOARD],
        "left_shift, right_shift");
}

TEST(from_word_leaves_the_stick_at_zero)
{
    const BUTTONS_SAMPLE input = Buttons_DecodeWord(0x7fff);
    CHECK_EQ_INT(input.move_x, 0);
    CHECK_EQ_INT(input.move_y, 0);
}

TEST(update_reports_pressed_on_the_first_calc_down)
{
    Buttons_Clear();
    const BUTTONS_SAMPLE input = { .shoot = true };
    Buttons_Latch(&input);
    M_Update(false);
    CHECK((g_Buttons->word & BUTTONS_MASK_shoot) != 0);
    CHECK(Buttons_IsPressed(BUTTONS_MASK_shoot));
    CHECK(Buttons_IsRepeated(BUTTONS_MASK_shoot));
    CHECK_EQ_INT(g_Buttons->held_frames, 0);

    Buttons_Latch(&input);
    M_Update(false);
    CHECK((g_Buttons->word & BUTTONS_MASK_shoot) != 0);
    CHECK(!Buttons_IsPressed(BUTTONS_MASK_shoot));
    CHECK_EQ_INT(g_Buttons->held_frames, 1);
}

TEST(update_repeats_every_8_calcs_once_held_30)
{
    Buttons_Clear();
    const BUTTONS_SAMPLE input = { .shoot = true };
    for (int calc = 0; calc <= 73; calc++) {
        Buttons_Latch(&input);
        M_Update(false);
        const bool should_repeat = calc == 0 || calc == 33 || calc == 41
            || calc == 49 || calc == 57 || calc == 65 || calc == 73;
        CHECK_EQ_INT(Buttons_IsRepeated(BUTTONS_MASK_shoot), should_repeat);
    }
    CHECK_EQ_INT(g_Buttons->held_frames, 33);
}

TEST(clear_keeps_held_frames_and_counts_as_pressed_next)
{
    Buttons_Clear();
    const BUTTONS_SAMPLE input = { .shoot = true };
    for (int calc = 0; calc < 5; calc++) {
        Buttons_Latch(&input);
        M_Update(false);
    }
    const int32_t held_frames = g_Buttons->held_frames;
    Buttons_Clear();
    CHECK_EQ_INT(g_Buttons->held_frames, held_frames);
    CHECK((g_Buttons->word & BUTTONS_MASK_shoot) == 0);
    CHECK_EQ_INT(g_Buttons->word, 0);

    Buttons_Latch(&input);
    M_Update(false);
    CHECK(Buttons_IsPressed(BUTTONS_MASK_shoot));
}

TEST(load_reads_once_per_calc_from_cleared_buttons)
{
    Buttons_Clear();
    const BUTTONS_SAMPLE input = { .shoot = true };
    for (int calc = 0; calc < 5; calc++) {
        Buttons_Latch(&input);
        M_Update(false);
    }
    M_SetShootFocuses(false);
    Buttons_Load(1);
    CHECK(Buttons_IsPressed(BUTTONS_MASK_shoot));
    CHECK_EQ_INT(g_Buttons->held_frames, 0);

    Buttons_Load(83);
    CHECK(!Buttons_IsPressed(BUTTONS_MASK_shoot));
    CHECK(!Buttons_IsRepeated(BUTTONS_MASK_shoot));
    CHECK_EQ_INT(g_Buttons->held_frames, 34);
}

TEST(pressed_or_repeated_counts_a_held_bit_on_a_repeat)
{
    Buttons_Clear();
    const BUTTONS_SAMPLE input = { .up = true };
    int32_t count = 0;
    for (int calc = 0; calc <= 33; calc++) {
        Buttons_Latch(&input);
        M_Update(false);
        if (Buttons_IsRepeated(0x10)) {
            count++;
        }
        CHECK(!Buttons_IsRepeated(0x20));
    }
    CHECK_EQ_INT(count, 2);
}

TEST(play_sets_the_play_word_and_leaves_the_live_word)
{
    Buttons_Clear();
    const BUTTONS_SAMPLE live = Buttons_DecodeWord(0x1008);
    Buttons_Latch(&live);
    M_Update(false);
    Buttons_Play(0x11);
    Buttons_Play(0x13);
    CHECK_EQ_INT(g_Buttons->play_word, 0x13);
    CHECK_EQ_INT(g_Buttons->previous_play_word, 0x11);
    CHECK_EQ_INT(g_Buttons->word, 0x1008);
    CHECK_EQ_INT(g_Buttons->held_frames, 0);
}

TEST(play_repeats_every_8_calcs_once_the_play_word_holds_30)
{
    Buttons_Clear();
    Buttons_ClearPlay();
    Buttons_Play(0x1);
    for (int calc = 0; calc <= 73; calc++) {
        Buttons_Play(0x1);
        const bool should_repeat = calc == 32 || calc == 40 || calc == 48
            || calc == 56 || calc == 64 || calc == 72;
        CHECK_EQ_INT(g_Buttons->repeat, should_repeat);
    }
    CHECK_EQ_INT(g_Buttons->held_frames, 34);
    Buttons_Play(0x2);
    CHECK(!g_Buttons->repeat);
    CHECK_EQ_INT(g_Buttons->held_frames, 0);
}

TEST(merge_adds_bits_and_keeps_the_previous_word_and_repeat)
{
    Buttons_Clear();
    const BUTTONS_SAMPLE shoot = { .shoot = true };
    for (int calc = 0; calc <= 33; calc++) {
        Buttons_Latch(&shoot);
        M_Update(false);
    }
    CHECK(g_Buttons->repeat);
    const int32_t held_frames = g_Buttons->held_frames;

    const BUTTONS_SAMPLE bomb = { .bomb = true };
    Buttons_Latch(&bomb);
    M_Merge(false);
    CHECK_EQ_INT(g_Buttons->word, 0x3);
    CHECK_EQ_INT(g_Buttons->previous_word, 0x1);
    CHECK_EQ_INT(g_Buttons->held_frames, held_frames);
    CHECK(g_Buttons->repeat);
    CHECK((g_Buttons->word & BUTTONS_MASK_shoot) != 0);
    CHECK(Buttons_IsPressed(BUTTONS_MASK_bomb));
    CHECK(!Buttons_IsPressed(BUTTONS_MASK_shoot));
    CHECK(Buttons_IsRepeated(BUTTONS_MASK_shoot));
}

TEST(merge_keeps_what_was_pressed_on_the_dropped_calc)
{
    Buttons_Clear();
    const BUTTONS_SAMPLE shoot = { .shoot = true };
    Buttons_Latch(&shoot);
    M_Update(false);
    Buttons_Latch(&shoot);
    M_Merge(false);
    CHECK_EQ_INT(g_Buttons->previous_word, 0);
    CHECK(Buttons_IsPressed(BUTTONS_MASK_shoot));
    CHECK(Buttons_IsPressed(0x1));
}

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_NoInput;

// Holds or releases the shoot of the device kind, and of the input that
// the host merges from every device.
static const BUTTONS_SAMPLE *M_PadShoot(
    const INPUT_DEVICE device, const bool held)
{
    FakeHost_Reset();
    for (int32_t other = 0; other < INPUT_DEVICE_COUNT; other++) {
        FakeHost_SetDeviceInput(
            (INPUT_DEVICE)other, &m_NoInput, sizeof(m_NoInput));
    }
    const BUTTONS_SAMPLE *const input = held ? &m_Shoot : &m_NoInput;
    FakeHost_SetDeviceInput(device, input, sizeof(*input));
    return input;
}

static void M_HoldPadShoot(const int32_t calcs)
{
    for (int32_t i = 0; i < calcs; i++) {
        Buttons_Latch(M_PadShoot(INPUT_DEVICE_GAMEPAD, true));
        M_Update(true);
    }
}

// Clears the buttons and the shoot count.
static void M_ResetButtons(void)
{
    for (int32_t i = 0; i < 2; i++) {
        Buttons_Latch(M_PadShoot(INPUT_DEVICE_GAMEPAD, false));
        M_Update(true);
    }
    Buttons_Clear();
}

TEST(pad_shoot_focuses_from_the_10th_held_calc)
{
    M_ResetButtons();
    for (int32_t calc = 1; calc <= 12; calc++) {
        M_HoldPadShoot(1);
        CHECK_EQ_INT((g_Buttons->word & BUTTONS_MASK_focus) != 0, calc >= 10);
        CHECK((g_Buttons->word & BUTTONS_MASK_shoot) != 0);
    }
    CHECK_EQ_INT(g_Buttons->shot_held_frames, 12);
}

TEST(pad_shoot_count_stops_at_20)
{
    M_ResetButtons();
    M_HoldPadShoot(25);
    CHECK_EQ_INT(g_Buttons->shot_held_frames, 20);
}

TEST(release_above_10_takes_10_off_and_focuses_that_calc)
{
    M_ResetButtons();
    M_HoldPadShoot(20);
    const BUTTONS_SAMPLE *const released =
        M_PadShoot(INPUT_DEVICE_GAMEPAD, false);
    Buttons_Latch(released);
    M_Update(true);
    CHECK_EQ_INT(g_Buttons->shot_held_frames, 10);
    CHECK((g_Buttons->word & BUTTONS_MASK_focus) != 0);
    CHECK((g_Buttons->word & BUTTONS_MASK_shoot) == 0);

    Buttons_Latch(released);
    M_Update(true);
    CHECK_EQ_INT(g_Buttons->shot_held_frames, 0);
    CHECK((g_Buttons->word & BUTTONS_MASK_focus) == 0);
}

TEST(release_at_10_or_below_resets_without_focus)
{
    M_ResetButtons();
    M_HoldPadShoot(10);
    CHECK((g_Buttons->word & BUTTONS_MASK_focus) != 0);
    Buttons_Latch(M_PadShoot(INPUT_DEVICE_GAMEPAD, false));
    M_Update(true);
    CHECK_EQ_INT(g_Buttons->shot_held_frames, 0);
    CHECK((g_Buttons->word & BUTTONS_MASK_focus) == 0);
}

TEST(joystick_shoot_counts_like_the_gamepad)
{
    M_ResetButtons();
    for (int32_t calc = 1; calc <= 15; calc++) {
        Buttons_Latch(M_PadShoot(INPUT_DEVICE_JOYSTICK, true));
        M_Update(true);
        CHECK_EQ_INT((g_Buttons->word & BUTTONS_MASK_focus) != 0, calc >= 10);
    }
    Buttons_Latch(M_PadShoot(INPUT_DEVICE_JOYSTICK, false));
    M_Update(true);
    CHECK_EQ_INT(g_Buttons->shot_held_frames, 5);
    CHECK((g_Buttons->word & BUTTONS_MASK_focus) != 0);
}

TEST(keyboard_shoot_never_focuses)
{
    M_ResetButtons();
    for (int32_t calc = 0; calc < 30; calc++) {
        Buttons_Latch(M_PadShoot(INPUT_DEVICE_KEYBOARD, true));
        M_Update(true);
        CHECK((g_Buttons->word & BUTTONS_MASK_focus) == 0);
    }
    CHECK_EQ_INT(g_Buttons->shot_held_frames, 0);
}

TEST(focus_button_focuses_at_once_while_pad_shoot_is_held)
{
    M_ResetButtons();
    M_PadShoot(INPUT_DEVICE_GAMEPAD, true);
    const BUTTONS_SAMPLE input = { .shoot = true, .focus = true };
    Buttons_Latch(&input);
    M_Update(true);
    CHECK((g_Buttons->word & BUTTONS_MASK_focus) != 0);
    CHECK_EQ_INT(g_Buttons->shot_held_frames, 1);
}

TEST(setting_off_gives_the_input_focus_and_no_count)
{
    M_ResetButtons();
    for (int32_t calc = 0; calc < 15; calc++) {
        Buttons_Latch(M_PadShoot(INPUT_DEVICE_GAMEPAD, true));
        M_Update(false);
        CHECK((g_Buttons->word & BUTTONS_MASK_focus) == 0);
    }
    CHECK_EQ_INT(g_Buttons->shot_held_frames, 0);

    const BUTTONS_SAMPLE focus = { .focus = true };
    Buttons_Latch(&focus);
    M_Update(false);
    CHECK((g_Buttons->word & BUTTONS_MASK_focus) != 0);
}

TEST(merge_steps_the_shoot_count)
{
    M_ResetButtons();
    M_HoldPadShoot(9);
    CHECK((g_Buttons->word & BUTTONS_MASK_focus) == 0);
    Buttons_Latch(M_PadShoot(INPUT_DEVICE_GAMEPAD, true));
    M_Merge(true);
    CHECK_EQ_INT(g_Buttons->shot_held_frames, 10);
    CHECK((g_Buttons->word & BUTTONS_MASK_focus) != 0);
}

TEST(clear_keeps_the_shoot_count)
{
    M_ResetButtons();
    M_HoldPadShoot(15);
    Buttons_Clear();
    CHECK_EQ_INT(g_Buttons->shot_held_frames, 15);
    M_HoldPadShoot(1);
    CHECK((g_Buttons->word & BUTTONS_MASK_focus) != 0);
}
