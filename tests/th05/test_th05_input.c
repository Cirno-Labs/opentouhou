#include "tests/test.h"
#include "th05/input.h"
#include "th05/wait.h"

TEST(diagonals_use_th05_bits_without_normalizing_directions)
{
    INPUT_SAMPLE sample = { .up_right = true };
    CHECK_EQ_INT(Input_Sense(&sample), 0x0200);
    sample.up_right = false;
    sample.down_left = true;
    CHECK_EQ_INT(Input_Sense(&sample), 0x0400);
    sample.up = sample.down = sample.left = sample.right = true;
    CHECK_EQ_INT(Input_Sense(&sample), 0x040f);
    sample.up_left = sample.up_right = sample.down_right = true;
    CHECK_EQ_INT(Input_Sense(&sample), 0x0f0f);
}

TEST(action_latch_accumulates_but_focus_is_a_fresh_sample)
{
    INPUT_SAMPLE sample = { .shot = true, .focus = true };
    Input_KeepSample(&sample);
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_SHOT);
    CHECK(g_Input->focus);
    sample.shot = sample.focus = false;
    sample.bomb = sample.q = true;
    Input_Accumulate(&sample);
    CHECK_EQ_INT(g_Input->actions, 0x4030);
    CHECK(!g_Input->focus);
    sample.bomb = sample.q = false;
    Input_KeepSample(&sample);
    CHECK_EQ_INT(g_Input->actions, 0);
    CHECK(!g_Input->focus);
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
    const uint16_t sensed = Input_Sense(&sample);
    CHECK_EQ_INT(sensed, 0x7039);
    CHECK_EQ_INT(sensed & GAME_KEY_UP_RIGHT, 0);
    CHECK_EQ_INT(g_InputSchema.players, 1);
    CHECK_EQ_INT(g_InputSchema.size, sizeof(INPUT_SAMPLE));
    CHECK_EQ_INT(g_InputSchema.clock_count, 3);
}

TEST(key_wait_spins_while_held_then_senses_after_each_edge)
{
    Wait_BeginApplication();
    Wait_BeginProgram();
    const INPUT_SAMPLE held = { .shot = true, .frame_microseconds = 1 };
    INPUT_KEY_WAIT wait;
    Input_BeginKeyFrames(&wait, &held);
    Input_StartKeyWait(&wait, false);
    // The spin sees the frame's keys only after its VSync came.
    const INPUT_SAMPLE idle = { .frame_microseconds = 2 };
    Input_TrackKeyFrame(&wait, &idle);
    CHECK(!Input_StepKeyWait(&wait, &idle, false));
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_SHOT);
    Wait_VSync();
    CHECK(!Input_StepKeyWait(&wait, &idle, false));
    CHECK(wait.pressing);
    // No sense before the next edge, then a press ends the wait.
    const INPUT_SAMPLE ok = { .ok = true, .frame_microseconds = 3 };
    Input_TrackKeyFrame(&wait, &ok);
    CHECK(!Input_StepKeyWait(&wait, &ok, false));
    CHECK_EQ_INT(g_Input->actions, 0);
    const uint16_t count1 = g_WaitVSync->count1;
    Wait_VSync();
    CHECK(Input_StepKeyWait(&wait, &ok, false));
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_OK);
    CHECK_EQ_INT(g_WaitVSync->count1, count1 + 1);
}

TEST(key_wait_spin_can_see_a_frame_that_was_sensed)
{
    Wait_BeginApplication();
    Wait_BeginProgram();
    const INPUT_SAMPLE idle = { .frame_microseconds = 1 };
    const INPUT_SAMPLE ok = { .ok = true, .frame_microseconds = 2 };
    for (int sensed = 0; sensed < 2; sensed++) {
        INPUT_KEY_WAIT wait;
        Input_BeginKeyFrames(&wait, &idle);
        Input_StartKeyWait(&wait, true);
        Wait_VSync();
        Input_TrackKeyFrame(&wait, &ok);
        CHECK(Input_StepKeyWait(&wait, &ok, sensed != 0));
        Input_StartKeyWait(&wait, false);
        CHECK(!Input_StepKeyWait(&wait, &ok, sensed != 0));
        // The frame's VSync has not come yet: only a sensed frame shows its
        // keys; otherwise the spin sees the frame before.
        CHECK_EQ_INT(g_Input->actions, sensed != 0 ? GAME_KEY_OK : 0);
    }
}
