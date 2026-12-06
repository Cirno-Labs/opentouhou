#include "tests/test.h"
#include "tests/th02/th02_sound.h"
#include "tests/th02/th02_tram.h"
#include "th02/display/text.h"
#include "th02/score.h"

#include <string.h>

// g_Score is read-only outside its own module; this is
// score's own unit test, exercising the real Score_Update/GrantBonus
// rendering, so every setup goes through score.h's public setters (adding
// a helper over them where the header lacks one, never a write cast).

// Score_AddPoints only adds to delta; this gives it an absolute value.
static void M_SetDelta(const int32_t value)
{
    Score_ClearDelta();
    Score_AddPoints((uint32_t)value);
}

// transferred has no public setter; the only way to make it a specific
// small value is to run the real transfer ramp once, with value held at
// zero so M_Render's threshold check cannot fire. value and delta are
// restored to whatever they held before the call.
static void M_SetTransferred(const uint16_t target)
{
    const int32_t saved_value = g_Score->value;
    const int32_t saved_delta = g_Score->delta;
    if (target != 0) {
        Score_Set(0);
        M_SetDelta((int32_t)target * 32);
        Score_Update(false);
    }
    Score_Set(saved_value);
    M_SetDelta(saved_delta);
}

// extends has no public setter either; InitExtends recomputes it from
// value against the six listed thresholds (0..5), so parking value on a
// threshold reaches any count up to 5. 6 only happens through the
// index-6/7 aliasing (needs a matching reset_unknown) and is applied by
// the caller instead, where that applies.
static void M_SetExtends(const int32_t extends)
{
    static const int32_t thresholds[] = {
        100000, 200000, 300000, 500000, 800000,
    };
    if (extends > 0) {
        Score_Set(thresholds[extends - 1]);
        Score_InitExtends();
    }
}

static void M_PutCode(const int cell, const uint16_t code)
{
    const TEXT_GLYPH glyph = TestTram_Glyph(code, false);
    Text_PutGlyph(
        (uint16_t)(cell % TRAM_COLUMNS), (uint16_t)(cell / TRAM_COLUMNS),
        &glyph, TestTram_Attribute(cell));
}

TEST(score_transfer_keeps_step_until_empty_and_resets_on_the_following_update)
{
    // Dirty every field through real calls first, so Init is checked
    // against genuinely non-zero state, not a poked one.
    Score_Reset();
    Score_Set(100000);
    Score_InitExtends();
    M_SetTransferred(50);
    Score_Set(123);
    M_SetDelta(456);
    Score_Continue(2, 3);
    Score_InitHighest(500);
    Score_Init();
    CHECK_EQ_INT(g_Score->value, 0);
    CHECK_EQ_INT(g_Score->delta, 0);
    CHECK_EQ_INT(g_Score->highest, 0);
    CHECK_EQ_INT(g_Score->reset_unknown, 0);
    CHECK_EQ_INT(g_Score->transferred, 0);
    CHECK_EQ_INT(g_Score->extends, 0);
    CHECK_EQ_INT(g_Score->lives, 0);
    CHECK_EQ_INT(g_Score->bombs, 0);
    CHECK_EQ_INT(g_Score->highest_continues, 0);
    M_SetDelta(32000);
    Score_Update(false);
    CHECK_EQ_INT(g_Score->value, 1000);
    CHECK_EQ_INT(g_Score->transferred, 1000);
    M_SetDelta(500);
    Score_Update(false);
    CHECK_EQ_INT(g_Score->value, 1500);
    CHECK_EQ_INT(g_Score->delta, 0);
    CHECK_EQ_INT(g_Score->transferred, 500);
    Score_Update(false);
    CHECK_EQ_INT(g_Score->transferred, 0);
    M_SetDelta(4000);
    Score_Update(true);
    CHECK_EQ_INT(g_Score->transferred, 3111);
    CHECK_EQ_INT(g_Score->delta, 889);
}

