#include "tests/test.h"
#include "tests/th05/fakes/program.h"
#include "tests/th05/fakes/scene.h"
#include "th05/assets/loaders/game_over.h"
#include "th05/audio.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/gameplay.h"
#include "th05/high_scores.h"
#include "th05/hud.h"
#include "th05/input.h"
#include "th05/item_pool.h"
#include "th05/performance.h"
#include "th05/scenes/game_over.h"
#include "th05/score.h"
#include "th05/session.h"
#include "th05/shot_pool.h"
#include "th05/transition.h"
#include "th05/wait.h"

#include "pc98/zun/palette.h"

typedef struct {
    GAME_OVER_ASSETS assets;
    HUD_ASSETS hud;
    const SESSION *session;
} FIXTURE;

static const TEXT_GLYPH m_Spaces[2] = {
    { .selector = ' ', .advance = 8 },
    { .selector = ' ', .advance = 8 },
};

static uint8_t m_Pixels[100 * 160];
static const BFNT_PATTERN_BANK m_Patterns = {
    .width = 16,
    .height = 16,
    .count = 100,
    .bytes = m_Pixels,
};

static unsigned m_Saves;
static unsigned m_Fades;
static uint8_t m_SavedScore[8];
static uint8_t m_PowerAtSave;
static unsigned m_Resumes;
static bool m_Begun;

// What a step of the scene chose, read from its notices.
typedef enum {
    GAME_OVER_WAIT,
    GAME_OVER_CONTINUE,
    GAME_OVER_SCORE,
} GAME_OVER_RESULT;

void HighScores_LoadTop(CHARACTER character, uint8_t rank, uint8_t out[8])
{
    memset(out, 0, 8);
}

void HighScores_SaveContinue(
    const CHARACTER character, const uint8_t rank, const STAGE stage,
    const bool turbo, const uint8_t digits[8])
{
    CHECK_EQ_INT(character, CHARACTER_REIMU);
    CHECK_EQ_INT(rank, 1);
    CHECK_EQ_INT(stage, STAGE_ONE);
    CHECK(turbo);
    m_Saves++;
    m_PowerAtSave = g_ShotPower->power;
    memcpy(m_SavedScore, digits, 8);
}

void Gameplay_ResumeGameOver(void)
{
    m_Resumes++;
}

void Audio_PlayEffect(AUDIO_EFFECT id)
{
}

void Audio_FadeSong(const int8_t speed)
{
    CHECK_EQ_INT(speed, 4);
    m_Fades++;
}

// Starts MAIN's owners for Reimu on rank 1 with one life left, power 128
// and some points. extra starts the Extra Stage instead.
static void M_PrepareRun(FIXTURE *const f, const bool extra)
{
    memset(f, 0, sizeof(*f));
    m_Saves = m_Fades = m_Resumes = 0;
    f->assets.erase = (FONTS_TEXT) { m_Spaces, 2 };
    const SETTINGS settings = {
        .difficulty = 1,
        .lives = 3,
        .bombs = 2,
        .turbo = true,
    };
    Settings_Set(&settings);
    Session_Init();
    f->session = g_Session;
    if (extra) {
        Session_BeginExtra(CHARACTER_REIMU);
    } else {
        Session_BeginNormal(CHARACTER_REIMU);
    }
    Session_InitGameplay();
    Session_SetResources(1, 0);
    Video_Init(&g_HeapAllocator);
    Text_InitRam();
    Palette_Bind(Video_SetDac);
    Wait_BeginApplication();
    Wait_BeginProgram();
    Hud_Begin(&f->hud);
    Performance_Begin(1);
    const uint8_t best[8] = {};
    CHECK(Result_Ignore(Score_Begin(CHARACTER_REIMU, 1, best)));
    ShotPool_Begin(CHARACTER_REIMU, 1, extra, &m_Patterns);
    ItemPool_Begin(1, &m_Patterns);
    Transition_Begin();
    ShotPool_SetPower(128);
    ShotPool_RefreshLevel();
    Score_Add(42);
    for (unsigned frame = 0; frame < 32; frame++) {
        Score_UpdateAndDraw();
    }
    ItemPool_SetDream(64);
}

static void M_Prepare(FIXTURE *const f)
{
    M_PrepareRun(f, false);
}

