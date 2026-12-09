#include "tests/test.h"
#include "tests/th04/fakes/program.h"
#include "tests/th04/fakes/scene.h"
#include "tests/th04/th04_session.h"
#include "th04/assets/loaders/game_over.h"
#include "th04/audio.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/gameplay.h"
#include "th04/high_scores.h"
#include "th04/hud.h"
#include "th04/input.h"
#include "th04/item_pool.h"
#include "th04/performance.h"
#include "th04/scenes/game_over.h"
#include "th04/score.h"
#include "th04/session.h"
#include "th04/shot_pool.h"
#include "th04/transition.h"
#include "th04/wait.h"

#include "pc98/zun/palette.h"

typedef struct {
    GAME_OVER_ASSETS assets;
    HUD_ASSETS hud;
    SESSION *session;
} FIXTURE;

static const TEXT_GLYPH m_Spaces[2] = {
    { .selector = ' ', .advance = 8 },
    { .selector = ' ', .advance = 8 },
};

static uint8_t m_Pixels[100 * 160];
static const PATTERN_BANK m_Patterns = {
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
    GAME_OVER_BAD_ENDING,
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

static void M_Prepare(FIXTURE *const f)
{
    memset(f, 0, sizeof(*f));
    m_Saves = m_Fades = m_Resumes = 0;
    f->assets.erase = (FONTS_TEXT) { m_Spaces, 2 };
    const SETTINGS settings = {
        .rank = 1,
        .lives = 3,
        .bombs = 2,
        .turbo = true,
    };
    Session_Init(&settings);
    f->session = TestSession_Edit();
    Session_BeginNormal(CHARACTER_REIMU, SHOT_A);
    Session_InitGameplay();
    Session_SetResources(1, 0);
    Video_Init(&g_HeapAllocator);
    Text_InitRam();
    Palette_Init(Video_SetDac);
    Wait_BeginApplication();
    Wait_BeginProgram();
    Hud_Begin(&f->hud);
    Performance_Begin(1);
    CHECK(Result_Ignore(Score_Begin(CHARACTER_REIMU, 1)));
    ShotPool_Begin(CHARACTER_REIMU, SHOT_A, &m_Patterns);
    ItemPool_Begin(&m_Patterns);
    Transition_Begin();
    ShotPool_SetPower(128);
    ShotPool_RefreshLevel();
    Score_Add(42);
    for (unsigned frame = 0; frame < 32; frame++) {
        CHECK_EQ_INT(Score_UpdateAndDraw(), SCORE_EXTEND_NONE);
    }
}

static void M_Init(FIXTURE *const f)
{
    M_Prepare(f);
    fake_Assets.game_over = f->assets;
    m_Begun = false;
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
    case SCENE_EVENT_DONE:
        *result = GAME_OVER_CONTINUE;
        return OK;
    case SCENE_EVENT_OPEN_ENDING:
        *result = GAME_OVER_SCORE;
        return OK;
    case SCENE_EVENT_OPEN_MAIN_END_FADE:
        *result = GAME_OVER_BAD_ENDING;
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

TEST(refusal_or_unavailable_credit_fades_to_score_without_resuming_main)
{
    for (unsigned variant = 0; variant < 3; variant++) {
        FIXTURE f;
        M_Init(&f);
        if (variant == 1) {
            f.session->stage = STAGE_EXTRA;
        } else if (variant == 2) {
            Score_Continue();
            Score_Continue();
            Score_Continue();
        }
        GAME_OVER_RESULT result;
        CHECK(Result_Ignore(M_Run(&f, variant == 0, &result)));
        CHECK_EQ_INT(result, GAME_OVER_SCORE);
        CHECK_EQ_INT(f.session->program, PROGRAM_MAIN);
        CHECK_EQ_INT(f.session->end_sequence, END_SEQUENCE_SCORE);
        CHECK_EQ_INT(f.session->lives, 1);
        CHECK_EQ_INT(g_ShotPower->power, 128);
        CHECK_EQ_INT(g_Palette->tone, 0);
        CHECK_EQ_INT(m_Saves, 0);
        CHECK_EQ_INT(m_Fades, 1);
        M_End();
    }
}

TEST(stage_six_returns_bad_ending_before_any_draw_or_wait)
{
    FIXTURE f;
    M_Init(&f);
    f.session->stage = STAGE_SIX;
    Palette_SetTone(37);
    const TEXT_DISPLAY text = *g_Text;
    const VSYNC_COUNTERS clock = *g_WaitVSync;
    const INPUT_FRAME input = *g_Input;
    const INPUT_SAMPLE sample = { .shot = true };
    GAME_OVER_RESULT result;
    CHECK(Result_Ignore(M_Step(&sample, &result)));
    CHECK_EQ_INT(result, GAME_OVER_BAD_ENDING);
    CHECK_EQ_INT(memcmp(g_Text, &text, sizeof(text)), 0);
    CHECK_EQ_INT(memcmp(g_WaitVSync, &clock, sizeof(clock)), 0);
    CHECK_EQ_INT(memcmp(g_Input, &input, sizeof(input)), 0);
    CHECK_EQ_INT(g_Palette->tone, 37);
    CHECK_EQ_INT(m_Saves, 0);
    CHECK_EQ_INT(m_Fades, 0);
    M_End();
}

TEST(scene_resumes_main_or_opens_the_ending_by_result)
{
    static const SCENE_EVENT events[] = {
        SCENE_EVENT_DONE,
        SCENE_EVENT_OPEN_ENDING,
        SCENE_EVENT_OPEN_MAIN_END_FADE,
    };
    for (unsigned variant = 0; variant < 3; variant++) {
        FIXTURE f;
        M_Prepare(&f);
        if (variant == 2) {
            f.session->stage = STAGE_SIX;
        }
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
        if (variant == 2) {
            const SESSION *const session = g_Session;
            CHECK_EQ_INT(session->end_sequence, END_SEQUENCE_BAD);
        }
        g_SceneGameOver.end(SCENE_GAMEPLAY);
        M_Release();
    }
}
