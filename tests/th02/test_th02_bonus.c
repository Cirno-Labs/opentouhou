#include "tests/test.h"
#include "tests/th02/fakes/score.h"
#include "tests/th02/fakes/tram.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_sound.h"
#include "th02/display/palette.h"
#include "th02/display/text.h"
#include "th02/hud.h"
#include "th02/screens/bonus.h"
#include "th02/wait.h"

#include <string.h>

// Reads back a number Text_PutNumber drew; skipped leading cells read as 0.
static int32_t M_Number(
    const uint16_t x, const uint16_t y, const uint8_t digits)
{
    int32_t value = 0;
    for (uint8_t i = 0; i < digits; i++) {
        const uint16_t code = fake_Tram.codes[y * TRAM_COLUMNS + x + i * 2];
        const int32_t digit = (code & 0xff) == 0x57 ? (code >> 8) - 0x20 : 0;
        value = value * 10 + digit;
    }
    return value;
}

static int32_t M_Row(const STAGE_BONUS_LABEL label)
{
    const uint16_t row =
        label < BONUS_EXTRA_CLEAR ? label : label - BONUS_EXTRA_CLEAR;
    return M_Number(22, 6 + row * 2, 5);
}

static STAGE_BONUS_RESULT M_Grant(
    const STAGE_BONUS_ASSETS *const assets, const STAGE_BONUS_RUN *const run,
    const bool extra)
{
    const INPUT_SAMPLE input = {};
    return Bonus_Begin(assets, run, extra, 1, &input);
}

TEST(normal_bonus_draws_rows_and_awards_existing_delta)
{
    Text_InitRam();
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Score_Init();
    fake_Score.value = 99999;
    fake_Score.delta = 7;
    fake_Score.lives = 4;
    const STAGE_BONUS_ASSETS assets = {};
    const STAGE_BONUS_RUN run = {
        .rank = 1, .point_items = 10, .start_bombs = 3, .start_lives = 3
    };
    const STAGE_BONUS_RUN before = run;
    const STAGE_BONUS_RESULT result = M_Grant(&assets, &run, false);
    CHECK_EQ_INT(result.sum, 1250);
    CHECK_EQ_INT(result.amount, 12500);
    CHECK_EQ_INT(result.keys, GAME_KEY_UP);
    CHECK_EQ_INT(fake_Score.delta, 12507);
    CHECK_EQ_INT(fake_Score.value, 112506);
    CHECK_EQ_INT(fake_Score.extends, 1);
    CHECK_EQ_INT(fake_Score.lives, 5);
    CHECK_EQ_INT(M_Row(BONUS_RANK), 2000);
    CHECK_EQ_INT(M_Row(BONUS_PERFORMANCE), 3200);
    CHECK_EQ_INT(M_Row(BONUS_BOMBS), 2500);
    CHECK_EQ_INT(M_Row(BONUS_MISSES), 3000);
    CHECK_EQ_INT(M_Row(BONUS_START_BOMBS), 800);
    CHECK_EQ_INT(M_Row(BONUS_START_LIVES), 1000);
    CHECK_EQ_INT(M_Number(10, 18, 3), 10);
    CHECK_EQ_INT(M_Number(22, 18, 5), 12500);
    CHECK_EQ_INT(M_Number(38, 18, 6), 125000);
    CHECK(memcmp(&run, &before, sizeof(run)) == 0);
    CHECK_EQ_INT(fake_Tram.codes[6 * TRAM_COLUMNS + 62], 0x2257);
    CHECK_EQ_INT(fake_Tram.codes[17 * TRAM_COLUMNS + 70], 0x0256);
    TestSound_Check(&sound, 8);
    TestSound_Free(&sound);
}