static void M_InitRun(FIXTURE *const f, const bool extra)
{
    M_PrepareRun(f, extra);
    fake_Assets.game_over = f->assets;
    m_Begun = false;
}

static void M_Init(FIXTURE *const f)
{
    M_InitRun(f, false);
}

static void M_Release(void)
{
    Transition_End();
    ItemPool_End();
    ShotPool_End();
    Score_End();
    Performance_End();
    Hud_End();
    Text_ShutdownRam();
    Video_Shutdown();
}

static void M_End(void)
{
    g_SceneGameOver.end(SCENE_GAMEPLAY);
    M_Release();
}

// Runs one step of the scene with sample: its begin, which runs its first
// update, then updates. Fails when it shut the program down.
static RESULT M_Step(
    const INPUT_SAMPLE *const sample, GAME_OVER_RESULT *const result)
{
    fake_Scene = (FAKE_SCENE) {};
    Input_Store(sample);
    if (m_Begun) {
        g_SceneGameOver.update();
    } else {
        m_Begun = true;
        CHECK(Result_Ignore(g_SceneGameOver.begin(SCENE_GAMEPLAY)));
    }
    *result = GAME_OVER_WAIT;
    if (fake_Scene.notifies == 0) {
        return OK;
    }
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    switch (fake_Scene.event) {
    case SCENE_EVENT_CONTINUE:
        *result = GAME_OVER_CONTINUE;
        return OK;
    case SCENE_EVENT_RUN_OVER:
        *result = GAME_OVER_SCORE;
        return OK;
    default:
        return FAIL("Game Over scene shut down");
    }
}

static RESULT M_Run(
    FIXTURE *const f, const bool cancel, GAME_OVER_RESULT *const result)
{
    for (unsigned edge = 0; edge < 1500; edge++) {
        const bool pressed = (edge / 8) % 2 != 0;
        const INPUT_SAMPLE sample = {
            .shot = pressed && !cancel,
            .cancel = pressed && cancel,
        };
        const RESULT status = M_Step(&sample, result);
        if (!IS_OK(status) || *result != GAME_OVER_WAIT) {
            return status;
        }
        Wait_VSync();
    }
    return FAIL("Game Over did not complete");
}

TEST(held_input_waits_for_release_then_continue_saves_before_resetting)
{
    FIXTURE f;
    M_Init(&f);
    const INPUT_SAMPLE held = { .shot = true };
    GAME_OVER_RESULT result;
    for (unsigned edge = 0; edge < 400; edge++) {
        CHECK(Result_Ignore(M_Step(&held, &result)));
        CHECK_EQ_INT(result, GAME_OVER_WAIT);
        Wait_VSync();
    }
    CHECK_EQ_INT(m_Saves, 0);
    CHECK_EQ_INT(g_Text->codes[12][20], 0x3057);
    CHECK_EQ_INT(g_Text->codes[10][19], ' ');
    uint8_t score[8];
    memcpy(score, g_Score->digits, sizeof(score));
    CHECK(Result_Ignore(M_Run(&f, false, &result)));
    CHECK_EQ_INT(result, GAME_OVER_CONTINUE);
    CHECK_EQ_INT(m_Saves, 1);
    CHECK_EQ_INT(m_PowerAtSave, 128);
    CHECK_EQ_INT(memcmp(score, m_SavedScore, 8), 0);
    CHECK_EQ_INT(g_ShotPower->power, 1);
    CHECK_EQ_INT(g_ItemPool->dream, 1);
    CHECK_EQ_INT(f.session->lives, 3);
    CHECK_EQ_INT(f.session->bombs, 2);
    CHECK_EQ_INT(g_Score->digits[0], 1);
    for (unsigned digit = 1; digit < 8; digit++) {
        CHECK_EQ_INT(g_Score->digits[digit], 0);
    }
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_NONE);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(m_Fades, 0);
    M_End();
}

