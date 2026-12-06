#include "tests/test.h"
#include "tests/th02/fakes/bomb.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/items.h"
#include "tests/th02/fakes/performance.h"
#include "tests/th02/fakes/player.h"
#include "tests/th02/fakes/program.h"
#include "tests/th02/fakes/scene.h"
#include "tests/th02/fakes/score.h"
#include "tests/th02/fakes/stage.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_session.h"
#include "tests/th02/th02_sound.h"
#include "tests/th02/th02_tram.h"
#include "tests/th02/th02_vsync.h"
#include "th02/display/text.h"
#include "th02/display/video.h"
#include "th02/hud.h"
#include "th02/input.h"
#include "th02/program.h"
#include "th02/scenes/bonus.h"
#include "th02/wait.h"

#include "pc98/zun/palette.h"

#include <string.h>

// What the scene reads from the session and the gameplay modules.
typedef struct {
    int8_t difficulty;
    int16_t performance;
    int16_t point_items;
    uint8_t bombs_used;
    uint8_t misses;
    uint8_t start_bombs;
    uint8_t start_lives;
    uint32_t sigma_frames;
} M_RUN;

static const INPUT_SAMPLE m_Idle = {};

// Reads back a number Text_PutNumber drew; skipped leading cells read as 0.
static int32_t M_Number(
    const uint16_t x, const uint16_t y, const uint8_t digits)
{
    int32_t value = 0;
    for (uint8_t i = 0; i < digits; i++) {
        const uint16_t code = TestTram_Code(y * TRAM_COLUMNS + x + i * 2);
        const int32_t digit = (code & 0xff) == 0x57 ? (code >> 8) - 0x20 : 0;
        value = value * 10 + digit;
    }
    return value;
}

static int32_t M_Row(const BONUS_LABEL label)
{
    const uint16_t row =
        label < BONUS_EXTRA_CLEAR ? label : label - BONUS_EXTRA_CLEAR;
    return M_Number(22, 6 + row * 2, 5);
}

// Pushes the scene over gameplay at the end of stage, with run's counts.
static void M_Begin(
    const uint8_t stage, const M_RUN *const run,
    const INPUT_SAMPLE *const input)
{
    Fake_Reset();
    fake_Scene.event = FAKE_SCENE_NO_EVENT;
    SESSION session = *g_Session;
    session.stage = stage;
    session.difficulty = run->difficulty;
    session.start_bombs = run->start_bombs;
    session.start_lives = run->start_lives;
    TestSession_Set(session);
    fake_Performance.value = run->performance;
    fake_Items.point_count = run->point_items;
    fake_Bomb.stage_bombs = run->bombs_used;
    fake_Miss.stage_misses = run->misses;
    fake_Stage.world.extra_boss_frames = run->sigma_frames;
    Input_Latch(input);
    CHECK(IS_OK(g_SceneBonus.begin(SCENE_GAMEPLAY)));
}

static void M_Grant(const M_RUN *const run, const bool extra)
{
    M_Begin(extra ? STAGE_EXTRA : STAGE_1, run, &m_Idle);
}

// Runs one frame with input latched; true once the scene popped.
static bool M_Update(const INPUT_SAMPLE *const input)
{
    Input_Latch(input);
    g_SceneBonus.update();
    return Fake_CallCount("Scene_Notify") != 0;
}

TEST(normal_bonus_draws_rows_and_awards_existing_delta)
{
    TestPalette_Zero();
    Text_InitRam();
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Score_Init();
    fake_Score.value = 99999;
    fake_Score.delta = 7;
    fake_Score.lives = 4;
    const M_RUN run = {
        .difficulty = 1,
        .point_items = 10,
        .start_bombs = 3,
        .start_lives = 3,
    };
    M_Grant(&run, false);
    CHECK_EQ_INT(fake_Stage.world.keys, GAME_KEY_UP);
    CHECK_EQ_INT(fake_Score.delta, 12507);
    CHECK_EQ_INT(fake_Score.value, 112506);
    CHECK_EQ_INT(fake_Score.extends, 1);
    CHECK_EQ_INT(fake_Score.lives, 5);
    CHECK_EQ_INT(M_Row(BONUS_DIFFICULTY), 2000);
    CHECK_EQ_INT(M_Row(BONUS_PERFORMANCE), 3200);
    CHECK_EQ_INT(M_Row(BONUS_BOMBS), 2500);
    CHECK_EQ_INT(M_Row(BONUS_MISSES), 3000);
    CHECK_EQ_INT(M_Row(BONUS_START_BOMBS), 800);
    CHECK_EQ_INT(M_Row(BONUS_START_LIVES), 1000);
    CHECK_EQ_INT(M_Number(10, 18, 3), 10);
    CHECK_EQ_INT(M_Number(22, 18, 5), 12500);
    CHECK_EQ_INT(M_Number(38, 18, 6), 125000);
    CHECK_EQ_INT(TestTram_Code(6 * TRAM_COLUMNS + 62), 0x2257);
    CHECK_EQ_INT(TestTram_Code(17 * TRAM_COLUMNS + 70), 0x0256);
    TestSound_Check(&sound, 8);
    TestSound_Free(&sound);
}