TEST(normal_bonus_wraps_word_rows_before_signed_division)
{
    Text_InitRam();
    Score_Init();
    const STAGE_BONUS_ASSETS assets = {};
    const STAGE_BONUS_RUN run = { .rank = -128,
                                  .performance = INT16_MAX,
                                  .point_items = 1,
                                  .bombs_used = 131,
                                  .misses = 66,
                                  .start_bombs = 255,
                                  .start_lives = 255 };
    const STAGE_BONUS_RESULT result = M_Grant(&assets, &run, false);
    CHECK_EQ_INT(M_Row(BONUS_RANK), 6144);
    CHECK_EQ_INT(M_Row(BONUS_PERFORMANCE), 3000);
    CHECK_EQ_INT(M_Row(BONUS_BOMBS), 2536);
    CHECK_EQ_INT(M_Row(BONUS_MISSES), 2536);
    CHECK_EQ_INT(M_Row(BONUS_START_BOMBS), -4192);
    CHECK_EQ_INT(M_Row(BONUS_START_LIVES), 11144);
    CHECK_EQ_INT(result.sum, 2115);
    CHECK_EQ_INT(result.amount, 2115);
}

TEST(extra_bonus_uses_low_word_time_and_discards_fractional_tens)
{
    const STAGE_BONUS_ASSETS assets = {};
    STAGE_BONUS_RUN run = { .point_items = 3 };
    const uint32_t frames[] = { 0, 19999, 20000, 20001, 65535, 65536 + 19999 };
    const int32_t amounts[] = { 21000, 15000, 15000, 15000, 21000, 15000 };
    for (size_t i = 0; i < sizeof(frames) / sizeof(*frames); i++) {
        Text_InitRam();
        Score_Init();
        run.sigma_frames = frames[i];
        const STAGE_BONUS_RESULT result = M_Grant(&assets, &run, true);
        CHECK_EQ_INT(result.amount, amounts[i]);
        CHECK_EQ_INT(M_Number(36, 18, 7), amounts[i] * 10);
        CHECK_EQ_INT(fake_Score.value, amounts[i]);
    }
}

TEST(bonus_keeps_pending_delta_and_transfer_for_repeated_awards)
{
    Text_InitRam();
    Score_Init();
    fake_Score.value = 100;
    fake_Score.delta = 10;
    fake_Score.transferred = 33;
    const STAGE_BONUS_ASSETS assets = {};
    const STAGE_BONUS_RUN run = {};
    M_Grant(&assets, &run, true);
    CHECK_EQ_INT(fake_Score.value, 110);
    CHECK_EQ_INT(fake_Score.delta, 10);
    CHECK_EQ_INT(fake_Score.transferred, 33);
    M_Grant(&assets, &run, true);
    CHECK_EQ_INT(fake_Score.value, 120);
}

TEST(overlay_wipe_preserves_hud_borders_and_plane_tails)
{
    memset(&fake_Tram, 0x5a, sizeof(fake_Tram));
    Hud_WipePlayfield();
    for (size_t i = 0; i < TRAM_PLANE_CELLS; i++) {
        const size_t x = i % 80;
        const size_t y = i / 80;
        const bool playfield = x >= 4 && x < 52 && y >= 1 && y < 24;
        CHECK_EQ_INT(fake_Tram.codes[i], playfield ? 0x20 : 0x5a5a);
        CHECK_EQ_INT(fake_Tram.attributes[i], playfield ? 0xe1 : 0x5a5a);
    }
}

TEST(overlay_numbers_force_zero_and_keep_skipped_cells)
{
    memset(&fake_Tram, 0x5a, sizeof(fake_Tram));
    const TRAM before = fake_Tram;
    Text_PutNumber(4, 6, 0, 12345, TRAM_WHITE, true);
    CHECK(memcmp(&fake_Tram, &before, sizeof(fake_Tram)) == 0);
    Text_PutNumber(4, 6, 5, 0, TRAM_WHITE, true);
    CHECK_EQ_INT(fake_Tram.codes[6 * 80 + 4], 0x5a5a);
    CHECK_EQ_INT(fake_Tram.attributes[6 * 80 + 10], 0x5a5a);
    CHECK_EQ_INT(fake_Tram.codes[6 * 80 + 12], 0x2057);
    Text_PutNumber(4, 6, 5, -1, TRAM_WHITE, true);
    CHECK_EQ_INT(fake_Tram.codes[6 * 80 + 12], 0x1f57);
    Text_PutNumber(0, 0, 3, 123456, TRAM_WHITE, true);
    CHECK_EQ_INT(fake_Tram.codes[0], 0x2457);
    CHECK_EQ_INT(fake_Tram.codes[2], 0x2557);
    CHECK_EQ_INT(fake_Tram.codes[4], 0x2657);
}

