#include "tests/host_fake.h"
#include "tests/test.h"
#include "th095/buttons.h"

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
        { offsetof(BUTTONS_SAMPLE, aim), 0x1 },
        { offsetof(BUTTONS_SAMPLE, photo), 0x2 },
        { offsetof(BUTTONS_SAMPLE, menu), 0x8 },
        { offsetof(BUTTONS_SAMPLE, up), 0x10 },
        { offsetof(BUTTONS_SAMPLE, down), 0x20 },
        { offsetof(BUTTONS_SAMPLE, left), 0x40 },
        { offsetof(BUTTONS_SAMPLE, right), 0x80 },
        { offsetof(BUTTONS_SAMPLE, skip), 0x100 },
        { offsetof(BUTTONS_SAMPLE, quit), 0x200 },
        { offsetof(BUTTONS_SAMPLE, pick), 0x400 },
        { offsetof(BUTTONS_SAMPLE, snapshot), 0x800 },
        { offsetof(BUTTONS_SAMPLE, confirm), 0x1000 },
        { offsetof(BUTTONS_SAMPLE, lock), 0x8000 },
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

// focus is a second aim key that also sets a bit of its own.
TEST(focus_sets_aim_and_its_own_bit)
{
    M_Release();
    const BUTTONS_SAMPLE focus = { .focus = true };
    M_Update(focus);
    CHECK_EQ_INT(g_Buttons->word, BUTTONS_MASK_aim | BUTTONS_MASK_focus);
    CHECK(Buttons_IsPressed(BUTTONS_MASK_cancel));
    const BUTTONS_SAMPLE back = Buttons_DecodeWord(g_Buttons->word);
    CHECK(back.focus);
    CHECK(back.aim);
    CHECK_EQ_INT(Buttons_EncodeWord(&back), 0x5);
}

// The INI keys follow this order, in one section.
TEST(schema_keeps_the_action_order_for_one_player)
{
    CHECK_EQ_INT(g_InputSchema.players, 1);
    CHECK_EQ_INT(g_InputSchema.count, 15);
    CHECK_EQ_INT(BUTTONS_ACTION_aim, 0);
    CHECK_EQ_INT(BUTTONS_ACTION_lock, 13);
    CHECK_EQ_INT(BUTTONS_ACTION_move, 14);
    CHECK_EQ_STR(g_InputSchema.actions[0].name, "aim");
    CHECK_EQ_STR(g_InputSchema.actions[14].name, "move");
    CHECK_EQ_STR(
        g_InputSchema.actions[BUTTONS_ACTION_photo]
            .defaults[INPUT_DEVICE_JOYSTICK],
        "joy_button_0");
    CHECK_EQ_STR(
        g_InputSchema.actions[BUTTONS_ACTION_menu]
            .defaults[INPUT_DEVICE_JOYSTICK],
        "joy_button_2");
    CHECK_EQ_STR(
        g_InputSchema.actions[BUTTONS_ACTION_skip]
            .defaults[INPUT_DEVICE_JOYSTICK],
        "joy_button_1");
}

TEST(update_reports_pressed_and_released_once)
{
    M_Release();
    const BUTTONS_SAMPLE photo = { .photo = true };
    M_Update(photo);
    CHECK_EQ_INT(g_Buttons->pressed, BUTTONS_MASK_photo);
    CHECK(Buttons_IsPressed(BUTTONS_MASK_ok));
    M_Update(photo);
    CHECK_EQ_INT(g_Buttons->pressed, 0);
    CHECK(!Buttons_IsPressed(BUTTONS_MASK_photo));
    M_Update((BUTTONS_SAMPLE) {});
    CHECK_EQ_INT(g_Buttons->released, BUTTONS_MASK_photo);
    M_Update((BUTTONS_SAMPLE) {});
    CHECK_EQ_INT(g_Buttons->released, 0);
}

TEST(update_repeats_on_the_26th_calc_then_every_8)
{
    M_Release();
    const BUTTONS_SAMPLE photo = { .photo = true };
    for (int32_t calc = 1; calc <= 50; calc++) {
        M_Update(photo);
        const bool should_repeat =
            calc == 26 || calc == 34 || calc == 42 || calc == 50;
        CHECK_EQ_INT(g_Buttons->repeated == BUTTONS_MASK_photo, should_repeat);
        CHECK_EQ_INT(
            Buttons_IsRepeated(BUTTONS_MASK_photo), calc == 1 || should_repeat);
    }
    CHECK_EQ_INT(g_Buttons->held_frames[1], 18);
}

// Each button counts its own hold, so a second button pressed later
// repeats on its own 26th calc.
TEST(each_button_repeats_on_its_own_count)
{
    M_Release();
    const BUTTONS_SAMPLE down = { .down = true };
    const BUTTONS_SAMPLE both = { .down = true, .aim = true };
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
            should |= BUTTONS_MASK_aim;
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

TEST(take_live_steps_the_play_buttons)
{
    M_Release();
    Buttons_ClearPlay();
    M_Update((BUTTONS_SAMPLE) { .photo = true, .left = true });
    Buttons_TakeLive();
    CHECK_EQ_INT(g_PlayButtons->word, BUTTONS_MASK_photo | BUTTONS_MASK_left);
    CHECK_EQ_INT(
        g_PlayButtons->pressed, BUTTONS_MASK_photo | BUTTONS_MASK_left);
    M_Update((BUTTONS_SAMPLE) { .left = true });
    Buttons_TakeLive();
    CHECK_EQ_INT(g_PlayButtons->word, BUTTONS_MASK_left);
    CHECK_EQ_INT(g_PlayButtons->pressed, 0);
    CHECK_EQ_INT(g_PlayButtons->released, BUTTONS_MASK_photo);
}

TEST(play_sets_the_recorded_words)
{
    M_Release();
    Buttons_ClearPlay();
    Buttons_Play(BUTTONS_MASK_up, BUTTONS_MASK_up, BUTTONS_MASK_aim);
    CHECK_EQ_INT(g_PlayButtons->word, BUTTONS_MASK_up);
    CHECK_EQ_INT(g_PlayButtons->pressed, BUTTONS_MASK_up);
    CHECK_EQ_INT(g_PlayButtons->released, BUTTONS_MASK_aim);
    CHECK_EQ_INT(g_Buttons->word, 0);
    Buttons_ClearPlay();
    CHECK_EQ_INT(g_PlayButtons->word, 0);
}