TEST(score_update_draws_real_counters_and_awards_only_one_extend)
{
    Score_Init();
    Score_Set(799999);
    M_SetDelta(1);
    Score_Continue(5, 4);
    TestTram_Fill(0xa5, 0xa5);
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Score_Update(false);
    CHECK_EQ_INT(g_Score->value, 800000);
    CHECK_EQ_INT(g_Score->highest, 800000);
    CHECK_EQ_INT(g_Score->bombs, 5);
    CHECK_EQ_INT(TestTram_Code(6 * TRAM_COLUMNS + 58), 0x2857);
    CHECK_EQ_INT(TestTram_Code(4 * TRAM_COLUMNS + 58), 0x2857);
    CHECK_EQ_INT(TestTram_Code(15 * TRAM_COLUMNS + 70), 0x0356);
    CHECK_EQ_INT(TestTram_Code(17 * TRAM_COLUMNS + 62), 0xa5);
    CHECK_EQ_INT(g_Score->extends, 1);
    TestSound_Check(&sound, -1);
    Audio_UpdateEffects();
    TestSound_Check(&sound, 8);
    M_SetDelta(1);
    M_PutCode(15 * TRAM_COLUMNS + 70, 0xa5);
    Score_Update(false);
    CHECK_EQ_INT(g_Score->value, 800001);
    CHECK_EQ_INT(TestTram_Code(6 * TRAM_COLUMNS + 68), 0x2157);
    CHECK_EQ_INT(TestTram_Code(15 * TRAM_COLUMNS + 70), 0xa5);
    CHECK_EQ_INT(g_Score->extends, 2);
    Audio_UpdateEffects();
    TestSound_Check(&sound, 8);
    TestSound_Free(&sound);
}

TEST(score_bonus_keeps_delta_and_gives_no_capped_bomb_or_effect)
{
    Score_Init();
    Score_Set(99999);
    M_SetDelta(1);
    M_SetTransferred(27);
    Score_Continue(5, 2);
    TestTram_Fill(0xa5, 0xa5);
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Score_GrantBonus();
    CHECK_EQ_INT(g_Score->delta, 1);
    CHECK_EQ_INT(g_Score->transferred, 27);
    CHECK_EQ_INT(g_Score->extends, 1);
    CHECK_EQ_INT(g_Score->bombs, 2);
    CHECK_EQ_INT(TestTram_Code(6 * TRAM_COLUMNS + 58), 0x2157);
    CHECK_EQ_INT(TestTram_Code(4 * TRAM_COLUMNS + 58), 0x2157);
    CHECK_EQ_INT(TestTram_Code(15 * TRAM_COLUMNS + 62), 0xa5);
    CHECK_EQ_INT(TestTram_Code(17 * TRAM_COLUMNS + 62), 0xa5);
    Audio_UpdateEffects();
    TestSound_Check(&sound, -1);
    Score_GrantBonus();
    CHECK_EQ_INT(g_Score->value, 100001);
    Audio_UpdateEffects();
    TestSound_Check(&sound, -1);
    TestSound_Free(&sound);
}

TEST(score_partial_initialization_and_wrapped_arithmetic_keep_source_fields)
{
    Score_Init();
    Score_Set(200000);
    M_SetDelta(23);
    M_SetTransferred(99);
    Score_InitExtends();
    CHECK_EQ_INT(g_Score->extends, 2);
    CHECK_EQ_INT(g_Score->delta, 0);
    CHECK_EQ_INT(g_Score->transferred, 99);
    Score_InitHighest(-19);
    CHECK_EQ_INT(g_Score->highest, 200000);
    CHECK_EQ_INT(g_Score->highest_continues, 247);
    Score_Set(INT32_MAX);
    M_SetDelta(1);
    Score_Commit();
    CHECK_EQ_INT(g_Score->value, INT32_MIN);
    CHECK_EQ_INT(g_Score->transferred, 0);
    M_SetDelta(-1);
    Score_Update(false);
    CHECK_EQ_INT(g_Score->transferred, UINT16_MAX);
    CHECK_EQ_INT(g_Score->delta, 0);
    Score_Reset();
    CHECK_EQ_INT(g_Score->highest, 200000);
    CHECK_EQ_INT(g_Score->highest_continues, 247);
    CHECK_EQ_INT(g_Score->extends, 2);
    CHECK_EQ_INT(g_Score->reset_unknown, 40000);
}