TEST(key_wait_after_the_title_lets_count1_pile_up)
{
    FIXTURE f;
    M_Init(&f);
    const INPUT_SAMPLE held = { .shot = true };
    const INPUT_SAMPLE none = {};
    GAME_OVER_RESULT result = GAME_OVER_WAIT;
    for (unsigned edge = 0; edge < 400; edge++) {
        CHECK(Result_Ignore(M_Step(&held, &result)));
        Wait_VSync();
    }
    CHECK_EQ_INT(g_Text->codes[12][20], 0x3057);
    const uint16_t start = g_WaitVSync->count1;
    CHECK(start > 1);
    for (unsigned edge = 0; edge < 6; edge++) {
        CHECK(Result_Ignore(M_Step(edge < 3 ? &held : &none, &result)));
        Wait_VSync();
    }
    CHECK_EQ_INT(g_WaitVSync->count1, start + 6);
    CHECK_EQ_INT(g_Text->codes[10][19], ' ');
    CHECK(Result_Ignore(M_Step(&held, &result)));
    CHECK_EQ_INT(result, GAME_OVER_WAIT);
    CHECK(g_Text->codes[10][19] != ' ');
    M_End();
}

TEST(continue_menu_takes_a_press_right_after_one_keyless_frame)
{
    FIXTURE f;
    M_Init(&f);
    const INPUT_SAMPLE held = { .shot = true };
    const INPUT_SAMPLE none = {};
    GAME_OVER_RESULT result = GAME_OVER_WAIT;
    for (unsigned edge = 0; edge < 400; edge++) {
        CHECK(Result_Ignore(M_Step(&held, &result)));
        Wait_VSync();
    }
    CHECK(Result_Ignore(M_Step(&none, &result)));
    Wait_VSync();
    CHECK(Result_Ignore(M_Step(&held, &result)));
    CHECK(g_Text->codes[10][19] != ' ');
    static const bool keys[] = { true, true, false, true };
    for (size_t frame = 0; frame < ARRAY_SIZE(keys); frame++) {
        CHECK_EQ_INT(m_Saves, 0);
        Wait_VSync();
        CHECK(Result_Ignore(M_Step(keys[frame] ? &held : &none, &result)));
    }
    CHECK_EQ_INT(m_Saves, 1);
    M_End();
}

TEST(refusal_extra_or_spent_credits_fade_to_score_without_resuming_main)
{
    for (unsigned variant = 0; variant < 3; variant++) {
        FIXTURE f;
        M_InitRun(&f, variant == 1);
        if (variant == 2) {
            Score_Continue();
            Score_Continue();
            Score_Continue();
        }
        GAME_OVER_RESULT result;
        CHECK(Result_Ignore(M_Run(&f, variant == 0, &result)));
        CHECK_EQ_INT(result, GAME_OVER_SCORE);
        CHECK_EQ_INT(f.session->end_sequence, END_SEQUENCE_SCORE);
        CHECK_EQ_INT(f.session->lives, 1);
        CHECK_EQ_INT(g_ShotPower->power, 128);
        CHECK_EQ_INT(g_ItemPool->dream, 64);
        CHECK_EQ_INT(g_Palette->tone, 0);
        CHECK_EQ_INT(m_Saves, 0);
        CHECK_EQ_INT(m_Fades, 1);
        M_End();
    }
}

TEST(scene_resumes_main_or_ends_it_by_result)
{
    static const SCENE_EVENT events[] = {
        SCENE_EVENT_CONTINUE,
        SCENE_EVENT_RUN_OVER,
    };
    for (unsigned variant = 0; variant < 2; variant++) {
        FIXTURE f;
        M_Prepare(&f);
        Input_Clear();
        fake_Assets.game_over = f.assets;
        fake_Scene = (FAKE_SCENE) {};
        INPUT_SAMPLE sample = { .shot = true };
        Input_Store(&sample);
        CHECK(Result_Ignore(g_SceneGameOver.begin(SCENE_GAMEPLAY)));
        for (unsigned edge = 0; edge < 1500 && fake_Scene.notifies == 0;
             edge++) {
            Wait_VSync();
            const bool pressed = (edge / 8) % 2 != 0;
            sample = (INPUT_SAMPLE) {
                .shot = pressed && variant != 1,
                .cancel = pressed && variant == 1,
            };
            Input_Store(&sample);
            g_SceneGameOver.update();
        }
        CHECK_EQ_INT(fake_Scene.notifies, 1);
        CHECK_EQ_INT(fake_Scene.event, events[variant]);
        CHECK_EQ_INT(m_Resumes, variant == 0 ? 1 : 0);
        g_SceneGameOver.end(SCENE_GAMEPLAY);
        M_Release();
    }
}
