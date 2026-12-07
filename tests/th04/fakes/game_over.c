#include "tests/th04/fakes/game_over.h"

#include "tests/test.h"
#include "tests/th04/fakes/fonts.h"
#include "tests/th04/fakes/gameplay.h"

static WAIT_CLOCK *m_Clock;
static SESSION *m_Session;
static INPUT_FRAME *m_Input;
static GAME_OVER_RESULT m_Result;
static bool m_Active;
static bool m_FailLoad;
static bool m_FailUpdate;

void FakeGameOver_Reset(void)
{
    CHECK(!m_Active);
    m_Clock = nullptr;
    m_Session = nullptr;
    m_Input = nullptr;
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
        Session_PrepareScore(m_Session);
    }
    *m_Input = input;
}

bool FakeGameOver_IsActive(void)
{
    return m_Active;
}

WAIT_CLOCK FakeGameOver_GetClock(void)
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

void GameOver_Begin(
    const GAME_OVER_ASSETS *assets, SESSION *const session,
    WAIT_CLOCK *const clock, INPUT_FRAME *const input)
{
    CHECK(!m_Active && FakeGameplay_IsActive());
    CHECK_EQ_INT(session->program, PROGRAM_MAIN);
    m_Active = true;
    m_Clock = clock;
    m_Session = session;
    m_Input = input;
    m_Result = GAME_OVER_WAIT;
}

RESULT GameOver_Update(
    const INPUT_SAMPLE *sample, GAME_OVER_RESULT *const result)
{
    CHECK(m_Active && FakeGameplay_IsActive());
    FAIL_IF(m_FailUpdate, "Authored Game Over update failure");
    *result = m_Result;
    return OK;
}

void GameOver_End(void)
{
    CHECK(m_Active && FakeGameplay_IsActive());
    m_Active = false;
}
