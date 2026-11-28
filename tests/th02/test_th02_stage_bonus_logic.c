#include "tests/test.h"
#include "tests/th02/fakes/score.h"
#include "tests/th02/th02_palette_fixture.h"
#include "tests/th02/th02_sound.h"
#include "th02/hud.h"
#include "th02/screens/bonus.c"

#include <string.h>

typedef struct {
    STAGE_BONUS_ASSETS assets;
    TEST_SOUND sound;
} FIXTURE;

static void M_Init(FIXTURE *const f)
{
    memset(p_Palette, 0, sizeof((*p_Palette)));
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
    const TH02_INPUT held = { .shot = true };
    const STAGE_BONUS_RESULT result =
        Bonus_Begin(&f.assets, &run, false, 2, &held);
    CHECK_EQ_INT(result.amount, 2700);
    CHECK_EQ_INT(result.keys, GAME_KEY_UP);
    CHECK_EQ_INT(fake_Score.value, 102700);
    CHECK_EQ_INT(fake_Score.delta, 2710);
    CHECK_EQ_INT(fake_Score.transferred, 17);
    CHECK_EQ_INT(fake_Score.lives, 5);
    TestSound_Check(&f.sound, 8);
    CHECK_EQ_INT(p_Palette->tone, 62);
    for (unsigned i = 0; i < 8; i++) {
        CHECK(!Bonus_Update(&held));
    }
    CHECK_EQ_INT(m_Bonus.wait.key_frames, 0);
    for (unsigned i = 0; i < 8; i++) {
        Wait_VSync();
        CHECK(!Bonus_Update(&held));
    }
    CHECK_EQ_INT(m_Bonus.wait.key.phase, KEY_WAIT_RELEASE);
    const TH02_INPUT release = {};
    for (unsigned i = 0; i < 8; i++) {
        Wait_VSync();
        CHECK(!Bonus_Update(&release));
    }
    CHECK_EQ_INT(m_Bonus.wait.key.phase, KEY_WAIT_PRESS);
    const TH02_INPUT ignored = { .space = true, .right = true };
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
    CHECK_EQ_INT(p_Palette->tone, 62);
    CHECK_EQ_INT(m_Bonus.waits, 1);
    for (unsigned i = 0; i < 6; i++) {
        Wait_VSync();
        CHECK(!Bonus_Update(&held));
    }
    CHECK_EQ_INT(m_Bonus.wait.key.phase, KEY_WAIT_RELEASE);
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
    const BONUS empty = {};
    CHECK(memcmp(&m_Bonus, &empty, sizeof(empty)) == 0);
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
    const TH02_INPUT input = {};
    const STAGE_BONUS_RESULT result =
        Bonus_Begin(&f.assets, &run, true, 1, &input);
    CHECK_EQ_INT(result.amount, 6876);
    CHECK_EQ_INT(fake_Score.value, 6876);
    CHECK_EQ_INT(fake_Score.delta, 6876);
    TestSound_Check(&f.sound, -1);
    CHECK(!Bonus_Update(&input));
    CHECK_EQ_INT(fake_Score.value, 6876);
    TH02_INPUT press = { .shot = true };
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
    CHECK_EQ_INT(m_Bonus.waits, 0);
    CHECK(Bonus_Update(nullptr));
    CHECK_EQ_INT(m_Bonus.waits, 0);
    CHECK_EQ_INT(fake_Score.value, 6876);
    TestSound_Free(&f.sound);
}
