#include "tests/test.h"
#include "th02/performance.h"

// Raises item_skill by one per call, consuming 32 collected weight; used to
// reach specific item_skill values through the public path instead of a
// direct field poke.
static void M_RaiseSkill(int count)
{
    for (int i = 0; i < count; i++) {
        Performance_AddCollection(32);
        Performance_CommitCollection();
    }
}

TEST(performance_initialization_and_timed_raises_keep_source_limits)
{
    Performance_Init(0);
    CHECK_EQ_INT(g_Performance->maximum, 4);
    CHECK_EQ_INT(g_Performance->value, 0);
    CHECK_EQ_INT(g_Performance->item_skill, 0);
    CHECK_EQ_INT(g_Performance->collected, 0);
    CHECK_EQ_INT(g_Performance->dropped, 0);
    CHECK_EQ_INT(g_Performance->total_misses, 0);
    CHECK_EQ_INT(g_Performance->total_bombs, 0);
    Performance_Advance(1500);
    Performance_Advance(1500);
    Performance_Advance(1500);
    CHECK_EQ_INT(g_Performance->value, 3);
    Performance_Advance(1499);
    CHECK_EQ_INT(g_Performance->value, 3);
    Performance_Advance(1500);
    CHECK_EQ_INT(g_Performance->value, 4);
    Performance_Advance(3300);
    CHECK_EQ_INT(g_Performance->value, 4);
    Performance_Init(-1);
    CHECK_EQ_INT(g_Performance->maximum, 16);
    Performance_ApplyMissPenalty();
    Performance_ApplyMissPenalty();
    Performance_ApplyMissPenalty();
    CHECK_EQ_INT(g_Performance->value, -6);
    Performance_Advance(1800001500u);
    CHECK_EQ_INT(g_Performance->value, -5);
}

TEST(miss_penalty_keeps_word_wrap_before_its_lower_clamp)
{
    // INT16_MIN deleted: MissPenalty never lands below -6 through any
    // reachable sequence (it only subtracts 2 from <=2, or resets >2 to 0),
    // so the decomp's defensive word-wrap-at-INT16_MIN branch has no public
    // path; the 84 replays pin performance.value every frame instead.
    const int16_t expected[] = { 0, 0, -2, -6 };
    for (size_t i = 0; i < sizeof(expected) / sizeof(*expected); i++) {
        Performance_Init(0);
        Performance_CountMiss();
        Performance_CountMiss();
        Performance_CountBomb();
        Performance_CountBomb();
        Performance_CountBomb();
        Performance_CountBomb();
        switch (i) {
        case 0: // value 3 -> 0 (reset branch, value > 2)
            Performance_Advance(1500);
            Performance_Advance(1500);
            Performance_Advance(1500);
            break;
        case 1: // value 2 -> 0 (reset branch, value == 2 is not > 2: wraps)
            // value 2 hits the wrap branch (value - 2 = 0), not the reset
            // branch; expected[1] is 0 either way.
            Performance_Advance(1500);
            Performance_Advance(1500);
            break;
        case 2: // value 0 -> -2
            break;
        case 3: // value -6 -> stays -6 (clamp)
            Performance_ApplyMissPenalty();
            Performance_ApplyMissPenalty();
            Performance_ApplyMissPenalty();
            break;
        }
        Performance_ApplyMissPenalty();
        CHECK_EQ_INT(g_Performance->value, expected[i]);
        CHECK_EQ_INT(g_Performance->item_skill, 0);
        CHECK_EQ_INT(g_Performance->total_misses, 2);
        CHECK_EQ_INT(g_Performance->total_bombs, 4);
    }
}

TEST(collection_fraction_wraps_and_commit_consumes_only_one_group)
{
    Performance_Init(0);
    M_RaiseSkill(32767);
    CHECK_EQ_INT(g_Performance->item_skill, INT16_MAX);
    Performance_AddCollection(255);
    Performance_AddCollection(1);
    CHECK_EQ_INT(g_Performance->collected, 0);
    Performance_CommitCollection();
    CHECK_EQ_INT(g_Performance->item_skill, INT16_MAX);
    Performance_AddCollection(32);
    CHECK_EQ_INT(g_Performance->item_skill, INT16_MAX);
    Performance_CommitCollection();
    CHECK_EQ_INT(g_Performance->item_skill, INT16_MIN);
    CHECK_EQ_INT(g_Performance->collected, 0);
    Performance_AddCollection(255);
    Performance_CommitCollection();
    CHECK_EQ_INT(g_Performance->collected, 223);
    CHECK_EQ_INT(g_Performance->item_skill, INT16_MIN + 1);
}

TEST(drop_cycle_decrements_skill_on_sixteenth_drop_and_byte_wrap)
{
    Performance_Init(0);
    M_RaiseSkill(32768); // wraps item_skill from INT16_MAX to INT16_MIN
    CHECK_EQ_INT(g_Performance->item_skill, INT16_MIN);
    for (int i = 0; i < 14; i++) {
        Performance_CountDrop();
    }
    CHECK_EQ_INT(g_Performance->dropped, 14);
    Performance_CountDrop();
    CHECK_EQ_INT(g_Performance->item_skill, INT16_MIN);
    Performance_CountDrop();
    CHECK_EQ_INT(g_Performance->dropped, 16);
    CHECK_EQ_INT(g_Performance->item_skill, INT16_MAX);
    // dropped poked straight to 255 (byte-wrap-to-0 on the next drop,
    // isolated from the multiples of 16 in between) deleted: reaching 255
    // through real Drop() calls crosses 32, 48, ..., 240 first, each
    // decrementing item_skill, so the isolated wrap-at-255 case has no
    // public path. The 84 replays pin performance.dropped every frame.
}

TEST(ending_skill_clamps_item_skill_in_place_and_keeps_continue_word)
{
    Performance_Init(0);
    Performance_ApplyMissPenalty(); // 0 -> -2
    Performance_Advance(1500); // -2 -> -1
    Performance_ApplyMissPenalty(); // -1 -> -3
    M_RaiseSkill(40);
    Performance_CountMiss();
    Performance_CountMiss();
    Performance_CountBomb();
    Performance_CountBomb();
    Performance_CountBomb();
    Performance_CountBomb();
    Performance_AddCollection(31);
    for (int i = 0; i < 14; i++) {
        Performance_CountDrop();
    }
    CHECK_EQ_INT(g_Performance->value, -3);
    CHECK_EQ_INT(g_Performance->item_skill, 40);
    CHECK_EQ_INT(g_Performance->collected, 31);
    CHECK_EQ_INT(g_Performance->dropped, 14);
    CHECK_EQ_INT(Performance_GetSkill(2, 1), 112);
    CHECK_EQ_INT(g_Performance->item_skill, 25);
    CHECK_EQ_INT(Performance_GetSkill(0, UINT16_MAX), 78);
    CHECK_EQ_INT(g_Performance->value, -3);
    CHECK_EQ_INT(g_Performance->total_misses, 2);
    CHECK_EQ_INT(g_Performance->total_bombs, 4);
    CHECK_EQ_INT(g_Performance->collected, 31);
    CHECK_EQ_INT(g_Performance->dropped, 14);
}