TEST(bonus_rows_and_equation_keep_original_positions)
{
    Text_InitRam();
    Score_Init();
    const TRAM_CHARACTER character = { .code = 'L', .source_end = 1 };
    STAGE_BONUS_ASSETS assets = {};
    assets.labels[BONUS_EXTRA_TIME] = (TRAM_TEXT) {
        .text = "L", .characters = &character, .count = 1, .source_size = 1
    };
    const STAGE_BONUS_RUN run = { .point_items = 123, .sigma_frames = 19990 };
    M_Grant(&assets, &run, true);
    CHECK_EQ_INT(fake_Tram.codes[12 * 80 + 8], 'L');
    CHECK_EQ_INT(fake_Tram.codes[12 * 80 + 28], 0x2157);
    CHECK_EQ_INT(fake_Tram.codes[12 * 80 + 30], 0x2057);
    CHECK_EQ_INT(fake_Tram.codes[18 * 80 + 10], 0x2157);
    CHECK_EQ_INT(M_Number(10, 18, 3), 123);
    CHECK_EQ_INT(M_Number(22, 18, 5), 50010);
    CHECK_EQ_INT(M_Number(36, 18, 7), 6151230);
    Text_InitRam();
    const STAGE_BONUS_RUN normal = { .point_items = 12 };
    M_Grant(&assets, &normal, false);
    CHECK_EQ_INT(M_Number(10, 18, 3), 12);
    CHECK_EQ_INT(M_Number(38, 18, 6), 190800);
}

TEST(bonus_render_composes_palette_score_hud_and_ordered_sound_requests)
{
    memset(&fake_Tram, 0x5a, sizeof(fake_Tram));

    Palette_Init();
    const PALETTE_STATE before = *g_Palette;
    memset(&g_Video, 0, sizeof(g_Video));
    g_Video.drawing_page = 1;
    g_Video.visible_page = 1;
    g_Video.first_lines = 123;
    g_Video.first_address = 456;
    g_Video.second_address = 789;
    const STAGE_BONUS_ASSETS assets = {};
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Audio_PlayEffect(SOUND_EFFECT_ITEM);
    Score_Init();
    fake_Score.value = 99999;
    fake_Score.lives = 5;
    const STAGE_BONUS_RUN run = {
        .rank = 1, .point_items = 10, .start_bombs = 3, .start_lives = 3
    };
    M_Grant(&assets, &run, false);
    CHECK_EQ_INT(fake_Score.value, 112499);
    TestSound_Check(&sound, 8);
    TestSound_Free(&sound);
    CHECK_EQ_INT(g_Palette->tone, 62);
    CHECK(
        memcmp(g_Palette->colors, before.colors, sizeof(g_Palette->colors))
        == 0);
    CHECK_EQ_INT(g_Video.palette[15].red, 102);
    CHECK_EQ_INT(g_Video.drawing_page, 1);
    CHECK_EQ_INT(g_Video.visible_page, 1);
    CHECK_EQ_INT(g_Video.first_lines, 123);
    CHECK_EQ_INT(g_Video.first_address, 456);
    CHECK_EQ_INT(g_Video.second_address, 789);
    CHECK_EQ_INT(fake_Tram.codes[4 * 80 + 24], 0x2b57);
}

typedef struct {
    STAGE_BONUS_ASSETS assets;
    TEST_SOUND sound;
} FIXTURE;

static void M_Init(FIXTURE *const f)
{
    TestPalette_Zero();
    memset(&g_VSync, 0, sizeof(g_VSync));
    memset(f, 0, sizeof(*f));
    Bonus_Init();
    Text_InitRam();
    Palette_Init();
    Score_Init();
    fake_Score.value = 99990;
    fake_Score.delta = 10;
    fake_Score.transferred = 17;
    fake_Score.lives = 4;
    TestSound_Init(&f->sound);
    Audio_PlayEffect(SOUND_EFFECT_ITEM);
}

