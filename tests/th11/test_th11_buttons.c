#include "tests/host_fake.h"
#include "tests/test.h"
#include "th11/buttons.h"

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
    uint32_t bit;
} BIT_CASE;

static const BIT_CASE m_BitCases[] = {
    { offsetof(BUTTONS_SAMPLE, shoot), 0x1 },
    { offsetof(BUTTONS_SAMPLE, bomb), 0x2 },
    { offsetof(BUTTONS_SAMPLE, focus), 0x8 },
    { offsetof(BUTTONS_SAMPLE, menu), 0x100 },
    { offsetof(BUTTONS_SAMPLE, up), 0x10 },
    { offsetof(BUTTONS_SAMPLE, down), 0x20 },
    { offsetof(BUTTONS_SAMPLE, left), 0x40 },
    { offsetof(BUTTONS_SAMPLE, right), 0x80 },
    { offsetof(BUTTONS_SAMPLE, skip), 0x200 },
    { offsetof(BUTTONS_SAMPLE, quit), 0x10000 },
    { offsetof(BUTTONS_SAMPLE, unlock_end), 0x20000 },
    { offsetof(BUTTONS_SAMPLE, snapshot), 0x40000 },
    { offsetof(BUTTONS_SAMPLE, confirm), 0x80000 },
    { offsetof(BUTTONS_SAMPLE, cheat), 0x100000 },
    { offsetof(BUTTONS_SAMPLE, retry), 0x200000 },
    { offsetof(BUTTONS_SAMPLE, cycle_window_size), 0x800000 },
};

TEST(word_has_each_button_at_its_bit)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_BitCases); i++) {
        M_Release();
        BUTTONS_SAMPLE input = {};
        *(bool *)((uint8_t *)&input + m_BitCases[i].offset) = true;
        M_Update(input);
        CHECK_EQ_INT(g_Buttons->word, m_BitCases[i].bit);
        CHECK_EQ_INT(Buttons_EncodeWord(&input), m_BitCases[i].bit);
        const BUTTONS_SAMPLE back = Buttons_DecodeWord(m_BitCases[i].bit);
        CHECK(*(const bool *)((const uint8_t *)&back + m_BitCases[i].offset));
        CHECK_EQ_INT(Buttons_EncodeWord(&back), m_BitCases[i].bit);
    }
}

