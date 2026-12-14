#include "tests/host_fake.h"
#include "tests/test.h"
#include "th09/buttons.h"

#include "core/base/utils.h"

#include <stdint.h>

// Latches p1 and p2 and updates every side, as a calc of the game does.
static void M_Update(const BUTTONS_SAMPLE p1, const BUTTONS_SAMPLE p2)
{
    const BUTTONS_SAMPLE input[BUTTONS_PLAYER_COUNT] = { p1, p2 };
    Buttons_Latch(input);
    for (SIDE_ID side = 0; side < SIDE_COUNT; side++) {
        Buttons_Update(side);
    }
}

// Releases every button, so that each test starts from no input.
static void M_Release(void)
{
    M_Update((BUTTONS_SAMPLE) {}, (BUTTONS_SAMPLE) {});
    M_Update((BUTTONS_SAMPLE) {}, (BUTTONS_SAMPLE) {});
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
        M_Update(input, (BUTTONS_SAMPLE) {});
        CHECK_EQ_INT(g_Buttons[SIDE_P1].word, cases[i].bit);
        CHECK_EQ_INT(Buttons_EncodeWord(&input), cases[i].bit);
        const BUTTONS_SAMPLE back = Buttons_DecodeWord(cases[i].bit);
        CHECK(*(const bool *)((const uint8_t *)&back + cases[i].offset));
        CHECK_EQ_INT(Buttons_EncodeWord(&back), cases[i].bit);
    }
}

// The INI keys follow this order, in a section per player.
TEST(schema_keeps_the_action_order_for_two_players)
{
    CHECK_EQ_INT(g_InputSchema.players, 2);
    CHECK_EQ_INT(g_InputSchema.count, 16);
    CHECK_EQ_INT(BUTTONS_ACTION_shoot, 0);
    CHECK_EQ_INT(BUTTONS_ACTION_retry, 14);
    CHECK_EQ_INT(BUTTONS_ACTION_move, 15);
    CHECK_EQ_STR(g_InputSchema.actions[0].name, "shoot");
    CHECK_EQ_STR(g_InputSchema.actions[15].name, "move");
    CHECK_EQ_STR(
        g_InputSchema.actions[2].defaults[INPUT_DEVICE_KEYBOARD],
        "left_shift, right_shift");
}

TEST(each_player_reads_its_own_sample)
{
    M_Release();
    M_Update(
        (BUTTONS_SAMPLE) { .shoot = true }, (BUTTONS_SAMPLE) { .up = true });
    CHECK_EQ_INT(g_Buttons[SIDE_P1].word, BUTTONS_MASK_shoot);
    CHECK_EQ_INT(g_Buttons[SIDE_P2].word, BUTTONS_MASK_up);
}

TEST(shared_input_reads_both_players)
{
    M_Release();
    M_Update(
        (BUTTONS_SAMPLE) { .shoot = true }, (BUTTONS_SAMPLE) { .up = true });
    CHECK_EQ_INT(
        g_Buttons[SIDE_SHARED].word, BUTTONS_MASK_shoot | BUTTONS_MASK_up);
}

TEST(joined_sides_read_both_players)
{
    M_Release();
    Buttons_SetJoined(true);
    M_Update(
        (BUTTONS_SAMPLE) { .shoot = true }, (BUTTONS_SAMPLE) { .up = true });
    const uint16_t both = BUTTONS_MASK_shoot | BUTTONS_MASK_up;
    CHECK_EQ_INT(g_Buttons[SIDE_P1].word, both);
    CHECK_EQ_INT(g_Buttons[SIDE_P2].word, both);
    CHECK_EQ_INT(Buttons_ReadLive(SIDE_P2), both);
    Buttons_SetJoined(false);
    CHECK_EQ_INT(Buttons_ReadLive(SIDE_P2), BUTTONS_MASK_up);
}

TEST(cleared_side_reads_nothing_until_its_update)
{
    M_Release();
    const BUTTONS_SAMPLE shoot = { .shoot = true };
    M_Update(shoot, shoot);
    Buttons_Clear(SIDE_P2);
    CHECK_EQ_INT(g_Buttons[SIDE_P2].word, 0);
    CHECK_EQ_INT(Buttons_ReadLive(SIDE_P2), 0);
    CHECK_EQ_INT(Buttons_ReadLive(SIDE_P1), BUTTONS_MASK_shoot);
    M_Update(shoot, shoot);
    CHECK_EQ_INT(g_Buttons[SIDE_P2].pressed, BUTTONS_MASK_shoot);
}

TEST(system_match_buttons_follow_the_system_input)
{
    M_Release();
    M_Update((BUTTONS_SAMPLE) { .shoot = true }, (BUTTONS_SAMPLE) {});
    CHECK_EQ_INT(g_SystemMatchButtons->word, BUTTONS_MASK_shoot);
    CHECK_EQ_INT(g_SystemMatchButtons->pressed, BUTTONS_MASK_shoot);
}