TEST(bonus_awards_once_then_waits_for_counted_release_and_press)
{
    FIXTURE f;
    M_Init(&f);
    const STAGE_BONUS_RUN run = {
        .rank = 1, .point_items = 2, .start_bombs = 3, .start_lives = 2
    };
    const INPUT_SAMPLE held = { .shot = true };
    const STAGE_BONUS_RESULT result =
        Bonus_Begin(&f.assets, &run, false, 2, &held);
    CHECK_EQ_INT(result.amount, 2700);
    CHECK_EQ_INT(result.keys, GAME_KEY_UP);
    CHECK_EQ_INT(fake_Score.value, 102700);
    CHECK_EQ_INT(fake_Score.delta, 2710);
    CHECK_EQ_INT(fake_Score.transferred, 17);
    CHECK_EQ_INT(fake_Score.lives, 5);
    TestSound_Check(&f.sound, 8);
    CHECK_EQ_INT(g_Palette->tone, 62);
    for (unsigned i = 0; i < 8; i++) {
        CHECK(!Bonus_Update(&held));
    }
    for (unsigned i = 0; i < 8; i++) {
        Wait_VSync();
        CHECK(!Bonus_Update(&held));
    }
    const INPUT_SAMPLE release = {};
    for (unsigned i = 0; i < 8; i++) {
        Wait_VSync();
        CHECK(!Bonus_Update(&release));
    }
    const INPUT_SAMPLE ignored = { .space = true, .right = true };
    for (unsigned i = 0; i < 8; i++) {
        Wait_VSync();
        CHECK(!Bonus_Update(&ignored));
    }
    Wait_VSync();
    CHECK(!Bonus_Update(&held));
    Wait_VSync();
    CHECK(!Bonus_Update(&held));
    CHECK(!Bonus_Update(&release));
    CHECK_EQ_INT(fake_Score.value, 102700);
    CHECK_EQ_INT(fake_Score.delta, 2710);
    CHECK_EQ_INT(fake_Score.transferred, 17);
    TestSound_Check(&f.sound, -1);
    CHECK_EQ_INT(g_Palette->tone, 62);
    for (unsigned i = 0; i < 6; i++) {
        Wait_VSync();
        CHECK(!Bonus_Update(&held));
    }
    for (unsigned i = 0; i < 6; i++) {
        Wait_VSync();
        CHECK(!Bonus_Update(&release));
    }
    Wait_VSync();
    CHECK(!Bonus_Update(&held));
    Wait_VSync();
    CHECK(Bonus_Update(&held));
    CHECK_EQ_INT(fake_Score.value, 102700);
    CHECK_EQ_INT(fake_Score.delta, 2710);
    CHECK_EQ_INT(fake_Score.transferred, 17);
    TestSound_Check(&f.sound, -1);
    const SCORE awarded = *g_Score;
    Bonus_Init();
    CHECK(memcmp(g_Score, &awarded, sizeof(awarded)) == 0);
    TestSound_Check(&f.sound, -1);
    TestSound_Free(&f.sound);
}

TEST(extra_bonus_consumes_explicit_boss_duration_without_a_countdown)
{
    FIXTURE f;
    M_Init(&f);
    fake_Score.value = fake_Score.delta = 0;
    const STAGE_BONUS_RUN run = { .point_items = 1, .sigma_frames = 1234 };
    const INPUT_SAMPLE input = {};
    const STAGE_BONUS_RESULT result =
        Bonus_Begin(&f.assets, &run, true, 1, &input);
    CHECK_EQ_INT(result.amount, 6876);
    CHECK_EQ_INT(fake_Score.value, 6876);
    CHECK_EQ_INT(fake_Score.delta, 6876);
    TestSound_Check(&f.sound, -1);
    CHECK(!Bonus_Update(&input));
    CHECK_EQ_INT(fake_Score.value, 6876);
    INPUT_SAMPLE press = { .shot = true };
    for (unsigned frame = 0; frame < 4; frame++) {
        Wait_VSync();
        CHECK(!Bonus_Update(&input));
    }
    bool complete = false;
    for (unsigned frame = 0; frame < 4 && !complete; frame++) {
        Wait_VSync();
        complete = Bonus_Update(&press);
    }
    CHECK(complete);
    CHECK(Bonus_Update(nullptr));
    CHECK_EQ_INT(fake_Score.value, 6876);
    TestSound_Free(&f.sound);
}
