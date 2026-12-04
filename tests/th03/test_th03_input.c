#include "tests/test.h"
#include "th03/input.h"

#include "core/input.h"

TEST(keyboard_groups_and_diagonal_bits_are_independent)
{
    INPUT_SAMPLE samples[2] = {};
    samples[0].up = true;
    samples[0].left = true;
    samples[0].p1_down = true;
    samples[0].p1_up_left = true;
    samples[0].p2_down_right = true;
    samples[0].shot = true;
    samples[0].p2_shot = true;
    Input_Sense(samples);
    const INPUT_FRAME frame = *g_Input;
    CHECK_EQ_INT(frame.single, 0x825);
    CHECK_EQ_INT(frame.players[0], 0x122);
    CHECK_EQ_INT(frame.players[1], 0x820);
}

TEST(controller_slots_and_contradictory_directions_are_preserved)
{
    INPUT_SAMPLE samples[2] = {};
    samples[0].pad_up = samples[0].pad_down = true;
    samples[0].pad_left = samples[0].pad_right = true;
    samples[1].pad_left = samples[1].bomb = true;
    samples[0].cancel = true;
    Input_Sense(samples);
    const INPUT_FRAME frame = *g_Input;
    CHECK_EQ_INT(frame.players[0], 15);
    CHECK_EQ_INT(frame.players[1], 0x14);
    CHECK_EQ_INT(frame.single, 0x1000);
    CHECK_EQ_INT(g_InputSchema.players, 2);
    CHECK_EQ_INT(g_InputSchema.count, INPUT_MAX_ACTIONS);
    CHECK_EQ_INT(g_InputSchema.clock_count, 2);
}

TEST(default_bindings_parse_for_both_slots)
{
    INPUT_STATE *const input = Input_Create(&g_InputSchema, &g_HeapAllocator);
    CHECK(input != nullptr);
    Input_Destroy(input);
}

TEST(p1_movement_does_not_leak_into_single_or_p2)
{
    INPUT_SAMPLE samples[2] = {};
    samples[0].p1_down_left = true;
    samples[0].p2_up_right = true;
    Input_Sense(samples);
    const INPUT_FRAME frame = *g_Input;
    CHECK_EQ_INT(frame.single, 0x400);
    CHECK_EQ_INT(frame.players[0], 0x200);
    CHECK_EQ_INT(frame.players[1], 0x400);
    CHECK_EQ_INT(frame.single | frame.players[0], 0x600);
}

TEST(interface_input_keeps_p1_in_single)
{
    const INPUT_FRAME frame = { .single = 0x1000, .players = { 0x20, 0x10 } };
    Input_Keep(&frame, true);
    CHECK_EQ_INT(Input_GetKept().single, 0x1020);
    CHECK_EQ_INT(Input_GetKept().players[1], 0x10);
    Input_Keep(&frame, false);
    CHECK_EQ_INT(Input_GetKept().single, 0x1000);
    Input_ClearSingle();
    CHECK_EQ_INT(Input_GetKept().single, 0);
    CHECK_EQ_INT(Input_GetKept().players[0], 0x20);
    Input_Reset();
    CHECK_EQ_INT(Input_GetKept().players[0], 0);
}
