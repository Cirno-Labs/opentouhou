#include "tests/host_fake.h"
#include "tests/test.h"
#include "th10/buttons.h"

#include "core/base/utils.h"

#include <stdint.h>

static void M_Update(const BUTTONS_SAMPLE input)
{
    Buttons_Latch(&input);
    Buttons_Update();
}

// Releases every button, so that each test starts from no input.
static void M_Release(void)
{
    M_Update((BUTTONS_SAMPLE) {});
    M_Update((BUTTONS_SAMPLE) {});
}

typedef struct {
    size_t offset;
    uint16_t bit;
} BIT_CASE;

TEST(word_has_each_button_at_its_bit)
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
        M_Release();
        BUTTONS_SAMPLE input = {};
        *(bool *)((uint8_t *)&input + cases[i].offset) = true;
        M_Update(input);
        CHECK_EQ_INT(g_Buttons->word, cases[i].bit);
        CHECK_EQ_INT(Buttons_EncodeWord(&input), cases[i].bit);
        const BUTTONS_SAMPLE back = Buttons_DecodeWord(cases[i].bit);
        CHECK(*(const bool *)((const uint8_t *)&back + cases[i].offset));
        CHECK_EQ_INT(Buttons_EncodeWord(&back), cases[i].bit);
    }
}

// The INI keys follow this order, in one section.
TEST(schema_keeps_the_action_order_for_one_player)
{
    CHECK_EQ_INT(g_InputSchema.players, 1);
    CHECK_EQ_INT(g_InputSchema.count, 25);
    CHECK_EQ_INT(BUTTONS_ACTION_shoot, 0);
    CHECK_EQ_INT(BUTTONS_ACTION_retry, 14);
    CHECK_EQ_INT(BUTTONS_ACTION_move, 15);
    CHECK_EQ_STR(g_InputSchema.actions[0].name, "shoot");
    CHECK_EQ_STR(g_InputSchema.actions[15].name, "move");
    CHECK_EQ_STR(g_InputSchema.actions[16].name, "digit_1");
    CHECK_EQ_STR(
        g_InputSchema.actions[16].defaults[INPUT_DEVICE_KEYBOARD], "1");
    CHECK_EQ_STR(g_InputSchema.actions[24].name, "digit_9");
    CHECK_EQ_STR(
        g_InputSchema.actions[24].defaults[INPUT_DEVICE_KEYBOARD], "9");
    CHECK(g_InputSchema.actions[24].defaults[INPUT_DEVICE_GAMEPAD] == nullptr);
    CHECK_EQ_STR(
        g_InputSchema.actions[3].defaults[INPUT_DEVICE_JOYSTICK],
        "joy_button_3");
    CHECK_EQ_STR(
        g_InputSchema.actions[8].defaults[INPUT_DEVICE_JOYSTICK],
        "joy_button_4");
}

TEST(update_reports_pressed_and_released_once)
{
    M_Release();
    const BUTTONS_SAMPLE shoot = { .shoot = true };
    M_Update(shoot);
    CHECK_EQ_INT(g_Buttons->pressed, BUTTONS_MASK_shoot);
    CHECK(Buttons_IsPressed(BUTTONS_MASK_ok));
    M_Update(shoot);
    CHECK_EQ_INT(g_Buttons->pressed, 0);
    CHECK(!Buttons_IsPressed(BUTTONS_MASK_shoot));
    M_Update((BUTTONS_SAMPLE) {});
    CHECK_EQ_INT(g_Buttons->released, BUTTONS_MASK_shoot);
    M_Update((BUTTONS_SAMPLE) {});
    CHECK_EQ_INT(g_Buttons->released, 0);
}

TEST(update_repeats_on_the_26th_calc_then_every_8)
{
    M_Release();
    const BUTTONS_SAMPLE bomb = { .bomb = true };
    for (int32_t calc = 1; calc <= 50; calc++) {
        M_Update(bomb);
        const bool should_repeat =
            calc == 26 || calc == 34 || calc == 42 || calc == 50;
        CHECK_EQ_INT(g_Buttons->repeated == BUTTONS_MASK_bomb, should_repeat);
        CHECK_EQ_INT(
            Buttons_IsRepeated(BUTTONS_MASK_bomb), calc == 1 || should_repeat);
    }
    CHECK_EQ_INT(g_Buttons->held_frames[1], 18);
}

// Each button counts its own hold, so a second button pressed later
// repeats on its own 26th calc.
TEST(each_button_repeats_on_its_own_count)
{
    M_Release();
    const BUTTONS_SAMPLE down = { .down = true };
    const BUTTONS_SAMPLE both = { .down = true, .shoot = true };
    for (int32_t calc = 0; calc < 10; calc++) {
        M_Update(down);
    }
    for (int32_t calc = 11; calc <= 36; calc++) {
        M_Update(both);
        uint16_t should = 0;
        if (calc == 26 || calc == 34) {
            should |= BUTTONS_MASK_down;
        }
        if (calc == 36) {
            should |= BUTTONS_MASK_shoot;
        }
        CHECK_EQ_INT(g_Buttons->repeated, should);
    }
}

TEST(release_resets_the_held_count)
{
    M_Release();
    const BUTTONS_SAMPLE left = { .left = true };
    for (int32_t calc = 0; calc < 10; calc++) {
        M_Update(left);
    }
    CHECK_EQ_INT(g_Buttons->held_frames[6], 10);
    M_Update((BUTTONS_SAMPLE) {});
    CHECK_EQ_INT(g_Buttons->held_frames[6], 0);
}

TEST(get_digit_gives_the_lowest_digit_held)
{
    Buttons_Latch(&(BUTTONS_SAMPLE) {});
    CHECK_EQ_INT(Buttons_GetDigit(), 0);
    Buttons_Latch(&(BUTTONS_SAMPLE) { .digit_9 = true });
    CHECK_EQ_INT(Buttons_GetDigit(), 9);
    Buttons_Latch(&(BUTTONS_SAMPLE) { .digit_4 = true, .digit_6 = true });
    CHECK_EQ_INT(Buttons_GetDigit(), 4);
    CHECK_EQ_INT(Buttons_EncodeWord(&(BUTTONS_SAMPLE) { .digit_1 = true }), 0);
    Buttons_Latch(&(BUTTONS_SAMPLE) {});
}

TEST(latch_key_press_keeps_a_keyboard_chords_trigger)
{
    const INPUT_BINDING chord = {
        .device = INPUT_DEVICE_KEYBOARD,
        .count = 2,
        .codes = { 0xe1, 0x0c },
    };
    Buttons_LatchKeyPress(&chord);
    CHECK_EQ_INT(Buttons_GetKeyPress(), 0x0c);
    const INPUT_BINDING pad = {
        .device = INPUT_DEVICE_JOYSTICK,
        .count = 1,
        .codes = { 1 },
    };
    Buttons_LatchKeyPress(&pad);
    CHECK_EQ_INT(Buttons_GetKeyPress(), 0);
    Buttons_LatchKeyPress(&chord);
    Buttons_LatchKeyPress(nullptr);
    CHECK_EQ_INT(Buttons_GetKeyPress(), 0);
}