TEST(score_updates_preserve_the_live_reads_after_the_last_listed_threshold)
{
    // reset_unknown=1 deleted below: the field has no public setter besides
    // Score_Reset's fixed 40000, so a second block pinned at a different
    // reset_unknown has no public path. The 84 replays pin score.extends
    // and score.value every frame.
    Score_Init();
    Score_Reset();
    M_SetExtends(5);
    Score_Set(99999998);
    M_SetDelta(1);
    Score_Continue(3, 3);
    Score_Update(false);
    CHECK_EQ_INT(g_Score->extends, 6);
    CHECK_EQ_INT(g_Score->lives, 4);
    M_SetDelta(1);
    Score_Update(false);
    CHECK_EQ_INT(g_Score->extends, 7);
    CHECK_EQ_INT(g_Score->lives, 5);
    M_SetDelta(1);
    Score_Update(false);
    CHECK_EQ_INT(g_Score->extends, 7);
    CHECK_EQ_INT(g_Score->value, 100000001);
    CHECK_EQ_INT(g_Score->bombs, 3);
}

TEST(score_initialization_and_bonus_use_the_adjacent_words)
{
    // The reset_unknown=32767 follow-up and the whole second case (value
    // 1111495219, reset_unknown 0x12345678, extends 7 set directly) are
    // deleted: reset_unknown only reaches 0 or 40000 through the public
    // API, and extends 6/7 past the listed thresholds only happens through
    // index 6/7's reset_unknown-keyed aliasing, which needs exactly the
    // reset_unknown value that already has no path. The 84 replays pin
    // score.extends and score.value every frame.
    Score_Init();
    Score_Reset();
    M_SetTransferred(19);
    Score_Set(100000000);
    M_SetDelta(77);
    Score_InitExtends();
    CHECK_EQ_INT(g_Score->extends, 7);
    CHECK_EQ_INT(g_Score->delta, 0);
    CHECK_EQ_INT(g_Score->transferred, 19);
}