TEST(normal_bonus_wraps_word_rows_before_signed_division)
{
    TestPalette_Zero();
    Text_InitRam();
    Score_Init();
    const M_RUN run = {
        .difficulty = -128,
        .performance = INT16_MAX,
        .point_items = 1,
        .bombs_used = 131,
        .misses = 66,
        .start_bombs = 255,
        .start_lives = 255,
    };
    M_Grant(&run, false);
    CHECK_EQ_INT(M_Row(BONUS_DIFFICULTY), 6144);
    CHECK_EQ_INT(M_Row(BONUS_PERFORMANCE), 3000);
    CHECK_EQ_INT(M_Row(BONUS_BOMBS), 2536);
    CHECK_EQ_INT(M_Row(BONUS_MISSES), 2536);
    CHECK_EQ_INT(M_Row(BONUS_START_BOMBS), -4192);
    CHECK_EQ_INT(M_Row(BONUS_START_LIVES), 11144);
    CHECK_EQ_INT(M_Number(22, 18, 5), 21150);
    CHECK_EQ_INT(fake_Score.delta, 2115);
}

TEST(extra_bonus_uses_low_word_time_and_discards_fractional_tens)
{
    TestPalette_Zero();
    M_RUN run = { .point_items = 3 };
    const uint32_t frames[] = { 0, 19999, 20000, 20001, 65535, 65536 + 19999 };
    const int32_t amounts[] = { 21000, 15000, 15000, 15000, 21000, 15000 };
    for (size_t i = 0; i < sizeof(frames) / sizeof(*frames); i++) {
        Text_InitRam();
        Score_Init();
        run.sigma_frames = frames[i];
        M_Grant(&run, true);
        CHECK_EQ_INT(fake_Score.delta, amounts[i]);
        CHECK_EQ_INT(M_Number(36, 18, 7), amounts[i] * 10);
        CHECK_EQ_INT(fake_Score.value, amounts[i]);
    }
}

TEST(bonus_keeps_pending_delta_and_transfer_for_repeated_awards)
{
    TestPalette_Zero();
    Text_InitRam();
    Score_Init();
    fake_Score.value = 100;
    fake_Score.delta = 10;
    fake_Score.transferred = 33;
    const M_RUN run = {};
    M_Grant(&run, true);
    CHECK_EQ_INT(fake_Score.value, 110);
    CHECK_EQ_INT(fake_Score.delta, 10);
    CHECK_EQ_INT(fake_Score.transferred, 33);
    M_Grant(&run, true);
    CHECK_EQ_INT(fake_Score.value, 120);
}

TEST(overlay_wipe_preserves_hud_borders_and_plane_tails)
{
    TestPalette_Zero();
    TestTram_Fill(0x5a, 0x5b);
    Hud_WipePlayfield();
    static TEST_TRAM tram;
    TestTram_Read(&tram);
    for (size_t i = 0; i < TRAM_PLANE_CELLS; i++) {
        const size_t x = i % 80;
        const size_t y = i / 80;
        const bool playfield = x >= 4 && x < 52 && y >= 1 && y < 24;
        CHECK_EQ_INT(tram.cells[i].code, playfield ? 0x20 : 0x5a);
        CHECK_EQ_INT(tram.cells[i].attribute, playfield ? 0xe1 : 0x5b);
    }
}

TEST(overlay_numbers_force_zero_and_keep_skipped_cells)
{
    TestPalette_Zero();
    TestTram_Fill(0x5a, 0x5b);
    static TEST_TRAM before;
    TestTram_Read(&before);
    Text_PutNumber(4, 6, 0, 12345, TRAM_WHITE, true);
    CHECK(TestTram_Equals(&before));
    Text_PutNumber(4, 6, 5, 0, TRAM_WHITE, true);
    CHECK_EQ_INT(TestTram_Code(6 * 80 + 4), 0x5a);
    CHECK_EQ_INT(TestTram_Attribute(6 * 80 + 10), 0x5b);
    CHECK_EQ_INT(TestTram_Code(6 * 80 + 12), 0x2057);
    Text_PutNumber(4, 6, 5, -1, TRAM_WHITE, true);
    CHECK_EQ_INT(TestTram_Code(6 * 80 + 12), 0x1f57);
    Text_PutNumber(0, 0, 3, 123456, TRAM_WHITE, true);
    CHECK_EQ_INT(TestTram_Code(0), 0x2457);
    CHECK_EQ_INT(TestTram_Code(2), 0x2557);
    CHECK_EQ_INT(TestTram_Code(4), 0x2657);
}

