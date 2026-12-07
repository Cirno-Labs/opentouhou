#include "tests/th04/fakes/game_over.h"

#include "tests/test.h"
#include "tests/th04/fakes/fonts.h"
#include "tests/th04/fakes/gameplay.h"
#include "tests/th04/th04_session.h"
#include "th04/assets/loaders/game_over.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

static const VSYNC_COUNTERS *m_Clock;
static SESSION *m_Session;
static GAME_OVER_RESULT m_Result;
static bool m_Active;
static bool m_FailLoad;
static bool m_FailUpdate;

void FakeGameOver_Reset(void)
{
    CHECK(!m_Active);
    m_Clock = nullptr;
    m_Session = nullptr;
    m_Result = GAME_OVER_WAIT;
    m_FailLoad = m_FailUpdate = false;
}

void FakeGameOver_FailLoad(const bool fail)
{
    m_FailLoad = fail;
}

void FakeGameOver_FailUpdate(const bool fail)
{
    m_FailUpdate = fail;
}

void FakeGameOver_Complete(
    const GAME_OVER_RESULT result, const INPUT_FRAME input)
{
    CHECK(m_Active);
    m_Result = result;
    if (result == GAME_OVER_SCORE) {
        Session_PrepareScore();
    }
    Input_Keep(&input);
}

bool FakeGameOver_IsActive(void)
{
    return m_Active;
}

VSYNC_COUNTERS FakeGameOver_GetClock(void)
{
    CHECK(m_Clock != nullptr);
    return *m_Clock;
}

RESULT GameOverAssets_Load(
    const TEXT_FONT *font, const ALLOCATOR *allocator,
    GAME_OVER_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(m_FailLoad, "Authored Game Over load failure");
    CHECK(FakeFonts_IsLoaded());
    return OK;
}

void GameOverAssets_Free(
    GAME_OVER_ASSETS *const assets, const ALLOCATOR *allocator)
{
    CHECK(!m_Active);
    memset(assets, 0, sizeof(*assets));
}

static void M_GameOverBegin(const GAME_OVER_ASSETS *assets)
{
    CHECK(!m_Active && FakeGameplay_IsActive());
    CHECK_EQ_INT(g_Session->program, PROGRAM_MAIN);
    m_Active = true;
    m_Clock = g_WaitVSync;
    m_Session = TestSession_Edit();
    m_Result = GAME_OVER_WAIT;
}

static RESULT M_GameOverUpdate(
    const INPUT_SAMPLE *sample, GAME_OVER_RESULT *const result)
{
    CHECK(m_Active && FakeGameplay_IsActive());
    FAIL_IF(m_FailUpdate, "Authored Game Over update failure");
    *result = m_Result;
    return OK;
}

static void M_GameOverEnd(void)
{
    if (!m_Active) {
        return;
    }
    CHECK(FakeGameplay_IsActive());
    m_Active = false;
}

// Forwards to the fake screen and opens what the real one opens.
static void M_SceneUpdate(void)
{
    GAME_OVER_RESULT result = GAME_OVER_WAIT;
    if (!Result_Log(
            M_GameOverUpdate(g_InputSample, &result), LOG_LEVEL_ERROR)) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
        return;
    }
    if (result == GAME_OVER_CONTINUE) {
        Scene_Notify(SCENE_EVENT_DONE);
        Gameplay_ResumeGameOver();
    } else if (result == GAME_OVER_BAD_ENDING) {
        Session_PrepareEnding(END_SEQUENCE_BAD);
        Scene_Notify(SCENE_EVENT_OPEN_MAIN_END_FADE);
    } else if (result == GAME_OVER_SCORE) {
        Scene_Notify(SCENE_EVENT_OPEN_MAINE);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    M_GameOverBegin(nullptr);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    M_GameOverEnd();
}

const SCENE_STRATEGY g_SceneGameOver = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
