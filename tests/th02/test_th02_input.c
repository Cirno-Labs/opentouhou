#include "tests/test.h"
#include "th02/input.h"

#include <string.h>

TEST(sensing_keeps_contradictions_and_keypad_diagonal_flags)
{
    INPUT_SAMPLE sample = { .up = true,
                            .down = true,
                            .left = true,
                            .right = true,
                            .up_left = true,
                            .down_right = true };
    CHECK_EQ_INT(Input_Sense(&sample), 0x900f);
    sample = (INPUT_SAMPLE) { .space = true, .q = true, .cancel = true };
    CHECK_EQ_INT(Input_Sense(&sample), 0x0150);
    sample.shot = true;
    CHECK_EQ_INT(Input_Sense(&sample), 0x0150);
    CHECK_EQ_INT(Input_Sense(&(INPUT_SAMPLE) {}), 0);
}

TEST(wait_keys_preserve_the_original_narrow_group_selection)
{
    INPUT_SAMPLE sample = {
        .up = true, .down_left = true, .space = true, .q = true
    };
    CHECK(!Input_HasWaitKey(&sample));
    sample.extra_group_3 = true;
    CHECK(Input_HasWaitKey(&sample));
    CHECK_EQ_INT(Input_Sense(&sample), 0x4111);
    CHECK(Input_HasWaitKey(&(INPUT_SAMPLE) { .shot = true }));
    CHECK(Input_HasWaitKey(&(INPUT_SAMPLE) { .bomb = true }));
    CHECK(Input_HasWaitKey(&(INPUT_SAMPLE) { .ok = true }));
    CHECK(Input_HasWaitKey(&(INPUT_SAMPLE) { .cancel = true }));
    CHECK(Input_HasWaitKey(&(INPUT_SAMPLE) { .extra_group_0 = true }));
    CHECK(Input_HasWaitKey(&(INPUT_SAMPLE) { .extra_group_5 = true }));
}

TEST(logo_accepts_arrows_and_wait_groups_but_ignores_the_keypad)
{
    INPUT_SAMPLE sample = { .keypad_up = true,
                            .keypad_down = true,
                            .keypad_left = true,
                            .keypad_right = true,
                            .up_left = true,
                            .down_right = true };
    CHECK_EQ_INT(Input_Sense(&sample), 0x900f);
    CHECK(!Input_HasLogoKey(&sample));
    CHECK(!Input_HasWaitKey(&sample));
    sample.up = true;
    CHECK(Input_HasLogoKey(&sample));
    CHECK(Input_HasLogoKey(&(INPUT_SAMPLE) { .q = true }));
    CHECK(Input_HasLogoKey(&(INPUT_SAMPLE) { .space = true }));
    CHECK(Input_HasLogoKey(&(INPUT_SAMPLE) { .extra_group_0 = true }));
    CHECK(Input_HasLogoKey(&(INPUT_SAMPLE) { .extra_group_3 = true }));
    CHECK(Input_HasLogoKey(&(INPUT_SAMPLE) { .extra_group_5 = true }));
    CHECK(!Input_HasLogoKey(&(INPUT_SAMPLE) {}));
}