TEST(bonus_rows_and_equation_keep_original_positions)
{
    TestPalette_Zero();
    Text_InitRam();
    Score_Init();
    const TEXT_GLYPH glyph = { .code = 'L', .source_end = 1 };
    BONUS_ASSETS *const assets = &fake_Assets.gameplay.bonus;
    memset(assets, 0, sizeof(*assets));
    assets->labels[BONUS_EXTRA_TIME] = (TEXT_STRING) {
        .text = "L",
        .glyphs = &glyph,
        .count = 1,
        .source_size = 1,
    };
    const M_RUN run = { .point_items = 123, .sigma_frames = 19990 };
    M_Grant(&run, true);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 8), 'L');
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 28), 0x2157);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 30), 0x2057);
    CHECK_EQ_INT(TestTram_Code(18 * 80 + 10), 0x2157);
    CHECK_EQ_INT(M_Number(10, 18, 3), 123);
    CHECK_EQ_INT(M_Number(22, 18, 5), 50010);
    CHECK_EQ_INT(M_Number(36, 18, 7), 6151230);
    Text_InitRam();
    const M_RUN normal = { .point_items = 12 };
    M_Grant(&normal, false);
    CHECK_EQ_INT(M_Number(10, 18, 3), 12);
    CHECK_EQ_INT(M_Number(38, 18, 6), 190800);
    memset(assets, 0, sizeof(*assets));
}

TEST(bonus_render_composes_palette_score_hud_and_ordered_sound_requests)
{
    TestTram_Fill(0x5a, 0x5b);

    Palette_Init(Video_SetDac);
    const PALETTE_STATE before = *g_Palette;
    Video_AccessPage(1);
    Video_ShowPage(1);
    Video_SetSplit(123, 456, 789);
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Audio_PlayEffect(SOUND_EFFECT_ITEM);
    Score_Init();
    fake_Score.value = 99999;
    fake_Score.lives = 5;
    const M_RUN run = {
        .difficulty = 1,
        .point_items = 10,
        .start_bombs = 3,
        .start_lives = 3,
    };
    M_Grant(&run, false);
    CHECK_EQ_INT(fake_Score.value, 112499);
    TestSound_Check(&sound, 8);
    TestSound_Free(&sound);
    CHECK_EQ_INT(g_Palette->tone, 62);
    CHECK(
        memcmp(g_Palette->colors, before.colors, sizeof(g_Palette->colors))
        == 0);
    CHECK_EQ_INT(g_Video->palette[15].red, 102);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->first_lines, 123);
    CHECK_EQ_INT(g_Video->first_address, 456);
    CHECK_EQ_INT(g_Video->second_address, 789);
    CHECK_EQ_INT(TestTram_Code(4 * 80 + 24), 0x2b57);
}

static void M_Init(TEST_SOUND *const sound)
{
    TestPalette_Zero();
    TestVSync_Set(0, 0, 0);
    CHECK(IS_OK(g_SceneBonus.init()));
    Text_InitRam();
    Palette_Init(Video_SetDac);
    Score_Init();
    fake_Score.value = 99990;
    fake_Score.delta = 10;
    fake_Score.transferred = 17;
    fake_Score.lives = 4;
    TestSound_Init(sound);
    Audio_PlayEffect(SOUND_EFFECT_ITEM);
}