TEST(playback_steps_the_system_match_buttons_only)
{
    M_Release();
    Buttons_SetPlaying(true);
    M_Update((BUTTONS_SAMPLE) { .bomb = true }, (BUTTONS_SAMPLE) {});
    Buttons_Play(SIDE_SHARED, BUTTONS_MASK_skip);
    CHECK_EQ_INT(g_SystemMatchButtons->word, BUTTONS_MASK_skip);
    CHECK_EQ_INT(g_Buttons[SIDE_SHARED].word, BUTTONS_MASK_bomb);
    Buttons_SetPlaying(false);
}

TEST(update_reports_pressed_and_released_once)
{
    M_Release();
    const BUTTONS_SAMPLE shoot = { .shoot = true };
    M_Update(shoot, (BUTTONS_SAMPLE) {});
    CHECK_EQ_INT(g_Buttons[SIDE_P1].pressed, BUTTONS_MASK_shoot);
    CHECK_EQ_INT(g_Buttons[SIDE_P1].released, 0);
    CHECK(Buttons_IsPressed(SIDE_P1, BUTTONS_MASK_shoot));
    CHECK(Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_shoot));
    CHECK(!Buttons_IsPressed(SIDE_P2, BUTTONS_MASK_shoot));
    M_Update(shoot, (BUTTONS_SAMPLE) {});
    CHECK_EQ_INT(g_Buttons[SIDE_P1].pressed, 0);
    CHECK(!Buttons_IsPressed(SIDE_P1, BUTTONS_MASK_shoot));
    M_Update((BUTTONS_SAMPLE) {}, (BUTTONS_SAMPLE) {});
    CHECK_EQ_INT(g_Buttons[SIDE_P1].pressed, 0);
    CHECK_EQ_INT(g_Buttons[SIDE_P1].released, BUTTONS_MASK_shoot);
    M_Update((BUTTONS_SAMPLE) {}, (BUTTONS_SAMPLE) {});
    CHECK_EQ_INT(g_Buttons[SIDE_P1].released, 0);
}

TEST(update_repeats_on_the_26th_calc_then_every_8)
{
    M_Release();
    const BUTTONS_SAMPLE bomb = { .bomb = true };
    for (int32_t calc = 1; calc <= 50; calc++) {
        M_Update(bomb, (BUTTONS_SAMPLE) {});
        const bool should_repeat =
            calc == 26 || calc == 34 || calc == 42 || calc == 50;
        CHECK_EQ_INT(
            g_Buttons[SIDE_P1].repeated == BUTTONS_MASK_bomb, should_repeat);
        CHECK_EQ_INT(
            Buttons_IsRepeated(SIDE_P1, BUTTONS_MASK_bomb),
            calc == 1 || should_repeat);
    }
    CHECK_EQ_INT(g_Buttons[SIDE_P1].held_frames[1], 18);
}

TEST(release_resets_the_held_count)
{
    M_Release();
    const BUTTONS_SAMPLE left = { .left = true };
    for (int32_t calc = 0; calc < 10; calc++) {
        M_Update(left, (BUTTONS_SAMPLE) {});
    }
    CHECK_EQ_INT(g_Buttons[SIDE_P1].held_frames[6], 10);
    M_Update((BUTTONS_SAMPLE) {}, (BUTTONS_SAMPLE) {});
    CHECK_EQ_INT(g_Buttons[SIDE_P1].held_frames[6], 0);
}

TEST(playback_steps_p1_and_p2_on_the_played_word)
{
    M_Release();
    Buttons_SetPlaying(true);
    const BUTTONS_SAMPLE shoot = { .shoot = true };
    M_Update(shoot, shoot);
    Buttons_Play(SIDE_P1, BUTTONS_MASK_bomb);
    Buttons_Play(SIDE_P2, 0);
    CHECK_EQ_INT(g_Buttons[SIDE_P1].word, BUTTONS_MASK_bomb);
    CHECK_EQ_INT(g_Buttons[SIDE_P1].pressed, BUTTONS_MASK_bomb);
    CHECK_EQ_INT(g_Buttons[SIDE_P2].word, 0);
    CHECK_EQ_INT(g_Buttons[SIDE_SHARED].word, BUTTONS_MASK_shoot);
    M_Update(shoot, shoot);
    Buttons_Play(SIDE_P1, BUTTONS_MASK_bomb);
    CHECK_EQ_INT(g_Buttons[SIDE_P1].pressed, 0);
    CHECK_EQ_INT(g_Buttons[SIDE_P1].held_frames[1], 2);
    Buttons_SetPlaying(false);
    M_Update(shoot, (BUTTONS_SAMPLE) {});
    CHECK_EQ_INT(g_Buttons[SIDE_P1].word, BUTTONS_MASK_shoot);
    CHECK_EQ_INT(g_Buttons[SIDE_P1].released, BUTTONS_MASK_bomb);
}
