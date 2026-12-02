#include "tests/test.h"
#include "th04/input.h"

TEST(diagonals_use_th04_bits_without_normalizing_directions)
{
    INPUT_SAMPLE sample = { .up_right = true };
    CHECK_EQ_INT(Input_Sense(&sample).actions, 0x0200);
    sample.up_right = false;
    sample.down_left = true;
    CHECK_EQ_INT(Input_Sense(&sample).actions, 0x0400);
    sample.up = sample.down = sample.left = sample.right = true;
    CHECK_EQ_INT(Input_Sense(&sample).actions, 0x040f);
    sample.up_left = sample.up_right = sample.down_right = true;
    CHECK_EQ_INT(Input_Sense(&sample).actions, 0x0f0f);
}

TEST(action_latch_accumulates_but_focus_is_a_fresh_sample)
{
    INPUT_SAMPLE sample = { .shot = true, .focus = true };
    INPUT_FRAME latch;
    Input_Reset(&latch, &sample);
    CHECK_EQ_INT(latch.actions, GAME_KEY_SHOT);
    CHECK(latch.focus);
    sample.shot = sample.focus = false;
    sample.bomb = sample.q = true;
    Input_Accumulate(&latch, &sample);
    CHECK_EQ_INT(latch.actions, 0x4030);
    CHECK(!latch.focus);
    sample.bomb = sample.q = false;
    Input_Reset(&latch, &sample);
    CHECK_EQ_INT(latch.actions, 0);
    CHECK(!latch.focus);
}

TEST(native_controls_keep_original_shot_bomb_quit_and_diagonal_domains)
{
    const INPUT_SAMPLE sample = {
        .space = true,
        .bomb = true,
        .cancel = true,
        .ok = true,
        .q = true,
        .pad_up = true,
        .pad_right = true,
    };
    const INPUT_FRAME sensed = Input_Sense(&sample);
    CHECK_EQ_INT(sensed.actions, 0x7039);
    CHECK_EQ_INT(sensed.actions & GAME_KEY_UP_RIGHT, 0);
    CHECK_EQ_INT(g_InputSchema.players, 1);
    CHECK_EQ_INT(g_InputSchema.size, sizeof(INPUT_SAMPLE));
    CHECK_EQ_INT(g_InputSchema.clock_count, 2);
}
