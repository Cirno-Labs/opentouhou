#include "tests/th04/fakes/selection.h"

#include "tests/test.h"
#include "tests/th04/fakes/fonts.h"
#include "th04/scene_run.h"

static SESSION *m_Session;
static INPUT_FRAME *m_Input;
static bool m_FailLoad;
static bool m_Active;
static bool m_Complete;
static bool m_Cancelled;

void FakeSelection_Reset(void)
{
    m_Session = nullptr;
    m_Input = nullptr;
    m_FailLoad = m_Active = m_Complete = m_Cancelled = false;
}

void FakeSelection_FailLoad(const bool fail)
{
    m_FailLoad = fail;
}

void FakeSelection_Complete(const bool cancelled)
{
    m_Complete = true;
    m_Cancelled = cancelled;
}

bool FakeSelection_IsActive(void)
{
    return m_Active;
}

SESSION FakeSelection_GetSession(void)
{
    CHECK(m_Session != nullptr);
    return *m_Session;
}

RESULT SelectionAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    SELECTION_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(m_FailLoad, "Synthetic selection load failure");
    return OK;
}

void Selection_Begin(
    const SELECTION_ASSETS *assets, const SPRITE_BANK *portraits,
    SESSION *const session, WAIT_CLOCK *clock, INPUT_FRAME *const input,
    const uint8_t cleared[2][5])
{
    CHECK(!m_Active);
    CHECK(FakeFonts_IsLoaded());
    CHECK_EQ_INT(session->program, PROGRAM_OPENING);
    m_Session = session;
    m_Input = input;
    m_Active = true;
}

SELECTION_EVENTS Selection_Update(const INPUT_SAMPLE *const sample)
{
    CHECK(m_Active);
    Input_Reset(m_Input, sample);
    if (m_Complete && !m_Cancelled) {
        Session_ChooseSelection(m_Session, CHARACTER_MARISA, SHOT_B);
    }
    return (SELECTION_EVENTS) {
        .complete = m_Complete,
        .cancelled = m_Cancelled,
        .character = m_Session->character,
        .shot = m_Session->shot,
    };
}

void Selection_End(void)
{
    CHECK(m_Active);
    CHECK(FakeFonts_IsLoaded());
    m_Active = false;
}

// Forwards to the fake screen and closes or starts MAIN, as the real one.
static void M_SceneUpdate(void)
{
    if (!IS_OK(g_SceneRun.result)) {
        return;
    }
    const SELECTION_EVENTS result = Selection_Update(g_SceneRun.sample);
    if (result.complete) {
        Scene_Notify(result.cancelled ? SCENE_EVENT_DONE : SCENE_EVENT_START);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    Selection_Begin(
        nullptr, nullptr, &g_SceneRun.session, &g_SceneRun.clock,
        &g_SceneRun.input, nullptr);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    Selection_End();
}

const SCENE_STRATEGY g_SceneSelection = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