TEST(bonus_awards_once_then_waits_for_counted_release_and_press)
{
    TEST_SOUND sound;
    M_Init(&sound);
    const M_RUN run = {
        .point_items = 2,
        .bombs_used = 5,
        .misses = 5,
        .sigma_frames = 20000,
    };
    const INPUT_SAMPLE held = { .shot = true };
    M_Begin(STAGE_EXTRA, &run, &held);
    CHECK_EQ_INT(fake_Stage.world.keys, GAME_KEY_UP);
    CHECK_EQ_INT(fake_Score.value, 102000);
    CHECK_EQ_INT(fake_Score.delta, 2010);
    CHECK_EQ_INT(fake_Score.transferred, 17);
    CHECK_EQ_INT(fake_Score.lives, 5);
    TestSound_Check(&sound, 8);
    CHECK_EQ_INT(g_Palette->tone, 62);
    for (unsigned i = 0; i < 8; i++) {
        CHECK(!M_Update(&held));
    }
    for (unsigned i = 0; i < 8; i++) {
        Wait_VSync();
        CHECK(!M_Update(&held));
    }
    for (unsigned i = 0; i < 8; i++) {
        Wait_VSync();
        CHECK(!M_Update(&m_Idle));
    }
    const INPUT_SAMPLE ignored = { .alt_shot = true, .right = true };
    for (unsigned i = 0; i < 8; i++) {
        Wait_VSync();
        CHECK(!M_Update(&ignored));
    }
    Wait_VSync();
    CHECK(!M_Update(&held));
    Wait_VSync();
    CHECK(!M_Update(&held));
    CHECK(!M_Update(&m_Idle));
    CHECK_EQ_INT(fake_Score.value, 102000);
    CHECK_EQ_INT(fake_Score.delta, 2010);
    TestSound_Check(&sound, -1);
    CHECK_EQ_INT(g_Palette->tone, 62);
    for (unsigned i = 0; i < 6; i++) {
        Wait_VSync();
        CHECK(!M_Update(&held));
    }
    for (unsigned i = 0; i < 6; i++) {
        Wait_VSync();
        CHECK(!M_Update(&m_Idle));
    }
    Wait_VSync();
    CHECK(!M_Update(&held));
    Wait_VSync();
    CHECK(M_Update(&held));
    CHECK_EQ_INT(g_Session->stage, STAGE_ENDING);
    CHECK_EQ_INT(Fake_CallCount("Saves_MarkClear"), 1);
    CHECK_EQ_INT(Fake_CallCount("Gameplay_BeginStage"), 0);
    CHECK_EQ_INT(fake_Score.value, 102000);
    CHECK_EQ_INT(fake_Score.delta, 0);
    CHECK_EQ_INT(fake_Score.transferred, 17);
    TestSound_Check(&sound, -1);
    const SCORE awarded = *g_Score;
    CHECK(IS_OK(g_SceneBonus.init()));
    CHECK(memcmp(g_Score, &awarded, sizeof(awarded)) == 0);
    TestSound_Check(&sound, -1);
    TestSound_Free(&sound);
}

TEST(extra_bonus_consumes_explicit_boss_duration_without_a_countdown)
{
    TEST_SOUND sound;
    M_Init(&sound);
    fake_Score.value = fake_Score.delta = 0;
    const M_RUN run = { .point_items = 1, .sigma_frames = 1234 };
    M_Begin(STAGE_EXTRA, &run, &m_Idle);
    CHECK_EQ_INT(fake_Score.value, 6876);
    CHECK_EQ_INT(fake_Score.delta, 6876);
    TestSound_Check(&sound, -1);
    CHECK(!M_Update(&m_Idle));
    CHECK_EQ_INT(fake_Score.value, 6876);
    TestSound_Free(&sound);
}

// Clears one release/press wait, then idles until the scene pops or 100
// frames pass; true if it popped.
static bool M_PressOnce(void)
{
    const INPUT_SAMPLE press = { .shot = true };
    for (unsigned frame = 0; frame < 116; frame++) {
        Wait_VSync();
        const bool pressed = frame >= 8 && frame < 16;
        if (M_Update(pressed ? &press : &m_Idle)) {
            return true;
        }
    }
    return false;
}

TEST(stage_bonus_wipes_out_then_begins_the_next_stage)
{
    TEST_SOUND sound;
    M_Init(&sound);
    const M_RUN run = { .point_items = 1 };
    M_Begin(STAGE_2, &run, &m_Idle);
    CHECK(!M_PressOnce());
    CHECK(M_PressOnce());
    CHECK_EQ_INT(Fake_CallCount("Scene_Notify"), 1);
    CHECK_EQ_INT(g_Session->stage, STAGE_3);
    CHECK_EQ_INT(fake_Score.delta, 0);
    CHECK_EQ_INT(Fake_CallCount("Gameplay_BeginStage"), 1);
    CHECK_EQ_INT(Fake_CallCount("Effects_SetSparkDrift"), 1);
    CHECK_EQ_INT(Fake_CallCount("Effects_StopLightning"), 0);
    CHECK_EQ_INT(Fake_CallCount("Saves_MarkClear"), 0);
    TestSound_Free(&sound);
}

TEST(later_stages_wait_for_one_press)
{
    TEST_SOUND sound;
    M_Init(&sound);
    const M_RUN run = { .point_items = 1 };
    M_Begin(STAGE_3, &run, &m_Idle);
    CHECK(M_PressOnce());
    CHECK_EQ_INT(g_Session->stage, STAGE_4);
    CHECK_EQ_INT(Fake_CallCount("Effects_SetSparkDrift"), 0);
    TestSound_Free(&sound);
}