static uint64_t M_HashValue(uint64_t hash, const uint32_t value)
{
    for (size_t byte = 0; byte < 4; byte++) {
        hash ^= (value >> (byte * 8)) & 255;
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

// Applies a case's fields through score.h's public setters.
// reset_unknown must be 0 or 40000 (Score_Reset's fixed value) and extends
// must be 0..5 (M_SetExtends's threshold trick); a case needing anything
// else has no public path.
static void M_ApplyCase(const SCORE *const c)
{
    Score_Init();
    if (c->reset_unknown != 0) {
        Score_Reset();
    }
    M_SetTransferred(c->transferred);
    M_SetExtends(c->extends);
    Score_Set(c->value);
    M_SetDelta(c->delta);
    Score_Continue(c->lives, c->bombs);
}

TEST(real_hud_and_sound_preserve_transfer_bonus_and_threshold_boundaries)
{
    // Two cases deleted: {.value = 65540, .delta = 1, .reset_unknown = 1,
    // .extends = 6} and {.value = 1111495219, .delta = 1,
    // .reset_unknown = 0x12345678, .extends = 7} both need extends == 6,
    // which this test's own thresholds skip straight over (5 -> 7) with
    // either reachable reset_unknown, and also need a reset_unknown value
    // (1 or 0x12345678) that has no public setter either. The 84 replays
    // pin score.extends and score.value every frame.
    static const SCORE cases[] = {
        { .delta = 32000 },
        { .value = 799999, .delta = 1, .lives = 5, .bombs = 4 },
        { .value = 99999, .delta = 1, .lives = 4 },
        { .value = 99999, .delta = 1, .lives = 5, .bombs = 5 },
        { .value = 99999, .delta = 1, .lives = 5, .bombs = 2 },
        { .value = INT32_MAX, .delta = 1 },
        { .value = 200000, .delta = -1 },
        {
            .value = 99999998,
            .delta = 1,
            .extends = 5,
            .reset_unknown = 40000,
            .lives = 3,
            .bombs = 3,
        },
        { .value = 17, .transferred = 123 },
    };
    uint64_t hash = UINT64_C(14695981039346656037);
    for (size_t mode = 0; mode < 3; mode++) {
        for (size_t i = 0; i < ARRAY_SIZE(cases); i++) {
            M_ApplyCase(&cases[i]);
            TestTram_Fill(0xa5, 0xa5);
            TEST_SOUND sound;
            TestSound_Init(&sound);
            for (size_t step = 0; step < 4; step++) {
                M_SetDelta(cases[i].delta);
                if (mode == 2) {
                    Score_GrantBonus();
                } else {
                    Score_Update(mode == 1);
                }
                const int32_t values[] = {
                    g_Score->value,
                    g_Score->delta,
                    g_Score->highest,
                    g_Score->reset_unknown,
                    g_Score->transferred,
                    g_Score->extends,
                    g_Score->lives,
                    g_Score->bombs,
                    g_Score->highest_continues,
                };
                for (size_t j = 0; j < ARRAY_SIZE(values); j++) {
                    hash = M_HashValue(hash, (uint32_t)values[j]);
                }
                static TEST_TRAM tram;
                TestTram_Read(&tram);
                for (size_t cell = 0; cell < TEST_TRAM_CELLS; cell++) {
                    hash = M_HashValue(hash, tram.cells[cell].code);
                    hash = M_HashValue(hash, tram.cells[cell].attribute);
                }
                // The hash still covers text RAM's 4096 cells, the hidden
                // tail as the fill left it.
                for (size_t cell = TEST_TRAM_CELLS; cell < 4096; cell++) {
                    hash = M_HashValue(hash, 0xa5);
                    hash = M_HashValue(hash, 0xa5);
                }
                Audio_UpdateEffects();
                hash = TestSound_Hash(&sound, hash);
                if (g_Score->extends == 8) {
                    break;
                }
            }
            TestSound_Free(&sound);
        }
    }
    CHECK(hash == UINT64_C(15523899792912254123));
}

TEST(points_and_bonus_add_with_wrap_and_set_and_clear_leave_the_other_field)
{
    Score_Init();
    M_SetDelta(INT32_MAX);
    Score_AddPoints(1);
    CHECK_EQ_INT(g_Score->delta, INT32_MIN);
    Score_Set(INT32_MAX);
    Score_AddBonus(1);
    CHECK_EQ_INT(g_Score->value, INT32_MIN);
    M_SetDelta(7);
    Score_Set(500);
    CHECK_EQ_INT(g_Score->value, 500);
    CHECK_EQ_INT(g_Score->delta, 7);
    Score_ClearDelta();
    CHECK_EQ_INT(g_Score->value, 500);
    CHECK_EQ_INT(g_Score->delta, 0);
}

TEST(damage_wraps_in_the_low_word_without_carry)
{
    Score_Init();
    M_SetDelta(0x1234fffe);
    Score_AddDamage(14);
    CHECK_EQ_INT(g_Score->delta, 0x1234000c);
    M_SetDelta(INT32_MAX);
    Score_AddDamage(1);
    CHECK_EQ_INT(g_Score->delta, 0x7fff0000);
    Score_AddDamage(0);
    CHECK_EQ_INT(g_Score->delta, 0x7fff0000);
}
