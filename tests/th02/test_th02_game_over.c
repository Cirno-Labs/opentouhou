#include "tests/test.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/scene.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_session.h"
#include "tests/th02/th02_tram.h"
#include "tests/th02/th02_vsync.h"
#include "th02/input.h"
#include "th02/program.h"
#include "th02/scenes/game_over.h"
#include "th02/wait.h"

#include <string.h>

typedef enum {
    M_WAIT,
    M_NAME,
    M_RESUME,
    M_EXIT,
} M_RESULT;

static void M_Begin(void)
{
    TestPalette_Zero();
    TestTram_Init();
    Fake_Reset();
    CHECK(IS_OK(g_SceneGameOver.init()));
    TestSession_Set((SESSION) { .difficulty = 1 });
    Palette_SetToneQuiet(100);
    TestVSync_Set(0, 65520, 0);
    CHECK(IS_OK(g_SceneGameOver.begin(SCENE_GAMEPLAY)));
}

static void M_Latch(const uint16_t keys)
{
    const INPUT_SAMPLE input = {
        .up = (keys & GAME_KEY_UP) != 0,
        .down = (keys & GAME_KEY_DOWN) != 0,
        .shot = (keys & GAME_KEY_SHOT) != 0,
        .bomb = (keys & GAME_KEY_BOMB) != 0,
        .cancel = (keys & GAME_KEY_CANCEL) != 0,
        .ok = (keys & GAME_KEY_OK) != 0,
    };
    Input_Latch(&input);
    Fake_Reset();
    fake_Scene.event = FAKE_SCENE_NO_EVENT;
}

// Reads what the scene asked of the driver.
static M_RESULT M_Result(void)
{
    if (fake_Scene.event == SCENE_EVENT_ENTER_SCORE) {
        return M_NAME;
    }
    if (fake_Scene.event == SCENE_EVENT_DONE) {
        return M_RESUME;
    }
    return fake_Scene.event == SCENE_EVENT_ABORT_GAME ? M_EXIT : M_WAIT;
}

static M_RESULT M_Update(const uint16_t keys)
{
    M_Latch(keys);
    g_SceneGameOver.update();
    return M_Result();
}

static M_RESULT M_Frame(const uint16_t keys)
{
    Wait_VSync();
    return M_Update(keys);
}

// Ends into the name entry and begins again from it, with keys held.
static M_RESULT M_Resume(const uint16_t keys)
{
    g_SceneGameOver.end(SCENE_SCORE_ENTRY);
    M_Latch(keys);
    CHECK(IS_OK(g_SceneGameOver.begin(SCENE_GAMEPLAY)));
    return M_Result();
}

static void M_Register(void)
{
    for (size_t frame = 0; frame < 124; frame++) {
        CHECK_EQ_INT(M_Frame(0), M_WAIT);
    }
    CHECK_EQ_INT(M_Update(GAME_KEY_BOMB), M_NAME);
}

TEST(overlays_and_animation_wait_before_accepting_held_input)
{
    M_Begin();
    CHECK_EQ_INT(g_Palette->tone, 100);
    for (size_t frame = 0; frame < 124; frame++) {
        CHECK_EQ_INT(M_Update(GAME_KEY_SHOT), M_WAIT);
        static TEST_TRAM saved;
        TestTram_Read(&saved);
        CHECK_EQ_INT(M_Update(GAME_KEY_SHOT), M_WAIT);
        CHECK(TestTram_Equals(&saved));
        const M_RESULT result = M_Frame(GAME_KEY_SHOT);
        CHECK_EQ_INT(g_Palette->tone, frame < 41 ? 100 : 50);
        CHECK_EQ_INT(result, frame == 123 ? M_NAME : M_WAIT);
    }
    CHECK_EQ_INT(g_WaitVSync->count2, 108);
    CHECK_EQ_INT(M_Update(0), M_NAME);
    CHECK_EQ_INT(M_Resume(GAME_KEY_SHOT), M_WAIT);
    CHECK_EQ_INT(TestTram_Attribute(14 * 80 + 24), 0xe5);
    CHECK_EQ_INT(TestTram_Attribute(15 * 80 + 25), 0xe1);
    CHECK_EQ_INT(M_Frame(GAME_KEY_OK), M_WAIT);
    CHECK_EQ_INT(M_Frame(0), M_WAIT);
    CHECK_EQ_INT(M_Frame(GAME_KEY_OK), M_RESUME);
    CHECK_EQ_INT(Fake_CallCount("Gameplay_EndCredit"), 1);
}

TEST(down_wins_over_up_and_cancel_wins_over_confirmation)
{
    for (size_t cancel = 0; cancel < 2; cancel++) {
        M_Begin();
        M_Register();
        CHECK_EQ_INT(M_Resume(0), M_WAIT);
        CHECK_EQ_INT(M_Frame(GAME_KEY_UP | GAME_KEY_DOWN), M_WAIT);
        CHECK_EQ_INT(TestTram_Attribute(14 * 80 + 24), 0xe1);
        CHECK_EQ_INT(TestTram_Attribute(15 * 80 + 25), 0xe5);
        const uint16_t keys = cancel != 0
            ? GAME_KEY_UP | GAME_KEY_SHOT | GAME_KEY_CANCEL
            : GAME_KEY_OK;
        CHECK_EQ_INT(M_Frame(keys), M_EXIT);
    }
}

TEST(extra_and_three_used_credits_skip_the_prompt)
{
    for (size_t extra = 0; extra < 2; extra++) {
        M_Begin();
        SESSION session = *g_Session;
        session.difficulty = extra != 0 ? SESSION_EXTRA_DIFFICULTY : 1;
        session.continues_used = extra != 0 ? 0 : 3;
        TestSession_Set(session);
        M_Register();
        CHECK_EQ_INT(M_Resume(GAME_KEY_SHOT), M_EXIT);
        CHECK_EQ_INT(g_Palette->tone, 50);
    }
}