// The INI keys follow this order, in one section.
TEST(schema_keeps_the_action_order_for_one_player)
{
    CHECK_EQ_INT(g_InputSchema.clock_count, 2);
    CHECK_EQ_INT(g_InputSchema.clocks[1].role, INPUT_CLOCK_HOST_ORIGIN);
    CHECK_EQ_INT(
        g_InputSchema.clocks[1].offset,
        offsetof(BUTTONS_SAMPLE, origin_microseconds));
    CHECK_EQ_INT(g_InputSchema.clocks[0].role, INPUT_CLOCK_FRAME);
    CHECK_EQ_INT(
        g_InputSchema.clocks[0].offset,
        offsetof(BUTTONS_SAMPLE, frame_microseconds));
    CHECK_EQ_INT(g_InputSchema.players, 1);
    CHECK_EQ_INT(g_InputSchema.count, 26);
    CHECK_EQ_INT(BUTTONS_ACTION_shoot, 0);
    CHECK_EQ_INT(BUTTONS_ACTION_retry, 14);
    CHECK_EQ_INT(BUTTONS_ACTION_cycle_window_size, 15);
    CHECK_EQ_INT(BUTTONS_ACTION_move, 16);
    CHECK_EQ_STR(g_InputSchema.actions[0].name, "shoot");
    CHECK_EQ_STR(g_InputSchema.actions[15].name, "cycle_window_size");
    CHECK_EQ_STR(
        g_InputSchema.actions[15].defaults[INPUT_DEVICE_KEYBOARD], "f10");
    CHECK_EQ_STR(g_InputSchema.actions[16].name, "move");
    CHECK_EQ_STR(
        g_InputSchema.actions[3].defaults[INPUT_DEVICE_JOYSTICK],
        "joy_button_3");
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
        uint32_t should = 0;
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

TEST(held_mask_starts_at_eight_frames_and_includes_high_bits)
{
    M_Release();
    const BUTTONS_SAMPLE input = { .cycle_window_size = true, .focus = true };
    const uint32_t mask = BUTTONS_MASK_cycle_window_size | BUTTONS_MASK_focus;
    for (int32_t calc = 1; calc <= 34; calc++) {
        M_Update(input);
        CHECK_EQ_INT(g_Buttons->held, calc >= 8 ? mask : 0);
        const bool repeat = calc == 26 || calc == 34;
        CHECK_EQ_INT(g_Buttons->repeated, repeat ? mask : 0);
    }
    CHECK_EQ_INT(g_Buttons->held_frames[23], 18);
    M_Release();
    CHECK_EQ_INT(g_Buttons->held, 0);
    CHECK_EQ_INT(g_Buttons->held_frames[23], 0);
}

TEST(gameplay_sampling_keeps_only_the_low_word)
{
    M_Release();
    Buttons_ClearPlay();
    const BUTTONS_SAMPLE input = {
        .shoot = true,
        .focus = true,
        .menu = true,
        .skip = true,
        .retry = true,
        .cycle_window_size = true,
    };
    M_Update(input);
    Buttons_TakeLive(false);
    CHECK_EQ_INT(g_PlayButtons->word, 0x709);
    CHECK_EQ_INT(g_PlayButtons->pressed, 0x709);
    CHECK_EQ_INT(g_Buttons->word, 0xa00309);
    Buttons_Play(0x0408, 0x0400, 0x0001);
    CHECK_EQ_INT(g_PlayButtons->previous_word, 0x709);
    CHECK_EQ_INT(g_PlayButtons->word, 0x0408);
    CHECK_EQ_INT(g_PlayButtons->pressed, 0x0400);
    CHECK_EQ_INT(g_PlayButtons->released, 0x0001);
    Buttons_ClearPlay();
    CHECK_EQ_INT(g_PlayButtons->word, 0);
    CHECK_EQ_INT(g_PlayButtons->pressed, 0);
    CHECK_EQ_INT(g_PlayButtons->released, 0);
}

TEST(held_digits_remain_separate_from_physical_edges_and_repeats)
{
    Buttons_Latch(&(BUTTONS_SAMPLE) { .digit_7 = true, .digit_3 = true });
    Buttons_Update();
    CHECK_EQ_INT(Buttons_GetDigit(), 3);
    CHECK_EQ_INT(g_Buttons->word, 0);
    for (int32_t i = 0; i < 30; i++) {
        Buttons_Update();
    }
    CHECK_EQ_INT(Buttons_GetDigit(), 3);
    CHECK_EQ_INT(g_Buttons->repeated, 0);
    Buttons_Latch(&(BUTTONS_SAMPLE) { .digit_9 = true });
    CHECK_EQ_INT(Buttons_GetDigit(), 9);
    Buttons_Latch(&(BUTTONS_SAMPLE) {});
    CHECK_EQ_INT(Buttons_GetDigit(), 0);
}

TEST(gameplay_manual_chord_uses_prior_replay_hold_counts)
{
    M_Release();
    Buttons_ClearPlay();
    for (int32_t i = 0; i < 7; i++) {
        M_Update((BUTTONS_SAMPLE) { .shoot = true, .focus = true });
        Buttons_TakeLive(false);
        CHECK_EQ_INT(g_PlayButtons->word, i < 5 ? 0x409 : 9);
        CHECK_EQ_INT(g_Buttons->word, 9);
    }
    CHECK_EQ_INT(g_PlayButtons->held_frames[0], 7);
    CHECK_EQ_INT(g_PlayButtons->held_frames[10], 0);
    Buttons_ClearPlay();
    for (int32_t i = 0; i < 5; i++) {
        Buttons_TakeLive(false);
    }
    M_Update((BUTTONS_SAMPLE) { .shoot = true });
    Buttons_TakeLive(false);
    M_Update((BUTTONS_SAMPLE) { .shoot = true, .focus = true });
    Buttons_TakeLive(false);
    CHECK_EQ_INT(g_PlayButtons->word, 9);
}

TEST(auto_focus_starts_at_eight_and_keeps_its_count_across_manual_mode)
{
    M_Release();
    Buttons_ClearPlay();
    M_Update((BUTTONS_SAMPLE) { .shoot = true });
    for (int32_t i = 1; i <= 8; i++) {
        Buttons_TakeLive(true);
        CHECK_EQ_INT(g_PlayButtons->word, i < 8 ? 1 : 9);
    }
    CHECK_EQ_INT(g_PlayButtons->pressed, 8);
    Buttons_TakeLive(false);
    CHECK_EQ_INT(g_PlayButtons->word, 1);
    Buttons_TakeLive(true);
    CHECK_EQ_INT(g_PlayButtons->word, 9);
    M_Update((BUTTONS_SAMPLE) { .focus = true });
    Buttons_TakeLive(true);
    CHECK_EQ_INT(g_PlayButtons->word, 0x408);
    M_Update((BUTTONS_SAMPLE) { .shoot = true });
    Buttons_TakeLive(true);
    CHECK_EQ_INT(g_PlayButtons->word, 1);
    Buttons_ClearPlay();
    Buttons_TakeLive(true);
    CHECK_EQ_INT(g_PlayButtons->word, 1);
}

TEST(clear_frame_retains_replay_history_repeat_and_held_state)
{
    Buttons_ClearPlay();
    M_Update((BUTTONS_SAMPLE) { .shoot = true });
    for (int32_t i = 0; i < 26; i++) {
        Buttons_TakeLive(false);
    }
    const BUTTONS before = *g_PlayButtons;
    Buttons_ClearPlayFrame();
    CHECK_EQ_INT(g_PlayButtons->word, 0);
    CHECK_EQ_INT(g_PlayButtons->previous_word, before.previous_word);
    CHECK_EQ_INT(g_PlayButtons->held_frames[0], before.held_frames[0]);
    CHECK_EQ_INT(g_PlayButtons->repeated, before.repeated);
    CHECK_EQ_INT(g_PlayButtons->held, before.held);
    Buttons_Play(8, 0x400, 0x800);
    CHECK_EQ_INT(g_PlayButtons->pressed, 0x400);
    CHECK_EQ_INT(g_PlayButtons->released, 0x800);
    CHECK_EQ_INT(g_PlayButtons->repeated, before.repeated);
    CHECK_EQ_INT(g_PlayButtons->held_frames[0], before.held_frames[0]);
}
