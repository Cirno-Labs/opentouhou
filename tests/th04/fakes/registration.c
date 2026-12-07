#include "tests/th04/fakes/registration.h"

#include "tests/test.h"
#include "tests/th04/fakes/dialogue.h"
#include "tests/th04/fakes/fonts.h"
#include "tests/th04/fakes/game_over.h"
#include "tests/th04/fakes/gameplay.h"
#include "th04/scene_run.h"

static const SESSION *m_Session;
static WAIT_CLOCK *m_Clock;
static bool m_Active;
static bool m_Complete;
static bool m_FailLoad;
static bool m_FailUpdate;

void FakeRegistration_Reset(void)
{
    CHECK(!m_Active);
    m_Session = nullptr;
    m_Clock = nullptr;
    m_Complete = m_FailLoad = m_FailUpdate = false;
}

void FakeRegistration_FailLoad(const bool fail)
{
    m_FailLoad = fail;
}

void FakeRegistration_FailUpdate(const bool fail)
{
    m_FailUpdate = fail;
}

void FakeRegistration_Complete(void)
{
    CHECK(m_Active);
    m_Complete = true;
}

bool FakeRegistration_IsActive(void)
{
    return m_Active;
}

SESSION FakeRegistration_GetSession(void)
{
    CHECK(m_Session != nullptr);
    return *m_Session;
}

WAIT_CLOCK FakeRegistration_GetClock(void)
{
    CHECK(m_Clock != nullptr);
    return *m_Clock;
}

RESULT RegistrationAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    REGISTRATION_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(m_FailLoad, "Authored registration load failure");
    CHECK(FakeFonts_IsLoaded());
    return OK;
}

void RegistrationAssets_Free(
    REGISTRATION_ASSETS *const assets, const ALLOCATOR *allocator)
{
    CHECK(!m_Active);
    memset(assets, 0, sizeof(*assets));
}

void Registration_Begin(
    const REGISTRATION_ASSETS *assets, const SESSION *const session,
    const TEXT_GLYPH gaiji[256], WAIT_CLOCK *const clock, INPUT_FRAME *input)
{
    CHECK(!m_Active && !FakeGameplay_IsActive());
    CHECK(!FakeDialogue_IsActive() && !FakeGameOver_IsActive());
    CHECK(FakeFonts_IsLoaded());
    CHECK_EQ_INT(session->program, PROGRAM_ENDING);
    m_Session = session;
    m_Clock = clock;
    m_Active = true;
    m_Complete = false;
}

RESULT Registration_Update(const INPUT_SAMPLE *sample, bool *const complete)
{
    CHECK(m_Active);
    FAIL_IF(m_FailUpdate, "Authored registration update failure");
    *complete = m_Complete;
    return OK;
}

void Registration_End(void)
{
    CHECK(m_Active && FakeFonts_IsLoaded());
    m_Active = false;
}

// Forwards to the fake screen and opens what the real one opens, without
// the palette and song changes.
static void M_SceneUpdate(void)
{
    bool complete;
    if (!IS_OK(g_SceneRun.result)
        || !SceneRun_Check(Registration_Update(g_SceneRun.sample, &complete))
        || !complete) {
        return;
    }
    const END_SEQUENCE sequence = g_SceneRun.session.end_sequence;
    if (sequence == END_SEQUENCE_EXTRA) {
        Scene_Notify(SCENE_EVENT_OPEN_CONGRATULATIONS);
    } else if (sequence == END_SEQUENCE_SCORE) {
        Scene_Notify(SCENE_EVENT_OPEN_VERDICT);
    } else {
        Scene_Notify(SCENE_EVENT_RETURN_OPENING);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    Registration_Begin(
        nullptr, &g_SceneRun.session, nullptr, &g_SceneRun.clock,
        &g_SceneRun.input);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    Registration_End();
}

const SCENE_STRATEGY g_SceneRegistration = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
